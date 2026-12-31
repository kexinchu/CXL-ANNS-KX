#define _FILE_OFFSET_BITS 64
#define _XOPEN_SOURCE 700

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "shell.h"
#include "vmem_sw_layout.h"

#define EXPECTED_SSD_SIZE 1920383410176ULL
#define EXPECTED_LOGICAL_SIZE 1954743148544ULL
#define EXPECTED_STRIPE_SIZE 2097152ULL
#define EXPECTED_CACHE_LIMIT 4294967296ULL
#define SSD_TEST_LOGICAL 1048576ULL
#define SAMPLE_COUNT 11U
#define WRITE_REPETITIONS 4096U

static const char expected_bdf[] = "0000:d8:00.0";
static const char expected_namespace[] = "/dev/nvme3n1";
static const char expected_serial[] = "7EU0A01P0XK1";
static const size_t scaling_sizes[] = {
	4096,
	16384,
	65536,
	262144,
	1048576,
	2097152,
};
static volatile sig_atomic_t stop_requested;
static volatile uint64_t scan_sink;
static int stdout_failed;

struct bench_ctx {
	int fd;
	size_t page_size;
	struct vmem_layout_info info;
	struct vmem_sw_layout layout;
	struct vmem_prefetch_cfg original_prefetch;
	uint64_t io_errors_before;
	unsigned char *ssd_backup;
	int backup_valid;
	int prefetch_saved;
	int counters_saved;
	int restored;
};

static void usage(const char *program)
{
	fprintf(stderr, "Usage: %s DEVICE --run\n", program);
}

static int fail_errno(const char *stage, const char *operation)
{
	fprintf(stderr, "FAIL %s: %s: %s\n", stage, operation,
		strerror(errno));
	return 1;
}

static int fail_check(const char *stage, const char *detail)
{
	fprintf(stderr, "FAIL %s: %s\n", stage, detail);
	return 1;
}

static void request_stop(int signal)
{
	(void)signal;
	stop_requested = 1;
}

static int ioctl_retry(int fd, unsigned long request, void *argument)
{
	int ret;

	do {
		ret = ioctl(fd, request, argument);
	} while (ret < 0 && errno == EINTR);
	return ret;
}

static int fsync_retry(int fd)
{
	int ret;

	do {
		ret = fsync(fd);
	} while (ret < 0 && errno == EINTR);
	return ret;
}

static int block_cleanup_signals(void)
{
	sigset_t blocked;

	if (sigemptyset(&blocked) ||
	    sigaddset(&blocked, SIGINT) ||
	    sigaddset(&blocked, SIGTERM))
		return -1;
	return sigprocmask(SIG_BLOCK, &blocked, NULL);
}

static int read_text(const char *path, char *buf, size_t size)
{
	ssize_t length;
	int fd;

	if (!size) {
		errno = EINVAL;
		return -1;
	}
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -1;
	do {
		length = read(fd, buf, size - 1);
	} while (length < 0 && errno == EINTR);
	if (length < 0) {
		close(fd);
		return -1;
	}
	close(fd);
	buf[length] = '\0';
	while (length > 0 &&
	       (buf[length - 1] == '\n' || buf[length - 1] == '\r' ||
		buf[length - 1] == ' ' || buf[length - 1] == '\t'))
		buf[--length] = '\0';
	return 0;
}

static int require_text(const char *path, const char *expected)
{
	char actual[256];

	if (read_text(path, actual, sizeof(actual)))
		return fail_errno("identity", path);
	if (strcmp(actual, expected)) {
		fprintf(stderr, "FAIL identity: %s is '%s', expected '%s'\n",
			path, actual, expected);
		return 1;
	}
	return 0;
}

static int read_u64_attr(const char *name, uint64_t *value)
{
	char path[256];
	char text[64];
	char *end;
	unsigned long long parsed;
	int length;

	length = snprintf(path, sizeof(path), "/sys/class/vmem/vmem0/%s",
			  name);
	if (length < 0 || (size_t)length >= sizeof(path)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	if (read_text(path, text, sizeof(text)))
		return -1;
	errno = 0;
	parsed = strtoull(text, &end, 0);
	if (errno || !text[0] || *end) {
		errno = EINVAL;
		return -1;
	}
	*value = parsed;
	return 0;
}

static int require_u64_attr(const char *name, uint64_t expected)
{
	uint64_t actual;

	if (read_u64_attr(name, &actual))
		return fail_errno("identity", name);
	if (actual != expected) {
		fprintf(stderr,
			"FAIL identity: %s=%" PRIu64 ", expected %" PRIu64 "\n",
			name, actual, expected);
		return 1;
	}
	return 0;
}

static int validate_device_path(const char *device)
{
	char resolved[4096];
	struct stat st;

	if (!realpath(device, resolved))
		return fail_errno("identity", "device realpath");
	if (strcmp(resolved, "/dev/vmem0"))
		return fail_check("identity",
				  "device must resolve to /dev/vmem0");
	if (lstat(resolved, &st) || !S_ISCHR(st.st_mode))
		return fail_errno("identity", "/dev/vmem0");
	return 0;
}

static int require_backing_ancestry(void)
{
	char resolved[4096];

	if (!realpath("/sys/class/block/nvme3n1/device", resolved))
		return fail_errno("identity", "nvme3n1 ancestry");
	if (!strstr(resolved, expected_bdf))
		return fail_check("identity",
				  "nvme3n1 ancestry does not contain d8");
	return 0;
}

static int validate_pinned_identity(struct bench_ctx *ctx)
{
	struct stat fd_stat;
	struct stat path_stat;

	if (fstat(ctx->fd, &fd_stat))
		return fail_errno("identity", "fstat vmem fd");
	if (stat("/dev/vmem0", &path_stat))
		return fail_errno("identity", "stat /dev/vmem0");
	if (!S_ISCHR(fd_stat.st_mode) || fd_stat.st_rdev != path_stat.st_rdev)
		return fail_check("identity",
				  "open fd is not the current /dev/vmem0");
	if (require_text("/sys/class/vmem/vmem0/target_bdf",
			 expected_bdf) ||
	    require_text("/sys/class/vmem/vmem0/nvme_dev",
			 expected_namespace) ||
	    require_text("/sys/class/nvme/nvme3/serial",
			 expected_serial) ||
	    require_u64_attr("ssd_size", EXPECTED_SSD_SIZE) ||
	    require_u64_attr("size", EXPECTED_LOGICAL_SIZE) ||
	    require_u64_attr("stripe_size", EXPECTED_STRIPE_SIZE) ||
	    require_u64_attr("cache_limit", EXPECTED_CACHE_LIMIT) ||
	    require_backing_ancestry())
		return 1;
	return 0;
}

static int get_layout(struct bench_ctx *ctx)
{
	struct vmem_sw_layout *layout = &ctx->layout;

	memset(&ctx->info, 0, sizeof(ctx->info));
	if (ioctl(ctx->fd, VMEM_IOC_GET_LAYOUT, &ctx->info) < 0)
		return fail_errno("identity", "VMEM_IOC_GET_LAYOUT");
	if (ctx->info.abi_version != VMEM_LAYOUT_ABI_VERSION ||
	    ctx->info.struct_size != sizeof(ctx->info) ||
	    ctx->info.logical_size != EXPECTED_LOGICAL_SIZE ||
	    ctx->info.ssd_size != EXPECTED_SSD_SIZE ||
	    ctx->info.stripe_size != EXPECTED_STRIPE_SIZE ||
	    ctx->info.cache_limit != EXPECTED_CACHE_LIMIT ||
	    ctx->info.logical_size != ctx->info.ram_size + ctx->info.ssd_size ||
	    ctx->info.ram_size % ctx->info.stripe_size)
		return fail_check("identity", "layout ABI or geometry mismatch");

	memset(layout, 0, sizeof(*layout));
	layout->ram_size = ctx->info.ram_size;
	layout->ssd_size = ctx->info.ssd_size;
	layout->logical_size = ctx->info.logical_size;
	layout->stripe_size = ctx->info.stripe_size;
	layout->ram_stripes = layout->ram_size / layout->stripe_size;
	layout->ssd_stripes = layout->ssd_size / layout->stripe_size;
	layout->full_stripes = layout->ram_stripes + layout->ssd_stripes;
	if (!layout->full_stripes)
		return fail_check("identity", "zero full-stripe count");
	layout->full_span = layout->full_stripes * layout->stripe_size;
	layout->ssd_tail = layout->ssd_size -
			   layout->ssd_stripes * layout->stripe_size;
	if (layout->full_span + layout->ssd_tail != layout->logical_size)
		return fail_check("identity", "layout span mismatch");
	return 0;
}

static int find_next_stripe(struct bench_ctx *ctx, uint32_t tier,
			    uint64_t *cursor, uint64_t *logical_out)
{
	struct vmem_sw_mapping mapping;
	uint64_t logical;

	logical = (*cursor / ctx->layout.stripe_size) *
		  ctx->layout.stripe_size;
	if (logical < *cursor)
		logical += ctx->layout.stripe_size;
	while (logical < ctx->layout.full_span) {
		if (vmem_sw_map_offset(&ctx->layout, logical, &mapping))
			return -1;
		if (mapping.tier == tier &&
		    mapping.contiguous == ctx->layout.stripe_size) {
			*logical_out = logical;
			*cursor = logical + ctx->layout.stripe_size;
			return 0;
		}
		logical += ctx->layout.stripe_size;
	}
	errno = ENOSPC;
	return -1;
}

static int map_tier_range(struct bench_ctx *ctx, uint64_t logical,
			  uint32_t tier, size_t size, int protection,
			  void **address)
{
	struct vmem_sw_mapping mapping;

	if (!size || size > ctx->layout.stripe_size ||
	    logical % ctx->page_size ||
	    vmem_sw_map_offset(&ctx->layout, logical, &mapping) ||
	    mapping.tier != tier || mapping.contiguous < size) {
		errno = EINVAL;
		return -1;
	}
	*address = mmap(NULL, size, protection, MAP_SHARED, ctx->fd,
			(off_t)logical);
	return *address == MAP_FAILED ? -1 : 0;
}

static uint64_t elapsed_ns(const struct timespec *start,
			   const struct timespec *end)
{
	uint64_t seconds;
	int64_t nanoseconds;

	seconds = (uint64_t)(end->tv_sec - start->tv_sec);
	nanoseconds = end->tv_nsec - start->tv_nsec;
	if (nanoseconds < 0) {
		seconds--;
		nanoseconds += 1000000000LL;
	}
	return seconds * 1000000000ULL + (uint64_t)nanoseconds;
}

static uint64_t scan_range(const volatile unsigned char *address, size_t size)
{
	uint64_t sum = 0;
	size_t offset;

	for (offset = 0; offset < size; offset += 64)
		sum += address[offset];
	scan_sink ^= sum;
	return sum;
}

static int time_scan(const volatile unsigned char *address, size_t size,
		     uint64_t *nanoseconds)
{
	struct timespec start;
	struct timespec end;

	if (clock_gettime(CLOCK_MONOTONIC_RAW, &start))
		return -1;
	scan_range(address, size);
	if (clock_gettime(CLOCK_MONOTONIC_RAW, &end))
		return -1;
	*nanoseconds = elapsed_ns(&start, &end);
	if (!*nanoseconds)
		*nanoseconds = 1;
	return 0;
}

static int emit_sample(const char *metric, const char *tier, size_t size,
		       unsigned int sample, uint64_t nanoseconds)
{
	double latency_us = (double)nanoseconds / 1000.0;
	double bandwidth = (double)size * 1000000000.0 /
			   (double)nanoseconds / (1024.0 * 1024.0);

	if (printf("%s,%s,%zu,%u,%.6f,%.6f\n", metric, tier, size,
		   sample, latency_us, bandwidth) < 0) {
		stdout_failed = 1;
		return -1;
	}
	return 0;
}

static int measure_hot_reads(struct bench_ctx *ctx, uint32_t tier,
			     const char *metric, const char *tier_name,
			     uint64_t *cursor)
{
	volatile unsigned char *address;
	uint64_t logical;
	size_t size_index;
	unsigned int sample;

	if (find_next_stripe(ctx, tier, cursor, &logical) ||
	    map_tier_range(ctx, logical, tier, ctx->layout.stripe_size,
			   PROT_READ, (void **)&address))
		return fail_errno(metric, "hot stripe mmap");
	scan_range(address, ctx->layout.stripe_size);
	for (size_index = 0;
	     size_index < sizeof(scaling_sizes) / sizeof(scaling_sizes[0]);
	     size_index++) {
		for (sample = 1; sample <= SAMPLE_COUNT; sample++) {
			uint64_t nanoseconds;

			if (stop_requested) {
				errno = EINTR;
				munmap((void *)address,
				       ctx->layout.stripe_size);
				return -1;
			}
			if (time_scan(address, scaling_sizes[size_index],
				      &nanoseconds)) {
				munmap((void *)address,
				       ctx->layout.stripe_size);
				return fail_errno(metric, "clock_gettime");
			}
			if (emit_sample(metric, tier_name,
					scaling_sizes[size_index], sample,
					nanoseconds)) {
				munmap((void *)address,
				       ctx->layout.stripe_size);
				return fail_errno(metric, "CSV output");
			}
		}
	}
	munmap((void *)address, ctx->layout.stripe_size);
	return 0;
}

static int measure_cold_reads(struct bench_ctx *ctx, uint32_t tier,
			      const char *metric, const char *tier_name,
			      uint64_t *cursor)
{
	size_t size_index;
	unsigned int sample;

	for (size_index = 0;
	     size_index < sizeof(scaling_sizes) / sizeof(scaling_sizes[0]);
	     size_index++) {
		for (sample = 1; sample <= SAMPLE_COUNT; sample++) {
			volatile unsigned char *address;
			uint64_t nanoseconds;
			uint64_t logical;
			size_t size = scaling_sizes[size_index];

			if (stop_requested) {
				errno = EINTR;
				return -1;
			}
			if (find_next_stripe(ctx, tier, cursor, &logical) ||
			    map_tier_range(ctx, logical, tier, size, PROT_READ,
					   (void **)&address))
				return fail_errno(metric, "fresh stripe mmap");
			if (time_scan(address, size, &nanoseconds)) {
				munmap((void *)address, size);
				return fail_errno(metric, "clock_gettime");
			}
			munmap((void *)address, size);
			if (emit_sample(metric, tier_name, size, sample,
					nanoseconds))
				return fail_errno(metric, "CSV output");
		}
	}
	return 0;
}

static int save_and_disable_prefetch(struct bench_ctx *ctx)
{
	struct vmem_prefetch_cfg disabled = {
		.policy = VMEM_PREFETCH_OFF,
		.depth = 0,
	};

	if (ioctl(ctx->fd, VMEM_IOC_GET_PREFETCH,
		  &ctx->original_prefetch) < 0)
		return fail_errno("prefetch", "VMEM_IOC_GET_PREFETCH");
	ctx->prefetch_saved = 1;
	if (ioctl(ctx->fd, VMEM_IOC_SET_PREFETCH, &disabled) < 0)
		return fail_errno("prefetch", "VMEM_IOC_SET_PREFETCH");
	return 0;
}

static int restore_prefetch(struct bench_ctx *ctx)
{
	struct vmem_prefetch_cfg actual;

	if (!ctx->prefetch_saved)
		return 0;
	if (ioctl_retry(ctx->fd, VMEM_IOC_SET_PREFETCH,
			&ctx->original_prefetch) < 0)
		return fail_errno("recovery", "restore prefetch");
	if (ioctl_retry(ctx->fd, VMEM_IOC_GET_PREFETCH, &actual) < 0)
		return fail_errno("recovery", "verify prefetch");
	if (memcmp(&actual, &ctx->original_prefetch, sizeof(actual)))
		return fail_check("recovery", "prefetch restore mismatch");
	ctx->prefetch_saved = 0;
	return 0;
}

static int verify_ssd_test_mapping(struct bench_ctx *ctx)
{
	struct vmem_sw_mapping mapping;

	if (vmem_sw_map_offset(&ctx->layout, SSD_TEST_LOGICAL, &mapping) ||
	    mapping.tier != VMEM_SW_TIER_SSD ||
	    mapping.contiguous < ctx->page_size ||
	    SSD_TEST_LOGICAL % ctx->page_size)
		return fail_check("identity",
				  "SSD test page is not SSD-backed");
	return 0;
}

static int backup_ssd_page(struct bench_ctx *ctx)
{
	unsigned char *address;

	ctx->ssd_backup = malloc(ctx->page_size);
	if (!ctx->ssd_backup)
		return fail_errno("ssd-write", "backup malloc");
	if (map_tier_range(ctx, SSD_TEST_LOGICAL, VMEM_SW_TIER_SSD,
			   ctx->page_size, PROT_READ, (void **)&address))
		return fail_errno("ssd-write", "backup mmap");
	memcpy(ctx->ssd_backup, address, ctx->page_size);
	munmap(address, ctx->page_size);
	ctx->backup_valid = 1;
	return 0;
}

static int verify_ssd_page(struct bench_ctx *ctx)
{
	unsigned char *address;
	int mismatch;

	if (map_tier_range(ctx, SSD_TEST_LOGICAL, VMEM_SW_TIER_SSD,
			   ctx->page_size, PROT_READ, (void **)&address))
		return fail_errno("recovery", "verify mmap");
	mismatch = memcmp(address, ctx->ssd_backup, ctx->page_size);
	munmap(address, ctx->page_size);
	if (mismatch)
		return fail_check("recovery", "SSD page restore mismatch");
	return 0;
}

static int restore_ssd_page(struct bench_ctx *ctx)
{
	unsigned char *address;

	if (!ctx->backup_valid || ctx->restored)
		return 0;
	if (map_tier_range(ctx, SSD_TEST_LOGICAL, VMEM_SW_TIER_SSD,
			   ctx->page_size, PROT_READ | PROT_WRITE,
			   (void **)&address))
		return fail_errno("recovery", "restore mmap");
	memcpy(address, ctx->ssd_backup, ctx->page_size);
	if (fsync_retry(ctx->fd)) {
		munmap(address, ctx->page_size);
		return fail_errno("recovery", "restore fsync");
	}
	munmap(address, ctx->page_size);
	if (verify_ssd_page(ctx))
		return 1;
	ctx->restored = 1;
	return 0;
}

static int measure_cached_write(struct bench_ctx *ctx,
				volatile unsigned char *address)
{
	unsigned int sample;

	for (sample = 1; sample <= SAMPLE_COUNT; sample++) {
		struct timespec start;
		struct timespec end;
		uint64_t total_ns;
		uint64_t average_ns;
		unsigned int repetition;

		if (stop_requested) {
			errno = EINTR;
			return -1;
		}
		if (clock_gettime(CLOCK_MONOTONIC_RAW, &start))
			return fail_errno("ssd_cached_write", "clock start");
		for (repetition = 0; repetition < WRITE_REPETITIONS;
		     repetition++) {
			memset((void *)address,
			       (int)(sample + repetition), ctx->page_size);
			/*
			 * Each iteration is one measured 4 KiB cache write.
			 * Prevent the compiler from coalescing memsets.
			 */
			__asm__ __volatile__("" : : : "memory");
		}
		if (clock_gettime(CLOCK_MONOTONIC_RAW, &end))
			return fail_errno("ssd_cached_write", "clock end");
		total_ns = elapsed_ns(&start, &end);
		average_ns = total_ns / WRITE_REPETITIONS;
		if (!average_ns)
			average_ns = 1;
		if (emit_sample("ssd_cached_write", "ssd", ctx->page_size,
				sample, average_ns))
			return fail_errno("ssd_cached_write", "CSV output");
	}
	return 0;
}

static int measure_fsync(struct bench_ctx *ctx,
			 volatile unsigned char *address)
{
	unsigned int sample;

	if (fsync_retry(ctx->fd))
		return fail_errno("ssd_fsync", "initial fsync");
	for (sample = 1; sample <= SAMPLE_COUNT; sample++) {
		struct timespec start;
		struct timespec end;
		uint64_t nanoseconds;

		if (stop_requested) {
			errno = EINTR;
			return -1;
		}
		if (clock_gettime(CLOCK_MONOTONIC_RAW, &start))
			return fail_errno("ssd_fsync", "clock start");
		memset((void *)address, (int)(0xa0U + sample),
		       ctx->page_size);
		if (fsync_retry(ctx->fd))
			return fail_errno("ssd_fsync", "fsync");
		if (clock_gettime(CLOCK_MONOTONIC_RAW, &end))
			return fail_errno("ssd_fsync", "clock end");
		nanoseconds = elapsed_ns(&start, &end);
		if (!nanoseconds)
			nanoseconds = 1;
		if (emit_sample("ssd_fsync", "ssd", ctx->page_size, sample,
				nanoseconds))
			return fail_errno("ssd_fsync", "CSV output");
	}
	return 0;
}

static int measure_bounded_writes(struct bench_ctx *ctx)
{
	volatile unsigned char *address;
	int ret = 1;

	if (verify_ssd_test_mapping(ctx) || backup_ssd_page(ctx))
		return 1;
	if (map_tier_range(ctx, SSD_TEST_LOGICAL, VMEM_SW_TIER_SSD,
			   ctx->page_size, PROT_READ | PROT_WRITE,
			   (void **)&address))
		return fail_errno("ssd-write", "test mmap");
	if (measure_cached_write(ctx, address) ||
	    measure_fsync(ctx, address))
		goto out;
	ret = 0;
out:
	munmap((void *)address, ctx->page_size);
	return ret;
}

static int run_measurements(struct bench_ctx *ctx)
{
	uint64_t ram_cursor = 0;
	uint64_t ssd_cursor = 0;

	if (measure_hot_reads(ctx, VMEM_SW_TIER_RAM, "ram_hot_read",
			      "ram", &ram_cursor) ||
	    measure_cold_reads(ctx, VMEM_SW_TIER_RAM,
			       "ram_cold_fault_read", "ram", &ram_cursor) ||
	    measure_hot_reads(ctx, VMEM_SW_TIER_SSD,
			      "ssd_cache_hot_read", "ssd", &ssd_cursor) ||
	    measure_cold_reads(ctx, VMEM_SW_TIER_SSD,
			       "ssd_cold_fault_read", "ssd", &ssd_cursor) ||
	    measure_bounded_writes(ctx))
		return 1;
	return 0;
}

static int cleanup_benchmark(struct bench_ctx *ctx)
{
	uint64_t dirty;
	uint64_t io_errors;
	int ret = 0;

	if (restore_ssd_page(ctx))
		ret = 1;
	if (restore_prefetch(ctx))
		ret = 1;
	if (ctx->fd >= 0 && ctx->counters_saved) {
		if (read_u64_attr("dirty_bytes", &dirty))
			ret = fail_errno("recovery", "dirty_bytes");
		else if (dirty)
			ret = fail_check("recovery",
					 "dirty bytes remain after cleanup");
		if (read_u64_attr("io_errors", &io_errors))
			ret = fail_errno("recovery", "io_errors");
		else if (io_errors != ctx->io_errors_before)
			ret = fail_check("recovery", "io_errors increased");
	}
	return ret;
}

int main(int argc, char **argv)
{
	struct bench_ctx ctx = { .fd = -1 };
	struct sigaction action = { .sa_handler = request_stop };
	struct sigaction ignore = { .sa_handler = SIG_IGN };
	long page_size;
	int cleanup_status;
	int status = 1;

	if (argc != 3) {
		usage(argv[0]);
		return 2;
	}
	if (strcmp(argv[2], "--run")) {
		fprintf(stderr, "explicit --run approval is required\n");
		usage(argv[0]);
		return 2;
	}
	if (validate_device_path(argv[1]))
		return 2;
	sigemptyset(&action.sa_mask);
	sigemptyset(&ignore.sa_mask);
	if (sigaction(SIGINT, &action, NULL) ||
	    sigaction(SIGTERM, &action, NULL) ||
	    sigaction(SIGPIPE, &ignore, NULL))
		return fail_errno("identity", "sigaction");
	page_size = sysconf(_SC_PAGESIZE);
	if (page_size <= 0)
		return fail_check("identity", "cannot determine page size");
	ctx.page_size = (size_t)page_size;
	if (ctx.page_size != 4096)
		return fail_check("identity", "benchmark requires 4 KiB pages");

	ctx.fd = open(argv[1], O_RDWR | O_CLOEXEC);
	if (ctx.fd < 0)
		return fail_errno("identity", "open");
	if (validate_pinned_identity(&ctx) || get_layout(&ctx)) {
		status = 2;
		goto out;
	}
	if (read_u64_attr("io_errors", &ctx.io_errors_before))
		goto out;
	ctx.counters_saved = 1;
	if (save_and_disable_prefetch(&ctx))
		goto out;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (puts("metric,tier,size_bytes,sample,latency_us,bandwidth_mib_s") ==
	    EOF) {
		stdout_failed = 1;
		fail_errno("output", "CSV header");
		goto out;
	}
	if (run_measurements(&ctx))
		goto out;
	if (fflush(stdout) == EOF || ferror(stdout) || stdout_failed) {
		if (!errno)
			errno = EIO;
		fail_errno("output", "CSV flush");
		goto out;
	}
	status = 0;
out:
	if (block_cleanup_signals()) {
		fail_errno("recovery", "block cleanup signals");
		status = 1;
	}
	cleanup_status = cleanup_benchmark(&ctx);
	if (cleanup_status)
		status = 1;
	if (ctx.backup_valid && !ctx.restored)
		fprintf(stderr,
			"RESTORE FAILED: SSD logical offset %" PRIu64
			" may still contain benchmark data\n",
			(uint64_t)SSD_TEST_LOGICAL);
	if (!status)
		fprintf(stderr,
			"SUMMARY PASS samples=%u ssd_test_logical=%" PRIu64
			" scan_sink=%" PRIu64 "\n",
			SAMPLE_COUNT, (uint64_t)SSD_TEST_LOGICAL,
			(uint64_t)scan_sink);
	free(ctx.ssd_backup);
	if (ctx.fd >= 0)
		close(ctx.fd);
	return status;
}
