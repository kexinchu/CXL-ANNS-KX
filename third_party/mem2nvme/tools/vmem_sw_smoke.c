#define _FILE_OFFSET_BITS 64
#define _XOPEN_SOURCE 700

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include "shell.h"
#include "vmem_sw_layout.h"

static void usage(const char *program)
{
	fprintf(stderr,
		"Usage:\n"
		"  %s DEVICE info\n"
		"  %s DEVICE classify LOGICAL_OFFSET\n"
		"  %s DEVICE alias LOGICAL_OFFSET\n"
		"  %s DEVICE concurrent-read LOGICAL_OFFSET\n"
		"  %s DEVICE mmap-reject LOGICAL_OFFSET\n"
		"  %s DEVICE write-page LOGICAL_OFFSET BYTE\n"
		"  %s DEVICE dirty-page LOGICAL_OFFSET BYTE\n"
		"  %s DEVICE mprotect-dirty LOGICAL_OFFSET BYTE\n"
		"  %s DEVICE read-page LOGICAL_OFFSET BYTE\n",
		program, program, program, program, program, program, program,
		program, program);
}

static int parse_u64(const char *text, uint64_t *value)
{
	unsigned long long parsed;
	char *end;

	errno = 0;
	parsed = strtoull(text, &end, 0);
	if (errno || !text[0] || *end)
		return -1;
	*value = parsed;
	return 0;
}

static int get_layout(int fd, struct vmem_layout_info *info,
		      struct vmem_sw_layout *layout)
{
	memset(info, 0, sizeof(*info));
	if (ioctl(fd, VMEM_IOC_GET_LAYOUT, info) < 0) {
		perror("VMEM_IOC_GET_LAYOUT");
		return -1;
	}
	if (info->abi_version != VMEM_LAYOUT_ABI_VERSION ||
	    info->struct_size != sizeof(*info) || !info->stripe_size ||
	    info->logical_size != info->ram_size + info->ssd_size ||
	    info->ram_size % info->stripe_size) {
		fprintf(stderr, "invalid vmem layout response\n");
		return -1;
	}

	memset(layout, 0, sizeof(*layout));
	layout->ram_size = info->ram_size;
	layout->ssd_size = info->ssd_size;
	layout->logical_size = info->logical_size;
	layout->stripe_size = info->stripe_size;
	layout->ram_stripes = info->ram_size / info->stripe_size;
	layout->ssd_stripes = info->ssd_size / info->stripe_size;
	layout->full_stripes = layout->ram_stripes + layout->ssd_stripes;
	layout->full_span = layout->full_stripes * layout->stripe_size;
	layout->ssd_tail = layout->ssd_size % layout->stripe_size;
	if (layout->full_span + layout->ssd_tail != layout->logical_size) {
		fprintf(stderr, "inconsistent vmem stripe geometry\n");
		return -1;
	}
	return 0;
}

static void print_info(const struct vmem_layout_info *info)
{
	printf("logical_size=%" PRIu64 "\n", (uint64_t)info->logical_size);
	printf("ram_size=%" PRIu64 "\n", (uint64_t)info->ram_size);
	printf("ssd_size=%" PRIu64 "\n", (uint64_t)info->ssd_size);
	printf("stripe_size=%" PRIu64 "\n", (uint64_t)info->stripe_size);
	printf("cache_limit=%" PRIu64 "\n", (uint64_t)info->cache_limit);
	printf("cache_used=%" PRIu64 "\n", (uint64_t)info->cache_used);
	printf("dirty_bytes=%" PRIu64 "\n", (uint64_t)info->dirty_bytes);
}

static int classify(const struct vmem_sw_layout *layout, uint64_t offset,
		    struct vmem_sw_mapping *mapping)
{
	if (vmem_sw_map_offset(layout, offset, mapping)) {
		fprintf(stderr, "logical offset is out of range\n");
		return -1;
	}
	printf("tier=%s tier_offset=%" PRIu64 " contiguous=%" PRIu64 "\n",
	       mapping->tier == VMEM_SW_TIER_RAM ? "ram" : "ssd",
	       (uint64_t)mapping->tier_offset, (uint64_t)mapping->contiguous);
	return 0;
}

static int validate_page(const struct vmem_sw_layout *layout, uint64_t offset,
			 size_t page_size)
{
	if (offset % page_size || offset >= layout->logical_size ||
	    page_size > layout->logical_size - offset) {
		fprintf(stderr, "offset must name one aligned in-range page\n");
		return -1;
	}
	return 0;
}

static int mmap_reject_page(int fd, uint64_t offset, size_t page_size)
{
	void *address;

	address = mmap(NULL, page_size, PROT_READ, MAP_SHARED, fd,
		       (off_t)offset);
	if (address == MAP_FAILED)
		return 0;
	munmap(address, page_size);
	fprintf(stderr, "kernel mmap accepted rejected-range test\n");
	return 1;
}

static int alias_page(int fd, const struct vmem_sw_layout *layout,
		      uint64_t offset, size_t page_size)
{
	struct vmem_sw_mapping mapping;
	volatile unsigned char *first;
	volatile unsigned char *second;
	unsigned char original;
	unsigned char changed;
	int ret = 1;

	if (validate_page(layout, offset, page_size) ||
	    classify(layout, offset, &mapping))
		return 2;
	first = mmap(NULL, page_size, PROT_READ | PROT_WRITE, MAP_SHARED,
		     fd, (off_t)offset);
	if (first == MAP_FAILED) {
		perror("mmap first");
		return 1;
	}
	second = mmap(NULL, page_size, PROT_READ | PROT_WRITE, MAP_SHARED,
		      fd, (off_t)offset);
	if (second == MAP_FAILED) {
		perror("mmap second");
		munmap((void *)first, page_size);
		return 1;
	}

	original = second[0];
	changed = original ^ 0xff;
	first[0] = changed;
	if (second[0] != changed) {
		fprintf(stderr, "alias coherence mismatch\n");
		goto out;
	}
	first[0] = original;
	if (fsync(fd)) {
		perror("fsync");
		goto out;
	}
	ret = 0;
out:
	munmap((void *)second, page_size);
	munmap((void *)first, page_size);
	return ret;
}

struct concurrent_read {
	pthread_barrier_t *barrier;
	volatile unsigned char *address;
	unsigned char observed;
	int error;
};

static void *concurrent_read_worker(void *opaque)
{
	struct concurrent_read *read = opaque;
	int ret;

	ret = pthread_barrier_wait(read->barrier);
	if (ret && ret != PTHREAD_BARRIER_SERIAL_THREAD) {
		read->error = ret;
		return NULL;
	}
	read->observed = read->address[0];
	return NULL;
}

static int concurrent_read_page(int fd, const struct vmem_sw_layout *layout,
				uint64_t offset, size_t page_size)
{
	struct vmem_sw_mapping mapping;
	struct concurrent_read reads[2] = { 0 };
	pthread_barrier_t barrier;
	pthread_t threads[2];
	unsigned int created = 0;
	unsigned int i;
	int ret = 1;

	if (validate_page(layout, offset, page_size) ||
	    classify(layout, offset, &mapping))
		return 2;
	if (pthread_barrier_init(&barrier, NULL, 2)) {
		fprintf(stderr, "pthread_barrier_init failed\n");
		return 1;
	}
	for (i = 0; i < 2; i++) {
		reads[i].barrier = &barrier;
		reads[i].address = mmap(NULL, page_size, PROT_READ, MAP_SHARED,
					fd, (off_t)offset);
		if (reads[i].address == MAP_FAILED) {
			reads[i].address = NULL;
			perror("mmap concurrent");
			goto out;
		}
		if (pthread_create(&threads[i], NULL, concurrent_read_worker,
				   &reads[i])) {
			fprintf(stderr, "pthread_create failed\n");
			goto out;
		}
		created++;
	}
	for (i = 0; i < created; i++)
		pthread_join(threads[i], NULL);
	created = 0;
	if (reads[0].error || reads[1].error ||
	    reads[0].observed != reads[1].observed) {
		fprintf(stderr, "concurrent read mismatch\n");
		goto out;
	}
	ret = 0;
out:
	for (i = 0; i < created; i++)
		pthread_cancel(threads[i]);
	for (i = 0; i < created; i++)
		pthread_join(threads[i], NULL);
	for (i = 0; i < 2; i++) {
		if (reads[i].address)
			munmap((void *)reads[i].address, page_size);
	}
	pthread_barrier_destroy(&barrier);
	return ret;
}

static int write_page(int fd, const struct vmem_sw_layout *layout,
		      uint64_t offset, unsigned char value, size_t page_size,
		      int flush)
{
	struct vmem_sw_mapping mapping;
	void *address;
	int ret = 0;

	if (validate_page(layout, offset, page_size) ||
	    classify(layout, offset, &mapping))
		return 2;
	address = mmap(NULL, page_size, PROT_READ | PROT_WRITE, MAP_SHARED,
		       fd, (off_t)offset);
	if (address == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	memset(address, value, page_size);
	if (flush && fsync(fd)) {
		perror("fsync");
		ret = 1;
	}
	munmap(address, page_size);
	return ret;
}

static int mprotect_dirty_page(int fd, const struct vmem_sw_layout *layout,
			       uint64_t offset, unsigned char value,
			       size_t page_size)
{
	struct vmem_sw_mapping mapping;
	volatile unsigned char *address;
	unsigned char observed;

	if (validate_page(layout, offset, page_size) ||
	    classify(layout, offset, &mapping))
		return 2;
	address = mmap(NULL, page_size, PROT_READ | PROT_WRITE, MAP_SHARED,
		       fd, (off_t)offset);
	if (address == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	if (mprotect((void *)address, page_size, PROT_READ)) {
		perror("mprotect read");
		munmap((void *)address, page_size);
		return 1;
	}
	observed = address[0];
	(void)observed;
	if (mprotect((void *)address, page_size, PROT_READ | PROT_WRITE)) {
		perror("mprotect write");
		munmap((void *)address, page_size);
		return 1;
	}
	memset((void *)address, value, page_size);
	munmap((void *)address, page_size);
	return 0;
}

static int read_page(int fd, const struct vmem_sw_layout *layout,
		     uint64_t offset, unsigned char value, size_t page_size)
{
	struct vmem_sw_mapping mapping;
	const unsigned char *address;
	size_t i;
	int ret = 0;

	if (validate_page(layout, offset, page_size) ||
	    classify(layout, offset, &mapping))
		return 2;
	address = mmap(NULL, page_size, PROT_READ, MAP_SHARED,
		       fd, (off_t)offset);
	if (address == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	for (i = 0; i < page_size; i++) {
		if (address[i] != value) {
			fprintf(stderr,
				"byte mismatch at page offset %zu: 0x%02x\n",
				i, address[i]);
			ret = 1;
			break;
		}
	}
	munmap((void *)address, page_size);
	return ret;
}

int main(int argc, char **argv)
{
	struct vmem_layout_info info;
	struct vmem_sw_layout layout;
	struct vmem_sw_mapping mapping;
	uint64_t offset;
	uint64_t byte;
	long page_size;
	int fd;
	int ret;

	if (argc < 3) {
		usage(argv[0]);
		return 2;
	}
	fd = open(argv[1], O_RDWR);
	if (fd < 0) {
		perror(argv[1]);
		return 1;
	}
	if (get_layout(fd, &info, &layout)) {
		close(fd);
		return 1;
	}
	page_size = sysconf(_SC_PAGESIZE);
	if (page_size <= 0) {
		fprintf(stderr, "cannot determine page size\n");
		close(fd);
		return 1;
	}

	if (!strcmp(argv[2], "info") && argc == 3) {
		print_info(&info);
		ret = 0;
	} else if (!strcmp(argv[2], "classify") && argc == 4 &&
		   !parse_u64(argv[3], &offset)) {
		ret = classify(&layout, offset, &mapping) ? 2 : 0;
	} else if (!strcmp(argv[2], "alias") && argc == 4 &&
		   !parse_u64(argv[3], &offset)) {
		ret = alias_page(fd, &layout, offset, page_size);
	} else if (!strcmp(argv[2], "concurrent-read") && argc == 4 &&
		   !parse_u64(argv[3], &offset)) {
		ret = concurrent_read_page(fd, &layout, offset, page_size);
	} else if (!strcmp(argv[2], "mmap-reject") && argc == 4 &&
		   !parse_u64(argv[3], &offset)) {
		ret = mmap_reject_page(fd, offset, page_size);
	} else if (!strcmp(argv[2], "write-page") && argc == 5 &&
		   !parse_u64(argv[3], &offset) &&
		   !parse_u64(argv[4], &byte) && byte <= UINT8_MAX) {
		ret = write_page(fd, &layout, offset, byte, page_size, 1);
	} else if (!strcmp(argv[2], "dirty-page") && argc == 5 &&
		   !parse_u64(argv[3], &offset) &&
		   !parse_u64(argv[4], &byte) && byte <= UINT8_MAX) {
		ret = write_page(fd, &layout, offset, byte, page_size, 0);
	} else if (!strcmp(argv[2], "mprotect-dirty") && argc == 5 &&
		   !parse_u64(argv[3], &offset) &&
		   !parse_u64(argv[4], &byte) && byte <= UINT8_MAX) {
		ret = mprotect_dirty_page(fd, &layout, offset, byte,
					  page_size);
	} else if (!strcmp(argv[2], "read-page") && argc == 5 &&
		   !parse_u64(argv[3], &offset) &&
		   !parse_u64(argv[4], &byte) && byte <= UINT8_MAX) {
		ret = read_page(fd, &layout, offset, byte, page_size);
	} else {
		usage(argv[0]);
		ret = 2;
	}

	close(fd);
	return ret;
}
