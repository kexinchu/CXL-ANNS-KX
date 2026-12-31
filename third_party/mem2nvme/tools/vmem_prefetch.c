#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "shell.h"

static void usage(const char *program)
{
	fprintf(stderr,
		"Usage:\n"
		"  %s DEVICE get\n"
		"  %s DEVICE set POLICY DEPTH\n"
		"  %s DEVICE hint SSD_OFFSET LENGTH\n"
		"  %s DEVICE logical-hint LOGICAL_OFFSET LENGTH\n"
		"  %s DEVICE layout\n"
		"  %s DEVICE flush\n"
		"\n"
		"POLICY: off, sequential, stride, adaptive, or 0..3\n"
		"Offsets, lengths, and depth accept decimal or 0x-prefixed values.\n",
		program, program, program, program, program, program);
}

static int parse_u64(const char *text, uint64_t *value)
{
	char *end;
	unsigned long long parsed;

	errno = 0;
	parsed = strtoull(text, &end, 0);
	if (errno || !text[0] || *end)
		return -1;
	*value = parsed;
	return 0;
}

static int parse_u32(const char *text, uint32_t *value)
{
	uint64_t parsed;

	if (parse_u64(text, &parsed) || parsed > UINT32_MAX)
		return -1;
	*value = (uint32_t)parsed;
	return 0;
}

static int parse_policy(const char *text, uint32_t *policy)
{
	if (!strcmp(text, "off"))
		*policy = VMEM_PREFETCH_OFF;
	else if (!strcmp(text, "sequential"))
		*policy = VMEM_PREFETCH_SEQUENTIAL;
	else if (!strcmp(text, "stride"))
		*policy = VMEM_PREFETCH_STRIDE;
	else if (!strcmp(text, "adaptive"))
		*policy = VMEM_PREFETCH_ADAPTIVE;
	else if (parse_u32(text, policy) || *policy > VMEM_PREFETCH_ADAPTIVE)
		return -1;
	return 0;
}

static int get_policy(int fd)
{
	struct vmem_prefetch_cfg cfg;

	if (ioctl(fd, VMEM_IOC_GET_PREFETCH, &cfg) < 0) {
		perror("VMEM_IOC_GET_PREFETCH");
		return 1;
	}

	printf("%" PRIu32 " %" PRIu32 "\n", cfg.policy, cfg.depth);
	return 0;
}

static int set_policy(int fd, const char *policy_text, const char *depth_text)
{
	struct vmem_prefetch_cfg cfg;

	if (parse_policy(policy_text, &cfg.policy) ||
	    parse_u32(depth_text, &cfg.depth)) {
		fprintf(stderr, "invalid policy or depth\n");
		return 2;
	}

	if (ioctl(fd, VMEM_IOC_SET_PREFETCH, &cfg) < 0) {
		perror("VMEM_IOC_SET_PREFETCH");
		return 1;
	}

	return get_policy(fd);
}

static int send_hint(int fd, const char *offset_text, const char *length_text)
{
	struct vmem_prefetch_hint hint;
	uint64_t offset;
	uint64_t length;

	if (parse_u64(offset_text, &offset) ||
	    parse_u64(length_text, &length) || !length) {
		fprintf(stderr, "invalid hint offset or length\n");
		return 2;
	}
	hint.ssd_offset = offset;
	hint.length = length;

	if (ioctl(fd, VMEM_IOC_PREFETCH_HINT, &hint) < 0) {
		perror("VMEM_IOC_PREFETCH_HINT");
		return 1;
	}

	return 0;
}

static int send_logical_hint(int fd, const char *offset_text,
			     const char *length_text)
{
	struct vmem_logical_range range;
	uint64_t offset;
	uint64_t length;

	if (parse_u64(offset_text, &offset) ||
	    parse_u64(length_text, &length) || !length) {
		fprintf(stderr, "invalid logical hint offset or length\n");
		return 2;
	}
	range.logical_offset = offset;
	range.length = length;
	if (ioctl(fd, VMEM_IOC_PREFETCH_LOGICAL, &range) < 0) {
		perror("VMEM_IOC_PREFETCH_LOGICAL");
		return 1;
	}
	return 0;
}

static int get_layout(int fd)
{
	struct vmem_layout_info info;

	memset(&info, 0, sizeof(info));
	if (ioctl(fd, VMEM_IOC_GET_LAYOUT, &info) < 0) {
		perror("VMEM_IOC_GET_LAYOUT");
		return 1;
	}
	printf("abi_version=%" PRIu32 "\n", info.abi_version);
	printf("struct_size=%" PRIu32 "\n", info.struct_size);
	printf("logical_size=%" PRIu64 "\n", (uint64_t)info.logical_size);
	printf("ram_size=%" PRIu64 "\n", (uint64_t)info.ram_size);
	printf("ssd_size=%" PRIu64 "\n", (uint64_t)info.ssd_size);
	printf("stripe_size=%" PRIu64 "\n", (uint64_t)info.stripe_size);
	printf("cache_limit=%" PRIu64 "\n", (uint64_t)info.cache_limit);
	printf("cache_used=%" PRIu64 "\n", (uint64_t)info.cache_used);
	printf("dirty_bytes=%" PRIu64 "\n", (uint64_t)info.dirty_bytes);
	printf("flags=0x%" PRIx32 "\n", info.flags);
	return 0;
}

static int flush_cache(int fd)
{
	if (ioctl(fd, VMEM_IOC_FLUSH) < 0) {
		perror("VMEM_IOC_FLUSH");
		return 1;
	}
	return 0;
}

int main(int argc, char **argv)
{
	const char *device;
	const char *command;
	int fd;
	int ret;

	if (argc < 3) {
		usage(argv[0]);
		return 2;
	}

	device = argv[1];
	command = argv[2];
	fd = open(device, O_RDWR);
	if (fd < 0) {
		perror(device);
		return 1;
	}

	if (!strcmp(command, "get") && argc == 3)
		ret = get_policy(fd);
	else if (!strcmp(command, "set") && argc == 5)
		ret = set_policy(fd, argv[3], argv[4]);
	else if (!strcmp(command, "hint") && argc == 5)
		ret = send_hint(fd, argv[3], argv[4]);
	else if (!strcmp(command, "logical-hint") && argc == 5)
		ret = send_logical_hint(fd, argv[3], argv[4]);
	else if (!strcmp(command, "layout") && argc == 3)
		ret = get_layout(fd);
	else if (!strcmp(command, "flush") && argc == 3)
		ret = flush_cache(fd);
	else {
		usage(argv[0]);
		ret = 2;
	}

	close(fd);
	return ret;
}
