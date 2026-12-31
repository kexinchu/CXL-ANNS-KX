#define _FILE_OFFSET_BITS 64

#include <mpi.h>

#include <atomic>
#include <cerrno>
#include <cinttypes>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <new>
#include <sched.h>
#include <signal.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "litmus_framework.h"
#include "shell.h"
#include "vmem_sw_layout.h"

namespace {

constexpr uint64_t EXPECTED_SSD_SIZE = 1920383410176ULL;
constexpr uint64_t EXPECTED_LOGICAL_SIZE = 1954743148544ULL;
constexpr uint64_t EXPECTED_STRIPE_SIZE = 2097152ULL;
constexpr uint64_t EXPECTED_CACHE_LIMIT = 4294967296ULL;
constexpr uint64_t SSD_TEST_LOGICAL = 1048576ULL;
constexpr size_t TEST_PAGE_SIZE = 4096;
constexpr uint64_t RW_WRITER = 1ULL << 63;
constexpr uint64_t RW_READERS_MASK = RW_WRITER - 1;
constexpr const char *EXPECTED_BDF = "0000:d8:00.0";
constexpr const char *EXPECTED_NAMESPACE = "/dev/nvme3n1";
constexpr const char *EXPECTED_SERIAL = "7EU0A01P0XK1";
// CSV: tier,algorithm,profile,processes,trial,readers,writers,iterations_per_rank,duration_s,read_ops,write_ops,reader_retries,violations,read_mops,write_mops,total_mops
constexpr const char *CSV_HEADER =
	"tier,algorithm,profile,processes,trial,readers,writers,"
	"iterations_per_rank,duration_s,read_ops,write_ops,reader_retries,"
	"violations,read_mops,write_mops,total_mops";

struct alignas(CACHE_LINE_SIZE) PayloadSlot {
	std::atomic<uint64_t> epoch;
	std::atomic<uint64_t> owner;
	std::atomic<uint64_t> words[4];
	std::atomic<uint64_t> checksum;
};

struct alignas(CACHE_LINE_SIZE) SharedRecord {
	alignas(CACHE_LINE_SIZE) std::atomic<uint64_t> writer_lock;
	alignas(CACHE_LINE_SIZE) std::atomic<uint64_t> writer_waiters;
	alignas(CACHE_LINE_SIZE) std::atomic<uint64_t> rw_state;
	alignas(CACHE_LINE_SIZE) std::atomic<uint64_t> sequence;
	alignas(CACHE_LINE_SIZE) std::atomic<uint64_t> active_slot;
	alignas(CACHE_LINE_SIZE) std::atomic<uint64_t> global_epoch;
	alignas(CACHE_LINE_SIZE) std::atomic<uint64_t> slot_generation[2];
	alignas(CACHE_LINE_SIZE) PayloadSlot slots[2];
};

static_assert(sizeof(SharedRecord) <= TEST_PAGE_SIZE,
	      "shared litmus record must fit in one page");

struct Snapshot {
	uint64_t epoch;
	uint64_t owner;
	uint64_t words[4];
	uint64_t checksum;
};

struct Options {
	std::string device;
	std::string tier;
	std::string algorithm;
	std::string profile = "custom";
	std::string backup_file;
	uint64_t iterations = 0;
	unsigned int trials = 0;
	int writers = -1;
	bool no_header = false;
	bool run = false;
};

struct DeviceContext {
	int fd = -1;
	size_t page_size = 0;
	uint64_t logical = 0;
	void *mapping = MAP_FAILED;
	struct vmem_layout_info info {};
	struct vmem_sw_layout layout {};
};

volatile sig_atomic_t stop_requested;

void usage(const char *program)
{
	std::fprintf(stderr,
		"Usage: %s DEVICE --tier ram|ssd "
		"--algorithm seqlock|rwlock|rcu [--profile NAME] "
		"--writers N --iterations N --trials N "
		"[--backup-file PATH] [--no-header] --run\n"
		"       %s DEVICE --recover BACKUP\n",
		program, program);
}

int fail_errno(const char *stage, const char *operation)
{
	std::fprintf(stderr, "FAIL %s: %s: %s\n", stage, operation,
		     std::strerror(errno));
	return 1;
}

int fail_check(const char *stage, const char *detail)
{
	std::fprintf(stderr, "FAIL %s: %s\n", stage, detail);
	return 1;
}

void request_stop(int)
{
	stop_requested = 1;
}

bool parse_u64(const char *text, uint64_t *value)
{
	char *end = nullptr;
	unsigned long long parsed;

	if (!text || !text[0] || text[0] == '-')
		return false;
	errno = 0;
	parsed = std::strtoull(text, &end, 10);
	if (errno || !end || *end)
		return false;
	*value = parsed;
	return true;
}

bool has_run_gate(int argc, char **argv)
{
	for (int i = 1; i < argc; ++i)
		if (!std::strcmp(argv[i], "--run"))
			return true;
	return false;
}

int parse_options(int argc, char **argv, Options *options)
{
	if (argc < 2) {
		usage(argv[0]);
		return 2;
	}
	if (!has_run_gate(argc, argv)) {
		std::fprintf(stderr, "FAIL CLI: explicit --run approval is required\n");
		usage(argv[0]);
		return 2;
	}

	options->device = argv[1];
	for (int i = 2; i < argc; ++i) {
		const char *arg = argv[i];
		if (!std::strcmp(arg, "--run")) {
			options->run = true;
		} else if (!std::strcmp(arg, "--no-header")) {
			options->no_header = true;
		} else if (!std::strcmp(arg, "--tier") && i + 1 < argc) {
			options->tier = argv[++i];
		} else if (!std::strcmp(arg, "--algorithm") && i + 1 < argc) {
			options->algorithm = argv[++i];
		} else if (!std::strcmp(arg, "--profile") && i + 1 < argc) {
			options->profile = argv[++i];
		} else if (!std::strcmp(arg, "--backup-file") && i + 1 < argc) {
			options->backup_file = argv[++i];
		} else if (!std::strcmp(arg, "--writers") && i + 1 < argc) {
			uint64_t value;
			if (!parse_u64(argv[++i], &value) || value > INT_MAX)
				goto invalid;
			options->writers = static_cast<int>(value);
		} else if (!std::strcmp(arg, "--iterations") && i + 1 < argc) {
			if (!parse_u64(argv[++i], &options->iterations))
				goto invalid;
		} else if (!std::strcmp(arg, "--trials") && i + 1 < argc) {
			uint64_t value;
			if (!parse_u64(argv[++i], &value) || value > UINT_MAX)
				goto invalid;
			options->trials = static_cast<unsigned int>(value);
		} else {
			goto invalid;
		}
	}
	if (!options->run ||
	    (options->tier != "ram" && options->tier != "ssd") ||
	    (options->algorithm != "seqlock" &&
	     options->algorithm != "rwlock" &&
	     options->algorithm != "rcu") ||
	    options->writers < 1 || !options->iterations || !options->trials ||
	    (options->tier == "ssd" && options->backup_file.empty()) ||
	    (options->tier == "ram" && !options->backup_file.empty()))
		goto invalid;
	return 0;

invalid:
	std::fprintf(stderr, "FAIL CLI: invalid or incomplete arguments\n");
	usage(argv[0]);
	return 2;
}

int read_full(int fd, void *buffer, size_t size)
{
	auto *bytes = static_cast<unsigned char *>(buffer);
	size_t done = 0;

	while (done < size) {
		ssize_t ret = read(fd, bytes + done, size - done);
		if (ret < 0 && errno == EINTR)
			continue;
		if (ret <= 0) {
			if (!ret)
				errno = EIO;
			return -1;
		}
		done += static_cast<size_t>(ret);
	}
	return 0;
}

int write_full(int fd, const void *buffer, size_t size)
{
	const auto *bytes = static_cast<const unsigned char *>(buffer);
	size_t done = 0;

	while (done < size) {
		ssize_t ret = write(fd, bytes + done, size - done);
		if (ret < 0 && errno == EINTR)
			continue;
		if (ret <= 0)
			return -1;
		done += static_cast<size_t>(ret);
	}
	return 0;
}

int fsync_retry(int fd)
{
	int ret;
	do {
		ret = fsync(fd);
	} while (ret < 0 && errno == EINTR);
	return ret;
}

int read_text(const char *path, char *buffer, size_t size)
{
	int fd;
	ssize_t length;

	if (!size) {
		errno = EINVAL;
		return -1;
	}
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -1;
	do {
		length = read(fd, buffer, size - 1);
	} while (length < 0 && errno == EINTR);
	int saved_errno = errno;
	close(fd);
	errno = saved_errno;
	if (length < 0)
		return -1;
	buffer[length] = '\0';
	while (length > 0 &&
	       (buffer[length - 1] == '\n' || buffer[length - 1] == '\r' ||
		buffer[length - 1] == ' ' || buffer[length - 1] == '\t'))
		buffer[--length] = '\0';
	return 0;
}

int require_text(const char *path, const char *expected)
{
	char actual[256];

	if (read_text(path, actual, sizeof(actual)))
		return fail_errno("identity", path);
	if (std::strcmp(actual, expected)) {
		std::fprintf(stderr,
			"FAIL identity: %s is '%s', expected '%s'\n",
			path, actual, expected);
		return 1;
	}
	return 0;
}

int read_u64_attr(const char *name, uint64_t *value)
{
	char path[256];
	char text[64];
	char *end = nullptr;
	unsigned long long parsed;

	if (std::snprintf(path, sizeof(path), "/sys/class/vmem/vmem0/%s",
			  name) >= static_cast<int>(sizeof(path))) {
		errno = ENAMETOOLONG;
		return -1;
	}
	if (read_text(path, text, sizeof(text)))
		return -1;
	errno = 0;
	parsed = std::strtoull(text, &end, 0);
	if (errno || !text[0] || !end || *end) {
		errno = EINVAL;
		return -1;
	}
	*value = parsed;
	return 0;
}

int require_u64_attr(const char *name, uint64_t expected)
{
	uint64_t actual;
	if (read_u64_attr(name, &actual))
		return fail_errno("identity", name);
	if (actual != expected) {
		std::fprintf(stderr,
			"FAIL identity: %s=%" PRIu64 ", expected %" PRIu64 "\n",
			name, actual, expected);
		return 1;
	}
	return 0;
}

int validate_isolated_footprint(const char *stage)
{
	uint64_t cache_used;
	uint64_t ram_allocated;
	uint64_t dirty_bytes;

	if (read_u64_attr("cache_used", &cache_used) ||
	    read_u64_attr("ram_allocated", &ram_allocated) ||
	    read_u64_attr("dirty_bytes", &dirty_bytes))
		return fail_errno(stage, "read isolation counters");
	if (cache_used > TEST_PAGE_SIZE ||
	    ram_allocated > TEST_PAGE_SIZE || dirty_bytes) {
		std::fprintf(stderr,
			"FAIL %s: non-isolated footprint "
			"cache_used=%" PRIu64 " ram_allocated=%" PRIu64
			" dirty_bytes=%" PRIu64 "\n",
			stage, cache_used, ram_allocated, dirty_bytes);
		return 1;
	}
	return 0;
}

int validate_device_path(const char *device)
{
	char resolved[PATH_MAX];
	struct stat st {};

	if (!realpath(device, resolved))
		return fail_errno("identity", "device realpath");
	if (std::strcmp(resolved, "/dev/vmem0"))
		return fail_check("identity", "device must resolve to /dev/vmem0");
	if (lstat(resolved, &st) || !S_ISCHR(st.st_mode))
		return fail_errno("identity", "/dev/vmem0");
	return 0;
}

int validate_pinned_identity(DeviceContext *context)
{
	struct stat fd_stat {};
	struct stat path_stat {};
	char ancestry[PATH_MAX];

	if (fstat(context->fd, &fd_stat))
		return fail_errno("identity", "fstat vmem fd");
	if (stat("/dev/vmem0", &path_stat))
		return fail_errno("identity", "stat /dev/vmem0");
	if (!S_ISCHR(fd_stat.st_mode) || fd_stat.st_rdev != path_stat.st_rdev)
		return fail_check("identity",
				  "open fd is not the current /dev/vmem0");
	if (require_text("/sys/class/vmem/vmem0/target_bdf", EXPECTED_BDF) ||
	    require_text("/sys/class/vmem/vmem0/nvme_dev",
			 EXPECTED_NAMESPACE) ||
	    require_text("/sys/class/nvme/nvme3/serial", EXPECTED_SERIAL) ||
	    require_u64_attr("ssd_size", EXPECTED_SSD_SIZE) ||
	    require_u64_attr("size", EXPECTED_LOGICAL_SIZE) ||
	    require_u64_attr("stripe_size", EXPECTED_STRIPE_SIZE) ||
	    require_u64_attr("cache_limit", EXPECTED_CACHE_LIMIT))
		return 1;
	if (!realpath("/sys/class/block/nvme3n1/device", ancestry))
		return fail_errno("identity", "nvme3n1 ancestry");
	if (!std::strstr(ancestry, EXPECTED_BDF))
		return fail_check("identity",
				  "nvme3n1 ancestry does not contain d8");
	return 0;
}

int get_layout(DeviceContext *context)
{
	auto *layout = &context->layout;

	if (ioctl(context->fd, VMEM_IOC_GET_LAYOUT, &context->info) < 0)
		return fail_errno("identity", "VMEM_IOC_GET_LAYOUT");
	if (context->info.abi_version != VMEM_LAYOUT_ABI_VERSION ||
	    context->info.struct_size != sizeof(context->info) ||
	    context->info.logical_size != EXPECTED_LOGICAL_SIZE ||
	    context->info.ssd_size != EXPECTED_SSD_SIZE ||
	    context->info.stripe_size != EXPECTED_STRIPE_SIZE ||
	    context->info.cache_limit != EXPECTED_CACHE_LIMIT ||
	    context->info.logical_size !=
		    context->info.ram_size + context->info.ssd_size ||
	    context->info.ram_size % context->info.stripe_size)
		return fail_check("identity", "layout ABI or geometry mismatch");

	layout->ram_size = context->info.ram_size;
	layout->ssd_size = context->info.ssd_size;
	layout->logical_size = context->info.logical_size;
	layout->stripe_size = context->info.stripe_size;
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

int select_logical(DeviceContext *context, const std::string &tier)
{
	struct vmem_sw_mapping mapping {};

	if (tier == "ssd") {
		context->logical = SSD_TEST_LOGICAL;
		if (vmem_sw_map_offset(&context->layout, context->logical,
				       &mapping) ||
		    mapping.tier != VMEM_SW_TIER_SSD ||
		    mapping.contiguous < TEST_PAGE_SIZE)
			return fail_check("mapping",
					  "bounded SSD page is not tier-pure");
		return 0;
	}

	for (uint64_t logical = 0; logical < context->layout.full_span;
	     logical += context->layout.stripe_size) {
		if (!vmem_sw_map_offset(&context->layout, logical, &mapping) &&
		    mapping.tier == VMEM_SW_TIER_RAM &&
		    mapping.contiguous >= TEST_PAGE_SIZE) {
			context->logical = logical;
			return 0;
		}
	}
	return fail_check("mapping", "no complete RAM stripe found");
}

int open_and_map(const Options &options, DeviceContext *context)
{
	if (validate_device_path(options.device.c_str()))
		return 1;
	context->page_size = static_cast<size_t>(sysconf(_SC_PAGESIZE));
	if (context->page_size != TEST_PAGE_SIZE)
		return fail_check("mapping", "system page size is not 4096");
	context->fd = open(options.device.c_str(), O_RDWR | O_CLOEXEC);
	if (context->fd < 0)
		return fail_errno("identity", "open device");
	if (validate_pinned_identity(context) || get_layout(context) ||
	    select_logical(context, options.tier))
		return 1;
	context->mapping = mmap(nullptr, TEST_PAGE_SIZE, PROT_READ | PROT_WRITE,
				MAP_SHARED, context->fd,
				static_cast<off_t>(context->logical));
	if (context->mapping == MAP_FAILED)
		return fail_errno("mapping", "mmap shared page");
	return 0;
}

void close_context(DeviceContext *context)
{
	if (context->mapping != MAP_FAILED) {
		munmap(context->mapping, TEST_PAGE_SIZE);
		context->mapping = MAP_FAILED;
	}
	if (context->fd >= 0) {
		close(context->fd);
		context->fd = -1;
	}
}

uint64_t mix64(uint64_t value)
{
	value ^= value >> 30;
	value *= 0xbf58476d1ce4e5b9ULL;
	value ^= value >> 27;
	value *= 0x94d049bb133111ebULL;
	return value ^ (value >> 31);
}

uint64_t payload_word(uint64_t epoch, uint64_t owner, unsigned int index)
{
	return mix64(epoch ^ (owner << 32) ^
		     (0x9e3779b97f4a7c15ULL * (index + 1)));
}

uint64_t payload_checksum(uint64_t epoch, uint64_t owner,
			  const uint64_t words[4])
{
	uint64_t checksum = mix64(epoch) ^ mix64(owner);
	for (unsigned int i = 0; i < 4; ++i)
		checksum ^= mix64(words[i] + i);
	return checksum;
}

void fill_slot(PayloadSlot *slot, uint64_t epoch, uint64_t owner)
{
	uint64_t words[4];

	for (unsigned int i = 0; i < 4; ++i)
		words[i] = payload_word(epoch, owner, i);
	atomic_store_ipc(&slot->epoch, epoch);
	atomic_store_ipc(&slot->owner, owner);
	for (unsigned int i = 0; i < 4; ++i)
		atomic_store_ipc(&slot->words[i], words[i]);
	atomic_store_ipc(&slot->checksum,
			 payload_checksum(epoch, owner, words));
}

Snapshot read_slot(PayloadSlot *slot)
{
	Snapshot snapshot {};
	snapshot.epoch = atomic_load_ipc(&slot->epoch);
	snapshot.owner = atomic_load_ipc(&slot->owner);
	for (unsigned int i = 0; i < 4; ++i)
		snapshot.words[i] = atomic_load_ipc(&slot->words[i]);
	snapshot.checksum = atomic_load_ipc(&slot->checksum);
	return snapshot;
}

bool valid_snapshot(const Snapshot &snapshot)
{
	for (unsigned int i = 0; i < 4; ++i)
		if (snapshot.words[i] !=
		    payload_word(snapshot.epoch, snapshot.owner, i))
			return false;
	return snapshot.checksum ==
	       payload_checksum(snapshot.epoch, snapshot.owner, snapshot.words);
}

void reset_record(void *mapping)
{
	auto *record = new (mapping) SharedRecord;

	atomic_store_ipc(&record->writer_lock, 0);
	atomic_store_ipc(&record->writer_waiters, 0);
	atomic_store_ipc(&record->rw_state, 0);
	atomic_store_ipc(&record->sequence, 0);
	atomic_store_ipc(&record->active_slot, 0);
	atomic_store_ipc(&record->global_epoch, 0);
	atomic_store_ipc(&record->slot_generation[0], 0);
	atomic_store_ipc(&record->slot_generation[1], 0);
	fill_slot(&record->slots[0], 0, 0);
	fill_slot(&record->slots[1], 0, 0);
	memory_fence_seq_cst();
}

void spin_pause(uint64_t spins)
{
#if defined(__x86_64__) || defined(__i386__)
	asm volatile("pause" ::: "memory");
#else
	std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
	if ((spins & 4095U) == 4095U)
		sched_yield();
}

void acquire_writer(std::atomic<uint64_t> *lock)
{
	uint64_t spins = 0;
	for (;;) {
		uint64_t expected = 0;
		if (atomic_cas_ipc(lock, &expected, 1))
			return;
		spin_pause(spins++);
	}
}

void release_writer(std::atomic<uint64_t> *lock)
{
	atomic_store_ipc(lock, 0);
}

void run_seqlock_writer(SharedRecord *record, uint64_t owner)
{
	acquire_writer(&record->writer_lock);
	uint64_t epoch =
		atomic_fetch_add_ipc(&record->global_epoch, 1) + 1;
	uint64_t sequence = atomic_load_ipc(&record->sequence);
	atomic_store_ipc(&record->sequence, sequence + 1);
	fill_slot(&record->slots[0], epoch, owner);
	memory_fence_release();
	atomic_store_ipc(&record->sequence, sequence + 2);
	release_writer(&record->writer_lock);
}

uint64_t run_seqlock_reader(SharedRecord *record)
{
	uint64_t retries = 0;
	for (;;) {
		uint64_t before = atomic_load_ipc(&record->sequence);
		if (before & 1U) {
			++retries;
			spin_pause(retries);
			continue;
		}
		Snapshot snapshot = read_slot(&record->slots[0]);
		uint64_t after = atomic_load_ipc(&record->sequence);
		if (before != after || (after & 1U)) {
			++retries;
			spin_pause(retries);
			continue;
		}
		return (retries << 1) | (valid_snapshot(snapshot) ? 0U : 1U);
	}
}

void run_rwlock_writer(SharedRecord *record, uint64_t owner)
{
	atomic_fetch_add_ipc(&record->writer_waiters, 1);
	uint64_t spins = 0;
	for (;;) {
		uint64_t expected = 0;
		if (atomic_cas_ipc(&record->rw_state, &expected, RW_WRITER))
			break;
		spin_pause(spins++);
	}
	atomic_fetch_add_ipc(&record->writer_waiters, UINT64_MAX);
	uint64_t epoch =
		atomic_fetch_add_ipc(&record->global_epoch, 1) + 1;
	fill_slot(&record->slots[0], epoch, owner);
	memory_fence_release();
	atomic_store_ipc(&record->rw_state, 0);
}

uint64_t run_rwlock_reader(SharedRecord *record)
{
	uint64_t retries = 0;
	for (;;) {
		if (atomic_load_ipc(&record->writer_waiters)) {
			++retries;
			spin_pause(retries);
			continue;
		}
		uint64_t state = atomic_load_ipc(&record->rw_state);
		if ((state & RW_WRITER) || (state & RW_READERS_MASK) ==
						 RW_READERS_MASK) {
			++retries;
			spin_pause(retries);
			continue;
		}
		uint64_t expected = state;
		if (!atomic_cas_ipc(&record->rw_state, &expected, state + 1)) {
			++retries;
			spin_pause(retries);
			continue;
		}
		if (atomic_load_ipc(&record->writer_waiters)) {
			atomic_fetch_add_ipc(&record->rw_state, UINT64_MAX);
			++retries;
			spin_pause(retries);
			continue;
		}
		Snapshot snapshot = read_slot(&record->slots[0]);
		atomic_fetch_add_ipc(&record->rw_state, UINT64_MAX);
		return (retries << 1) | (valid_snapshot(snapshot) ? 0U : 1U);
	}
}

void run_rcu_writer(SharedRecord *record, uint64_t owner)
{
	acquire_writer(&record->writer_lock);
	uint64_t active = atomic_load_ipc(&record->active_slot) & 1U;
	uint64_t inactive = active ^ 1U;
	uint64_t generation =
		atomic_load_ipc(&record->slot_generation[inactive]);
	atomic_store_ipc(&record->slot_generation[inactive],
			 generation + 1);
	uint64_t epoch =
		atomic_fetch_add_ipc(&record->global_epoch, 1) + 1;
	fill_slot(&record->slots[inactive], epoch, owner);
	memory_fence_release();
	atomic_store_ipc(&record->slot_generation[inactive],
			 generation + 2);
	atomic_store_ipc(&record->active_slot, inactive);
	release_writer(&record->writer_lock);
}

uint64_t run_rcu_reader(SharedRecord *record)
{
	uint64_t retries = 0;
	for (;;) {
		uint64_t active_before =
			atomic_load_ipc(&record->active_slot) & 1U;
		uint64_t generation_before =
			atomic_load_ipc(
				&record->slot_generation[active_before]);
		if (generation_before & 1U) {
			++retries;
			spin_pause(retries);
			continue;
		}
		Snapshot snapshot = read_slot(&record->slots[active_before]);
		uint64_t generation_after =
			atomic_load_ipc(
				&record->slot_generation[active_before]);
		uint64_t active_after =
			atomic_load_ipc(&record->active_slot) & 1U;
		if (active_before != active_after ||
		    generation_before != generation_after ||
		    (generation_after & 1U)) {
			++retries;
			spin_pause(retries);
			continue;
		}
		return (retries << 1) | (valid_snapshot(snapshot) ? 0U : 1U);
	}
}

int save_ssd_page(DeviceContext *context, const std::string &path,
		  unsigned char backup[TEST_PAGE_SIZE])
{
	std::memcpy(backup, context->mapping, TEST_PAGE_SIZE);
	int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
		      S_IRUSR | S_IWUSR);
	if (fd < 0)
		return fail_errno("backup", "create backup");
	if (write_full(fd, backup, TEST_PAGE_SIZE) || fsync_retry(fd)) {
		int saved_errno = errno;
		close(fd);
		errno = saved_errno;
		return fail_errno("backup", "write/fsync backup");
	}
	if (close(fd))
		return fail_errno("backup", "close backup");
	return 0;
}

int verify_restored_ssd_page(
	DeviceContext *context, const unsigned char backup[TEST_PAGE_SIZE])
{
	void *verify = mmap(nullptr, TEST_PAGE_SIZE, PROT_READ, MAP_SHARED,
			    context->fd, static_cast<off_t>(context->logical));
	if (verify == MAP_FAILED)
		return fail_errno("recovery", "verify mmap");
	int mismatch = std::memcmp(verify, backup, TEST_PAGE_SIZE);
	if (munmap(verify, TEST_PAGE_SIZE))
		return fail_errno("recovery", "verify munmap");
	if (mismatch)
		return fail_check("recovery", "restored SSD page differs");
	return 0;
}

int restore_ssd_page(DeviceContext *context,
		     const unsigned char backup[TEST_PAGE_SIZE],
		     const std::string &path)
{
	std::memcpy(context->mapping, backup, TEST_PAGE_SIZE);
	memory_fence_seq_cst();
	if (fsync_retry(context->fd))
		return fail_errno("recovery", "fsync /dev/vmem0");
	if (munmap(context->mapping, TEST_PAGE_SIZE))
		return fail_errno("recovery", "restore munmap");
	context->mapping = MAP_FAILED;
	if (verify_restored_ssd_page(context, backup))
		return 1;
	if (unlink(path.c_str()))
		return fail_errno("recovery", "remove backup");
	return 0;
}

int recover_mode(const char *device, const char *backup_path)
{
	unsigned char backup[TEST_PAGE_SIZE];
	struct stat st {};

	int backup_fd = open(backup_path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
	if (backup_fd < 0)
		return fail_errno("recovery", "open backup");
	if (fstat(backup_fd, &st) || !S_ISREG(st.st_mode) ||
	    st.st_size != static_cast<off_t>(TEST_PAGE_SIZE) ||
	    read_full(backup_fd, backup, sizeof(backup))) {
		int saved_errno = errno ? errno : EINVAL;
		close(backup_fd);
		errno = saved_errno;
		return fail_errno("recovery", "validate/read backup");
	}
	close(backup_fd);

	Options options;
	options.device = device;
	options.tier = "ssd";
	DeviceContext context;
	if (open_and_map(options, &context)) {
		close_context(&context);
		return 1;
	}
	int status = restore_ssd_page(&context, backup, backup_path);
	close_context(&context);
	return status;
}

int expected_writers(const std::string &profile, int processes)
{
	if (profile == "read-heavy")
		return 1;
	if (profile == "balanced")
		return processes / 2;
	if (profile == "write-heavy")
		return processes - 1;
	return -1;
}

int run_trials(const Options &options, int rank, int processes,
	       DeviceContext *context)
{
	auto *record = static_cast<SharedRecord *>(context->mapping);
	unsigned char backup[TEST_PAGE_SIZE] {};
	uint64_t io_errors_before = 0;
	int local_failure = 0;
	int global_failure = 0;

	if (options.profile != "custom" &&
	    expected_writers(options.profile, processes) != options.writers) {
		if (!rank)
			std::fprintf(stderr,
				"FAIL CLI: profile/writer count mismatch\n");
		local_failure = 1;
	}
	if (options.writers >= processes) {
		if (!rank)
			std::fprintf(stderr,
				"FAIL CLI: writers must be in [1, ranks-1]\n");
		local_failure = 1;
	}
	if (!rank) {
		if (validate_isolated_footprint("isolation-before"))
			local_failure = 1;
		if (read_u64_attr("io_errors", &io_errors_before))
			local_failure = fail_errno("identity", "io_errors");
	}

	MPI_Allreduce(&local_failure, &global_failure, 1, MPI_INT, MPI_MAX,
		      MPI_COMM_WORLD);
	if (global_failure)
		return 1;

	if (!options.no_header && !rank) {
		if (std::printf("%s\n", CSV_HEADER) < 0 || std::fflush(stdout) ||
		    std::ferror(stdout))
			local_failure = fail_errno("output", "CSV header");
	}
	MPI_Allreduce(&local_failure, &global_failure, 1, MPI_INT, MPI_MAX,
		      MPI_COMM_WORLD);
	if (global_failure)
		return 1;

	if (options.tier == "ssd" && !rank)
		local_failure =
			save_ssd_page(context, options.backup_file, backup);
	MPI_Allreduce(&local_failure, &global_failure, 1, MPI_INT, MPI_MAX,
		      MPI_COMM_WORLD);
	if (global_failure)
		return 1;

	for (unsigned int trial = 1; trial <= options.trials; ++trial) {
		if (!rank)
			reset_record(context->mapping);
		MPI_Barrier(MPI_COMM_WORLD);

		uint64_t local_read_ops = 0;
		uint64_t local_write_ops = 0;
		uint64_t local_retries = 0;
		uint64_t local_violations = 0;
		bool writer = rank < options.writers;
		double start = MPI_Wtime();

		for (uint64_t iteration = 0;
		     iteration < options.iterations && !stop_requested;
		     ++iteration) {
			if (writer) {
				if (options.algorithm == "seqlock")
					run_seqlock_writer(record,
							    static_cast<uint64_t>(rank));
				else if (options.algorithm == "rwlock")
					run_rwlock_writer(record,
							   static_cast<uint64_t>(rank));
				else
					run_rcu_writer(record,
						       static_cast<uint64_t>(rank));
				++local_write_ops;
			} else {
				uint64_t result;
				if (options.algorithm == "seqlock")
					result = run_seqlock_reader(record);
				else if (options.algorithm == "rwlock")
					result = run_rwlock_reader(record);
				else
					result = run_rcu_reader(record);
				local_retries += result >> 1;
				local_violations += result & 1U;
				++local_read_ops;
			}
		}
		double local_duration = MPI_Wtime() - start;
		MPI_Barrier(MPI_COMM_WORLD);

		uint64_t read_ops = 0;
		uint64_t write_ops = 0;
		uint64_t retries = 0;
		uint64_t violations = 0;
		double duration = 0.0;
		MPI_Reduce(&local_read_ops, &read_ops, 1, MPI_UINT64_T,
			   MPI_SUM, 0, MPI_COMM_WORLD);
		MPI_Reduce(&local_write_ops, &write_ops, 1, MPI_UINT64_T,
			   MPI_SUM, 0, MPI_COMM_WORLD);
		MPI_Reduce(&local_retries, &retries, 1, MPI_UINT64_T,
			   MPI_SUM, 0, MPI_COMM_WORLD);
		MPI_Reduce(&local_violations, &violations, 1, MPI_UINT64_T,
			   MPI_SUM, 0, MPI_COMM_WORLD);
		MPI_Reduce(&local_duration, &duration, 1, MPI_DOUBLE,
			   MPI_MAX, 0, MPI_COMM_WORLD);

		if (!rank) {
			uint64_t expected_reads =
				static_cast<uint64_t>(processes - options.writers) *
				options.iterations;
			uint64_t expected_writes =
				static_cast<uint64_t>(options.writers) *
				options.iterations;
			if (stop_requested || read_ops != expected_reads ||
			    write_ops != expected_writes || violations ||
			    !(duration > 0.0) || !std::isfinite(duration)) {
				std::fprintf(stderr,
					"FAIL trial: counts, duration, signal, "
					"or violation gate failed\n");
				local_failure = 1;
			} else {
				double read_mops =
					static_cast<double>(read_ops) / duration /
					1.0e6;
				double write_mops =
					static_cast<double>(write_ops) / duration /
					1.0e6;
				double total_mops = read_mops + write_mops;
				if (std::printf(
					    "%s,%s,%s,%d,%u,%d,%d,%" PRIu64
					    ",%.9f,%" PRIu64 ",%" PRIu64
					    ",%" PRIu64 ",%" PRIu64
					    ",%.9f,%.9f,%.9f\n",
					    options.tier.c_str(),
					    options.algorithm.c_str(),
					    options.profile.c_str(), processes,
					    trial, processes - options.writers,
					    options.writers, options.iterations,
					    duration, read_ops, write_ops, retries,
					    violations, read_mops, write_mops,
					    total_mops) < 0 ||
				    std::fflush(stdout) ||
				    std::ferror(stdout)) {
					fail_errno("output", "CSV output");
					local_failure = 1;
				}
			}
		}
		MPI_Allreduce(&local_failure, &global_failure, 1, MPI_INT,
			      MPI_MAX, MPI_COMM_WORLD);
		if (global_failure)
			break;
	}

	if (options.tier == "ssd") {
		if (rank) {
			if (context->mapping != MAP_FAILED &&
			    munmap(context->mapping, TEST_PAGE_SIZE))
				local_failure = fail_errno("cleanup", "munmap");
			context->mapping = MAP_FAILED;
		}
		MPI_Barrier(MPI_COMM_WORLD);
		if (!rank &&
		    restore_ssd_page(context, backup, options.backup_file))
			local_failure = 1;
		MPI_Barrier(MPI_COMM_WORLD);
	}

	if (!rank) {
		uint64_t io_errors_after = 0;
		if (validate_isolated_footprint("isolation-after"))
			local_failure = 1;
		if (read_u64_attr("io_errors", &io_errors_after))
			local_failure = fail_errno("identity", "io_errors");
		else if (io_errors_after != io_errors_before)
			local_failure =
				fail_check("identity", "io_errors increased");
	}
	MPI_Allreduce(&local_failure, &global_failure, 1, MPI_INT, MPI_MAX,
		      MPI_COMM_WORLD);
	return global_failure ? 1 : 0;
}

} // namespace

int main(int argc, char **argv)
{
	if (argc == 4 && !std::strcmp(argv[2], "--recover"))
		return recover_mode(argv[1], argv[3]);

	Options options;
	int parse_status = parse_options(argc, argv, &options);
	if (parse_status)
		return parse_status;

	struct sigaction action {};
	action.sa_handler = request_stop;
	sigemptyset(&action.sa_mask);
	sigaction(SIGINT, &action, nullptr);
	sigaction(SIGTERM, &action, nullptr);
	signal(SIGPIPE, SIG_IGN);

	if (MPI_Init(&argc, &argv) != MPI_SUCCESS)
		return fail_check("MPI", "MPI_Init failed");
	MPI_Comm_set_errhandler(MPI_COMM_WORLD, MPI_ERRORS_RETURN);

	int rank = 0;
	int processes = 0;
	MPI_Comm_rank(MPI_COMM_WORLD, &rank);
	MPI_Comm_size(MPI_COMM_WORLD, &processes);

	int local_failure = (processes < 2 || processes > 32) ? 1 : 0;
	if (local_failure && !rank)
		std::fprintf(stderr, "FAIL MPI: world size must be 2 through 32\n");

	DeviceContext context;
	if (!local_failure && open_and_map(options, &context))
		local_failure = 1;
	int global_failure = 0;
	MPI_Allreduce(&local_failure, &global_failure, 1, MPI_INT, MPI_MAX,
		      MPI_COMM_WORLD);

	int status = global_failure ? 1 :
		run_trials(options, rank, processes, &context);
	close_context(&context);
	MPI_Finalize();
	return status;
}
