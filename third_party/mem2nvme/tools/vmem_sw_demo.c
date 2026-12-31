#define _FILE_OFFSET_BITS 64
#define _XOPEN_SOURCE 700

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "shell.h"
#include "vmem_sw_layout.h"

#define EXPECTED_SSD_SIZE 1920383410176ULL
#define EXPECTED_LOGICAL_SIZE 1954743148544ULL
#define EXPECTED_CACHE_LIMIT 4294967296ULL
#define SSD_TEST_LOGICAL 1048576ULL

static const char expected_bdf[] = "0000:d8:00.0";
static const char expected_namespace[] = "/dev/nvme3n1";
static const char expected_serial[] = "7EU0A01P0XK1";
static volatile sig_atomic_t stop_requested;

struct demo_ctx {
	int fd;
	size_t page_size;
	struct vmem_info info;
	struct vmem_layout_info info_layout;
	struct vmem_sw_layout layout;
	struct vmem_prefetch_cfg original_prefetch;
	uint64_t io_errors_before;
	uint64_t ssd_test_ssd_offset;
	uint64_t ram_test_logical;
	uint64_t race_ram_logical;
	uint64_t race_ssd_logical;
	unsigned char *ssd_backup;
	int backup_valid;
	int prefetch_saved;
	int counters_saved;
	int restored;
};

static void usage(const char *program)
{
	fprintf(stderr,
		"Usage: %s DEVICE --run-all\n"
		"Runs: identity-and-abi, prefetch-and-ranges, "
		"mmap-and-concurrency, dirty-writeback-and-restore\n",
		program);
}

static int fail_errno(const char *check, const char *operation)
{
	fprintf(stderr, "FAIL %s: %s: %s\n", check, operation,
		strerror(errno));
	return 1;
}

static int fail_check(const char *check, const char *detail)
{
	fprintf(stderr, "FAIL %s: %s\n", check, detail);
	return 1;
}

static void pass(const char *check)
{
	printf("PASS %s\n", check);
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

	if (!size)
		return -1;
	fd = open(path, O_RDONLY);
	if (fd < 0)
		return -1;
	length = read(fd, buf, size - 1);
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
	char value[256];

	if (read_text(path, value, sizeof(value))) {
		fprintf(stderr, "FAIL identity-and-abi: cannot read %s: %s\n",
			path, strerror(errno));
		return 1;
	}
	if (strcmp(value, expected)) {
		fprintf(stderr,
			"FAIL identity-and-abi: %s is '%s', expected '%s'\n",
			path, value, expected);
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
	uint64_t value;

	if (read_u64_attr(name, &value))
		return fail_errno("identity-and-abi", name);
	if (value != expected) {
		fprintf(stderr,
			"FAIL identity-and-abi: %s=%" PRIu64
			", expected %" PRIu64 "\n",
			name, value, expected);
		return 1;
	}
	return 0;
}

static int require_backing_ancestry(void)
{
	char resolved[4096];

	if (!realpath("/sys/class/block/nvme3n1/device", resolved))
		return fail_errno("identity-and-abi", "nvme3n1 ancestry");
	if (!strstr(resolved, expected_bdf))
		return fail_check("identity-and-abi",
				  "nvme3n1 ancestry does not contain d8");
	return 0;
}

static int get_info_and_layout(struct demo_ctx *ctx)
{
	memset(&ctx->info, 0, sizeof(ctx->info));
	if (ioctl(ctx->fd, VMEM_IOC_GET_INFO, &ctx->info) < 0)
		return fail_errno("identity-and-abi", "VMEM_IOC_GET_INFO");
	memset(&ctx->info_layout, 0, sizeof(ctx->info_layout));
	if (ioctl(ctx->fd, VMEM_IOC_GET_LAYOUT, &ctx->info_layout) < 0)
		return fail_errno("identity-and-abi", "VMEM_IOC_GET_LAYOUT");

	if (ctx->info.mode != VMEM_MODE_SOFTWARE ||
	    !(ctx->info.flags & VMEM_INFO_F_SOFTWARE) ||
	    ctx->info.ssd_size != EXPECTED_SSD_SIZE)
		return fail_check("identity-and-abi",
				  "VMEM_IOC_GET_INFO mismatch");
	if (ctx->info_layout.abi_version != VMEM_LAYOUT_ABI_VERSION ||
	    ctx->info_layout.struct_size != sizeof(ctx->info_layout) ||
	    ctx->info_layout.logical_size != EXPECTED_LOGICAL_SIZE ||
	    ctx->info_layout.ssd_size != EXPECTED_SSD_SIZE ||
	    ctx->info_layout.cache_limit != EXPECTED_CACHE_LIMIT ||
	    ctx->info_layout.logical_size !=
		    ctx->info_layout.ram_size + ctx->info_layout.ssd_size)
		return fail_check("identity-and-abi",
				  "VMEM_IOC_GET_LAYOUT mismatch");
	return 0;
}

static int build_mapper(struct demo_ctx *ctx)
{
	struct vmem_sw_mapping mapping;
	struct vmem_sw_layout *layout = &ctx->layout;

	if (!ctx->info_layout.stripe_size ||
	    ctx->info_layout.ram_size % ctx->info_layout.stripe_size)
		return fail_check("identity-and-abi", "invalid stripe geometry");
	memset(layout, 0, sizeof(*layout));
	layout->ram_size = ctx->info_layout.ram_size;
	layout->ssd_size = ctx->info_layout.ssd_size;
	layout->logical_size = ctx->info_layout.logical_size;
	layout->stripe_size = ctx->info_layout.stripe_size;
	layout->ram_stripes = layout->ram_size / layout->stripe_size;
	layout->ssd_stripes = layout->ssd_size / layout->stripe_size;
	layout->full_stripes = layout->ram_stripes + layout->ssd_stripes;
	if (layout->full_stripes > UINT64_MAX / layout->stripe_size)
		return fail_check("identity-and-abi", "stripe span overflow");
	layout->full_span = layout->full_stripes * layout->stripe_size;
	layout->ssd_tail = layout->ssd_size % layout->stripe_size;
	if (layout->full_span + layout->ssd_tail != layout->logical_size)
		return fail_check("identity-and-abi", "logical span mismatch");
	if (vmem_sw_map_offset(layout, SSD_TEST_LOGICAL, &mapping) ||
	    mapping.tier != VMEM_SW_TIER_SSD ||
	    mapping.contiguous < ctx->page_size)
		return fail_check("identity-and-abi",
				  "SSD test page is not fully SSD-backed");
	ctx->ssd_test_ssd_offset = mapping.tier_offset;
	return 0;
}

static int test_hps_rejected(struct demo_ctx *ctx)
{
	struct vmem_hps_cmd command = { .opcode = HPS_NOP };

	errno = 0;
	if (!ioctl(ctx->fd, VMEM_IOC_HPS_SUBMIT, &command) ||
	    errno != EOPNOTSUPP)
		return fail_check("unsupported-hps",
				  "expected EOPNOTSUPP");
	pass("unsupported-hps");
	return 0;
}

static int save_prefetch(struct demo_ctx *ctx)
{
	if (ioctl(ctx->fd, VMEM_IOC_GET_PREFETCH,
		  &ctx->original_prefetch) < 0)
		return fail_errno("prefetch-and-ranges",
				  "VMEM_IOC_GET_PREFETCH");
	ctx->prefetch_saved = 1;
	return 0;
}

static int set_and_check_prefetch(struct demo_ctx *ctx, uint32_t policy,
				  uint32_t depth)
{
	struct vmem_prefetch_cfg actual;
	struct vmem_prefetch_cfg requested = {
		.policy = policy,
		.depth = depth,
	};

	if (ioctl(ctx->fd, VMEM_IOC_SET_PREFETCH, &requested) < 0)
		return fail_errno("prefetch-and-ranges",
				  "VMEM_IOC_SET_PREFETCH");
	if (ioctl(ctx->fd, VMEM_IOC_GET_PREFETCH, &actual) < 0)
		return fail_errno("prefetch-and-ranges",
				  "VMEM_IOC_GET_PREFETCH");
	if (actual.policy != policy || actual.depth != depth)
		return fail_check("prefetch-and-ranges",
				  "prefetch readback mismatch");
	return 0;
}

static int test_prefetch_policies(struct demo_ctx *ctx)
{
	if (save_prefetch(ctx) ||
	    set_and_check_prefetch(ctx, VMEM_PREFETCH_OFF, 0) ||
	    set_and_check_prefetch(ctx, VMEM_PREFETCH_SEQUENTIAL, 2) ||
	    set_and_check_prefetch(ctx, VMEM_PREFETCH_STRIDE, 2) ||
	    set_and_check_prefetch(ctx, VMEM_PREFETCH_ADAPTIVE, 2) ||
	    set_and_check_prefetch(ctx, VMEM_PREFETCH_OFF, 0))
		return 1;
	return 0;
}

static int expect_ioctl_einval(struct demo_ctx *ctx, unsigned long command,
			       void *argument, const char *name)
{
	errno = 0;
	if (!ioctl(ctx->fd, command, argument) || errno != EINVAL) {
		fprintf(stderr,
			"FAIL prefetch-and-ranges: %s expected EINVAL\n",
			name);
		return 1;
	}
	return 0;
}

static int test_prefetch_ranges(struct demo_ctx *ctx)
{
	struct vmem_prefetch_hint physical = {
		.ssd_offset = ctx->ssd_test_ssd_offset,
		.length = ctx->page_size,
	};
	struct vmem_logical_range logical = {
		.logical_offset = SSD_TEST_LOGICAL,
		.length = ctx->page_size,
	};
	void *address;

	if (ioctl(ctx->fd, VMEM_IOC_PREFETCH_HINT, &physical) < 0)
		return fail_errno("prefetch-and-ranges",
				  "VMEM_IOC_PREFETCH_HINT");
	if (ioctl(ctx->fd, VMEM_IOC_PREFETCH_LOGICAL, &logical) < 0)
		return fail_errno("prefetch-and-ranges",
				  "VMEM_IOC_PREFETCH_LOGICAL");

	physical.ssd_offset = ctx->layout.ssd_size;
	if (expect_ioctl_einval(ctx, VMEM_IOC_PREFETCH_HINT, &physical,
				"physical end range"))
		return 1;
	logical.logical_offset = ctx->layout.logical_size;
	if (expect_ioctl_einval(ctx, VMEM_IOC_PREFETCH_LOGICAL, &logical,
				"logical end range"))
		return 1;

	errno = 0;
	address = mmap(NULL, ctx->page_size, PROT_READ, MAP_SHARED,
		       ctx->fd, (off_t)ctx->layout.logical_size);
	if (address != MAP_FAILED) {
		munmap(address, ctx->page_size);
		return fail_check("prefetch-and-ranges",
				  "kernel accepted out-of-range mmap");
	}
	if (errno != EINVAL)
		return fail_check("prefetch-and-ranges",
				  "out-of-range mmap did not return EINVAL");
	if (ioctl(ctx->fd, VMEM_IOC_FLUSH) < 0)
		return fail_errno("prefetch-and-ranges", "VMEM_IOC_FLUSH");
	pass("prefetch-and-ranges");
	return 0;
}

static int restore_prefetch(struct demo_ctx *ctx)
{
	struct vmem_prefetch_cfg actual;

	if (!ctx->prefetch_saved)
		return 0;
	if (ioctl_retry(ctx->fd, VMEM_IOC_SET_PREFETCH,
			&ctx->original_prefetch) < 0)
		return fail_errno("prefetch-restore",
				  "VMEM_IOC_SET_PREFETCH");
	if (ioctl_retry(ctx->fd, VMEM_IOC_GET_PREFETCH, &actual) < 0)
		return fail_errno("prefetch-restore",
				  "VMEM_IOC_GET_PREFETCH");
	if (memcmp(&actual, &ctx->original_prefetch, sizeof(actual)))
		return fail_check("prefetch-restore",
				  "prefetch policy restore mismatch");
	ctx->prefetch_saved = 0;
	return 0;
}

static int map_page(struct demo_ctx *ctx, uint64_t logical, int prot,
		    void **address)
{
	struct vmem_sw_mapping mapping;

	if (logical % ctx->page_size ||
	    vmem_sw_map_offset(&ctx->layout, logical, &mapping) ||
	    mapping.contiguous < ctx->page_size) {
		errno = EINVAL;
		return -1;
	}
	*address = mmap(NULL, ctx->page_size, prot, MAP_SHARED, ctx->fd,
			(off_t)logical);
	return *address == MAP_FAILED ? -1 : 0;
}

static int find_tier_candidate(struct demo_ctx *ctx, uint32_t tier,
			       uint64_t start, uint64_t *logical_out)
{
	struct vmem_sw_mapping mapping;
	uint64_t logical;

	logical = start - start % ctx->page_size;
	for (; logical < ctx->layout.logical_size;
	     logical += ctx->page_size) {
		if (!vmem_sw_map_offset(&ctx->layout, logical, &mapping) &&
		    mapping.tier == tier &&
		    mapping.contiguous >= ctx->page_size) {
			*logical_out = logical;
			return 0;
		}
	}
	return -1;
}

static int page_is_zero(const unsigned char *address, size_t length)
{
	size_t i;

	for (i = 0; i < length; i++) {
		if (address[i])
			return 0;
	}
	return 1;
}

static int test_ram_zero_and_alias(struct demo_ctx *ctx)
{
	volatile unsigned char *first;
	volatile unsigned char *second;
	unsigned char *read_address;
	uint64_t allocated_after;
	uint64_t allocated_before;
	uint64_t candidate = 0;
	unsigned int attempt;

	for (attempt = 0; attempt < 1024; attempt++) {
		if (find_tier_candidate(ctx, VMEM_SW_TIER_RAM, candidate,
					&candidate))
			return fail_check("ram-zero-and-alias",
					  "no RAM candidate");
		if (read_u64_attr("ram_allocated", &allocated_before))
			return fail_errno("ram-zero-and-alias",
					  "ram_allocated before");
		if (map_page(ctx, candidate, PROT_READ,
			     (void **)&read_address))
			return fail_errno("ram-zero-and-alias", "mmap");
		(void)((volatile unsigned char *)read_address)[0];
		if (read_u64_attr("ram_allocated", &allocated_after)) {
			munmap(read_address, ctx->page_size);
			return fail_errno("ram-zero-and-alias",
					  "ram_allocated after");
		}
		if (allocated_after - allocated_before == ctx->page_size) {
			if (!page_is_zero(read_address, ctx->page_size)) {
				munmap(read_address, ctx->page_size);
				return fail_check("ram-zero-and-alias",
						  "fresh RAM page is not zero");
			}
			munmap(read_address, ctx->page_size);
			break;
		}
		munmap(read_address, ctx->page_size);
		candidate += ctx->page_size;
	}
	if (attempt == 1024)
		return fail_check("ram-zero-and-alias",
				  "no fresh RAM page in bounded search");

	if (map_page(ctx, candidate, PROT_READ | PROT_WRITE,
		     (void **)&first))
		return fail_errno("ram-zero-and-alias", "first alias");
	if (map_page(ctx, candidate, PROT_READ | PROT_WRITE,
		     (void **)&second)) {
		munmap((void *)first, ctx->page_size);
		return fail_errno("ram-zero-and-alias", "second alias");
	}
	first[0] = 0x5b;
	if (second[0] != 0x5b) {
		munmap((void *)second, ctx->page_size);
		munmap((void *)first, ctx->page_size);
		return fail_check("alias-coherence", "RAM aliases differ");
	}
	memset((void *)first, 0x5b, ctx->page_size);
	munmap((void *)second, ctx->page_size);
	munmap((void *)first, ctx->page_size);
	ctx->ram_test_logical = candidate;
	pass("ram-zero-and-alias");
	pass("alias-coherence");
	return 0;
}

struct fault_thread {
	atomic_int *start;
	volatile unsigned char *address;
	unsigned char observed;
};

struct fault_run {
	atomic_int start;
	struct fault_thread workers[2];
};

static void *fault_worker(void *opaque)
{
	struct fault_thread *thread = opaque;

	while (!atomic_load_explicit(thread->start, memory_order_acquire))
		sched_yield();
	thread->observed = thread->address[0];
	return NULL;
}

static int concurrent_read_once(struct demo_ctx *ctx, uint64_t logical,
				unsigned char *observed_out)
{
	struct fault_run *run;
	volatile unsigned char *addresses[2] = { NULL, NULL };
	pthread_t threads[2];
	unsigned int created = 0;
	unsigned int i;
	int joined[2] = { 0, 0 };
	int join_error = 0;
	int pthread_error = 0;
	int reads_ready = 0;
	int ret = -1;

	run = calloc(1, sizeof(*run));
	if (!run)
		return -1;
	atomic_init(&run->start, 0);
	for (i = 0; i < 2; i++) {
		if (map_page(ctx, logical, PROT_READ,
			     (void **)&addresses[i]))
			goto out;
		run->workers[i].start = &run->start;
		run->workers[i].address = addresses[i];
		pthread_error = pthread_create(&threads[i], NULL,
					       fault_worker,
					       &run->workers[i]);
		if (pthread_error) {
			errno = pthread_error;
			goto out;
		}
		created++;
	}
	atomic_store_explicit(&run->start, 1, memory_order_release);
	reads_ready = 1;
out:
	atomic_store_explicit(&run->start, 1, memory_order_release);
	for (i = 0; i < created; i++) {
		int error = pthread_join(threads[i], NULL);

		if (error) {
			if (!join_error)
				join_error = error;
		} else {
			joined[i] = 1;
		}
	}
	if (join_error) {
		errno = join_error;
	} else if (reads_ready) {
		if (run->workers[0].observed != run->workers[1].observed) {
			errno = EUCLEAN;
		} else {
			*observed_out = run->workers[0].observed;
			ret = 0;
		}
	}
	for (i = 0; i < 2; i++) {
		if (addresses[i] && (i >= created || joined[i]))
			munmap((void *)addresses[i], ctx->page_size);
	}
	if (!join_error)
		free(run);
	return ret;
}

static int test_concurrent_ram_fault(struct demo_ctx *ctx)
{
	unsigned char observed;
	uint64_t after;
	uint64_t before;
	uint64_t candidate = ctx->ram_test_logical + ctx->page_size;
	unsigned int attempt;

	for (attempt = 0; attempt < 1024; attempt++) {
		if (find_tier_candidate(ctx, VMEM_SW_TIER_RAM, candidate,
					&candidate))
			break;
		if (read_u64_attr("ram_allocated", &before) ||
		    concurrent_read_once(ctx, candidate, &observed) ||
		    read_u64_attr("ram_allocated", &after))
			return fail_errno("concurrent-ram-fault", "fault");
		if (after - before == ctx->page_size) {
			ctx->race_ram_logical = candidate;
			pass("concurrent-ram-fault");
			return 0;
		}
		candidate += ctx->page_size;
	}
	return fail_check("concurrent-ram-fault",
			  "no fresh RAM page in bounded search");
}

static int test_concurrent_ssd_fault(struct demo_ctx *ctx)
{
	unsigned char observed;
	uint64_t after;
	uint64_t before;
	uint64_t candidate;
	uint64_t seed_pages;
	unsigned int attempt;

	seed_pages = 4096 + ((uint64_t)getpid() % 65536);
	candidate = seed_pages * ctx->page_size;
	for (attempt = 0; attempt < 64; attempt++) {
		if (find_tier_candidate(ctx, VMEM_SW_TIER_SSD, candidate,
					&candidate))
			break;
		if (candidate == SSD_TEST_LOGICAL) {
			candidate += ctx->page_size;
			continue;
		}
		if (read_u64_attr("read_ios", &before) ||
		    concurrent_read_once(ctx, candidate, &observed) ||
		    read_u64_attr("read_ios", &after))
			return fail_errno("concurrent-ssd-fault", "fault");
		if (after - before == 1) {
			ctx->race_ssd_logical = candidate;
			pass("concurrent-ssd-fault");
			pass("mmap-and-concurrency");
			return 0;
		}
		candidate += ctx->page_size;
	}
	return fail_check("concurrent-ssd-fault",
			  "no fresh SSD page in bounded search");
}

static int verify_page(struct demo_ctx *ctx, uint64_t logical,
		       const unsigned char *expected)
{
	unsigned char *address;
	int ret = 0;

	if (map_page(ctx, logical, PROT_READ, (void **)&address))
		return fail_errno("dirty-writeback-and-restore",
				  "verify mmap");
	if (memcmp(address, expected, ctx->page_size))
		ret = fail_check("dirty-writeback-and-restore",
				 "page content mismatch");
	munmap(address, ctx->page_size);
	return ret;
}

static int verify_pattern(struct demo_ctx *ctx, uint64_t logical,
			  unsigned char expected)
{
	unsigned char *address;
	size_t i;
	int ret = 0;

	if (map_page(ctx, logical, PROT_READ, (void **)&address))
		return fail_errno("dirty-writeback-and-restore",
				  "pattern verify mmap");
	for (i = 0; i < ctx->page_size; i++) {
		if (address[i] != expected) {
			ret = fail_check("dirty-writeback-and-restore",
					 "pattern mismatch");
			break;
		}
	}
	munmap(address, ctx->page_size);
	return ret;
}

static int backup_ssd_page(struct demo_ctx *ctx)
{
	unsigned char *address;

	ctx->ssd_backup = malloc(ctx->page_size);
	if (!ctx->ssd_backup)
		return fail_errno("ssd-backup-and-alias", "malloc");
	if (map_page(ctx, SSD_TEST_LOGICAL, PROT_READ,
		     (void **)&address))
		return fail_errno("ssd-backup-and-alias", "backup mmap");
	memcpy(ctx->ssd_backup, address, ctx->page_size);
	munmap(address, ctx->page_size);
	ctx->backup_valid = 1;
	return 0;
}

static int restore_ssd_page(struct demo_ctx *ctx)
{
	unsigned char *address;

	if (!ctx->backup_valid || ctx->restored)
		return 0;
	if (map_page(ctx, SSD_TEST_LOGICAL, PROT_READ | PROT_WRITE,
		     (void **)&address))
		return fail_errno("dirty-writeback-and-restore",
				  "restore mmap");
	memcpy(address, ctx->ssd_backup, ctx->page_size);
	if (fsync_retry(ctx->fd)) {
		munmap(address, ctx->page_size);
		return fail_errno("dirty-writeback-and-restore",
				  "restore fsync");
	}
	munmap(address, ctx->page_size);
	if (verify_page(ctx, SSD_TEST_LOGICAL, ctx->ssd_backup))
		return 1;
	ctx->restored = 1;
	return 0;
}

static int test_ssd_alias(struct demo_ctx *ctx)
{
	volatile unsigned char *first;
	volatile unsigned char *second;
	unsigned char changed;
	unsigned char original;
	int coherent;

	if (backup_ssd_page(ctx))
		return 1;
	if (map_page(ctx, SSD_TEST_LOGICAL, PROT_READ | PROT_WRITE,
		     (void **)&first))
		return fail_errno("ssd-backup-and-alias", "first alias");
	if (map_page(ctx, SSD_TEST_LOGICAL, PROT_READ | PROT_WRITE,
		     (void **)&second)) {
		munmap((void *)first, ctx->page_size);
		return fail_errno("ssd-backup-and-alias", "second alias");
	}
	original = first[0];
	changed = original ^ 0xff;
	first[0] = changed;
	coherent = second[0] == changed;
	first[0] = original;
	munmap((void *)second, ctx->page_size);
	munmap((void *)first, ctx->page_size);
	if (ioctl(ctx->fd, VMEM_IOC_FLUSH) < 0)
		return fail_errno("ssd-backup-and-alias", "flush");
	if (!coherent)
		return fail_check("ssd-backup-and-alias",
				  "SSD aliases differ");
	pass("ssd-backup-and-alias");
	return 0;
}

static int test_mprotect_and_fsync(struct demo_ctx *ctx)
{
	volatile unsigned char *address;
	unsigned char observed;
	uint64_t dirty;

	if (ioctl(ctx->fd, VMEM_IOC_FLUSH) < 0)
		return fail_errno("mprotect-and-fsync", "initial flush");
	if (read_u64_attr("dirty_bytes", &dirty))
		return fail_errno("mprotect-and-fsync", "dirty_bytes");
	if (dirty)
		return fail_check("mprotect-and-fsync",
				  "cache entry was not clean");

	if (map_page(ctx, SSD_TEST_LOGICAL, PROT_READ | PROT_WRITE,
		     (void **)&address))
		return fail_errno("mprotect-and-fsync", "mmap");
	if (mprotect((void *)address, ctx->page_size, PROT_READ)) {
		munmap((void *)address, ctx->page_size);
		return fail_errno("mprotect-and-fsync", "PROT_READ");
	}
	observed = address[0];
	(void)observed;
	if (mprotect((void *)address, ctx->page_size,
		     PROT_READ | PROT_WRITE)) {
		munmap((void *)address, ctx->page_size);
		return fail_errno("mprotect-and-fsync", "PROT_WRITE");
	}
	memset((void *)address, 0x7c, ctx->page_size);
	munmap((void *)address, ctx->page_size);
	if (read_u64_attr("dirty_bytes", &dirty))
		return fail_errno("mprotect-and-fsync", "dirty_bytes");
	if (dirty < ctx->page_size)
		return fail_check("mprotect-and-fsync",
				  "SSD page was not marked dirty");
	if (fsync(ctx->fd))
		return fail_errno("mprotect-and-fsync", "fsync");
	if (read_u64_attr("dirty_bytes", &dirty))
		return fail_errno("mprotect-and-fsync", "dirty_bytes");
	if (dirty)
		return fail_check("mprotect-and-fsync",
				  "dirty bytes remain after fsync");
	if (verify_pattern(ctx, SSD_TEST_LOGICAL, 0x7c))
		return 1;
	pass("mprotect-and-fsync");
	return 0;
}

static int test_explicit_flush(struct demo_ctx *ctx)
{
	unsigned char *address;
	uint64_t dirty;

	if (map_page(ctx, SSD_TEST_LOGICAL, PROT_READ | PROT_WRITE,
		     (void **)&address))
		return fail_errno("explicit-flush", "mmap");
	memset(address, 0xc7, ctx->page_size);
	munmap(address, ctx->page_size);
	if (ioctl(ctx->fd, VMEM_IOC_FLUSH) < 0)
		return fail_errno("explicit-flush", "VMEM_IOC_FLUSH");
	if (read_u64_attr("dirty_bytes", &dirty))
		return fail_errno("explicit-flush", "dirty_bytes");
	if (dirty)
		return fail_check("explicit-flush",
				  "dirty bytes remain after ioctl flush");
	if (verify_pattern(ctx, SSD_TEST_LOGICAL, 0xc7))
		return 1;
	pass("explicit-flush");
	return 0;
}

static int cleanup_demo(struct demo_ctx *ctx)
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
			ret = fail_errno("dirty-writeback-and-restore",
					 "dirty_bytes");
		else if (dirty)
			ret = fail_check("dirty-writeback-and-restore",
					 "dirty bytes remain after cleanup");
		if (read_u64_attr("io_errors", &io_errors))
			ret = fail_errno("dirty-writeback-and-restore",
					 "io_errors");
		else if (io_errors != ctx->io_errors_before)
			ret = fail_check("dirty-writeback-and-restore",
					 "io_errors increased");
	}
	return ret;
}

static int validate_device_path(const char *device)
{
	char resolved[4096];
	struct stat st;

	if (!realpath(device, resolved))
		return fail_errno("identity-and-abi", "device realpath");
	if (strcmp(resolved, "/dev/vmem0"))
		return fail_check("identity-and-abi",
				  "device must resolve to /dev/vmem0");
	if (lstat(resolved, &st) || !S_ISCHR(st.st_mode))
		return fail_errno("identity-and-abi", "/dev/vmem0");
	return 0;
}

static int validate_pinned_identity(struct demo_ctx *ctx)
{
	struct stat fd_stat;
	struct stat path_stat;

	if (fstat(ctx->fd, &fd_stat))
		return fail_errno("identity-and-abi", "fstat vmem fd");
	if (stat("/dev/vmem0", &path_stat))
		return fail_errno("identity-and-abi", "stat /dev/vmem0");
	if (!S_ISCHR(fd_stat.st_mode) || fd_stat.st_rdev != path_stat.st_rdev)
		return fail_check("identity-and-abi",
				  "open fd is not the current /dev/vmem0");
	if (require_text("/sys/class/vmem/vmem0/target_bdf",
			 expected_bdf) ||
	    require_text("/sys/class/vmem/vmem0/nvme_dev",
			 expected_namespace) ||
	    require_text("/sys/class/nvme/nvme3/serial",
			 expected_serial) ||
	    require_u64_attr("ssd_size", EXPECTED_SSD_SIZE) ||
	    require_u64_attr("size", EXPECTED_LOGICAL_SIZE) ||
	    require_u64_attr("cache_limit", EXPECTED_CACHE_LIMIT) ||
	    require_backing_ancestry())
		return 1;
	return 0;
}

int main(int argc, char **argv)
{
	struct demo_ctx ctx = { .fd = -1 };
	struct sigaction action = { .sa_handler = request_stop };
	uint64_t counter;
	long page_size;
	int cleanup_status;
	int status = 1;

	if (argc != 3) {
		usage(argv[0]);
		return 2;
	}
	if (strcmp(argv[2], "--run-all")) {
		fprintf(stderr,
			"explicit --run-all approval is required\n");
		usage(argv[0]);
		return 2;
	}
	if (validate_device_path(argv[1]))
		return 2;
	sigemptyset(&action.sa_mask);
	if (sigaction(SIGINT, &action, NULL) ||
	    sigaction(SIGTERM, &action, NULL))
		return fail_errno("identity-and-abi", "sigaction");

	page_size = sysconf(_SC_PAGESIZE);
	if (page_size <= 0)
		return fail_check("identity-and-abi",
				  "cannot determine page size");
	ctx.page_size = (size_t)page_size;
	ctx.fd = open(argv[1], O_RDWR | O_CLOEXEC);
	if (ctx.fd < 0)
		return fail_errno("identity-and-abi", "open");
	if (validate_pinned_identity(&ctx) ||
	    get_info_and_layout(&ctx) || build_mapper(&ctx)) {
		status = 2;
		goto out;
	}
	if (read_u64_attr("io_errors", &ctx.io_errors_before) ||
	    read_u64_attr("ram_allocated", &counter) ||
	    read_u64_attr("read_ios", &counter) ||
	    read_u64_attr("dirty_bytes", &counter))
		goto out;
	ctx.counters_saved = 1;
	pass("identity-and-abi");
	if (test_hps_rejected(&ctx) ||
	    test_prefetch_policies(&ctx) ||
	    test_prefetch_ranges(&ctx) ||
	    test_ram_zero_and_alias(&ctx) ||
	    test_concurrent_ram_fault(&ctx) ||
	    test_concurrent_ssd_fault(&ctx) ||
	    stop_requested ||
	    test_ssd_alias(&ctx) ||
	    stop_requested ||
	    test_mprotect_and_fsync(&ctx) ||
	    stop_requested ||
	    test_explicit_flush(&ctx))
		goto out;
	status = 0;
out:
	if (block_cleanup_signals()) {
		fail_errno("dirty-writeback-and-restore",
			   "block cleanup signals");
		status = 1;
	}
	cleanup_status = cleanup_demo(&ctx);
	if (cleanup_status)
		status = 1;
	if (ctx.backup_valid && !ctx.restored)
		fprintf(stderr,
			"RESTORE FAILED: SSD logical offset %" PRIu64
			" may still contain test data\n",
			(uint64_t)SSD_TEST_LOGICAL);
	if (!status) {
		pass("dirty-writeback-and-restore");
		printf("ssd_test_logical=%" PRIu64
		       " ssd_test_offset=%" PRIu64 "\n",
		       (uint64_t)SSD_TEST_LOGICAL,
		       ctx.ssd_test_ssd_offset);
		printf("ram_test_logical=%" PRIu64
		       " race_ram_logical=%" PRIu64
		       " race_ssd_logical=%" PRIu64 "\n",
		       ctx.ram_test_logical, ctx.race_ram_logical,
		       ctx.race_ssd_logical);
		printf("SUMMARY PASS\n");
	}
	free(ctx.ssd_backup);
	close(ctx.fd);
	return status;
}
