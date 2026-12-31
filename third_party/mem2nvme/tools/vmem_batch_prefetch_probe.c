// Probe for VMEM_IOC_PREFETCH_BATCH: verifies the batched concurrent NAND
// prefetch works and measures its latency vs issuing the same pages one at a
// time via VMEM_IOC_PREFETCH_LOGICAL. This isolates the driver async path from
// the ANNS pipeline.
//
// Build: gcc -O2 -o vmem_batch_prefetch_probe vmem_batch_prefetch_probe.c
// Run:   ./vmem_batch_prefetch_probe [batch] [rounds]
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define VMEM_IOC_MAGIC 'V'
#define VMEM_BATCH_MAX 64U

struct vmem_logical_range {
  uint64_t logical_offset;
  uint64_t length;
};
struct vmem_batch_prefetch {
  uint32_t count;
  uint32_t _pad;
  uint64_t offsets[VMEM_BATCH_MAX];
};
struct vmem_layout_info {
  uint32_t abi_version, struct_size;
  uint64_t logical_size, ram_size, ssd_size, stripe_size, cache_limit, cache_used, dirty_bytes;
  uint32_t flags, _reserved;
};

#define VMEM_IOC_GET_LAYOUT _IOR(VMEM_IOC_MAGIC, 6, struct vmem_layout_info)
#define VMEM_IOC_PREFETCH_LOGICAL _IOW(VMEM_IOC_MAGIC, 8, struct vmem_logical_range)
#define VMEM_IOC_PREFETCH_BATCH _IOW(VMEM_IOC_MAGIC, 9, struct vmem_batch_prefetch)

static double now_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

int main(int argc, char **argv) {
  int batch = argc > 1 ? atoi(argv[1]) : 32;
  int rounds = argc > 2 ? atoi(argv[2]) : 200;
  if (batch < 1) batch = 1;
  if ((unsigned)batch > VMEM_BATCH_MAX) batch = VMEM_BATCH_MAX;

  int fd = open("/dev/vmem0", O_RDWR);
  if (fd < 0) {
    perror("open /dev/vmem0");
    return 1;
  }
  struct vmem_layout_info li;
  memset(&li, 0, sizeof(li));
  if (ioctl(fd, VMEM_IOC_GET_LAYOUT, &li)) {
    perror("GET_LAYOUT");
    return 1;
  }
  printf("layout: logical=%.2f GiB ram=%.2f GiB ssd=%.2f GiB stripe=%llu cache=%.2f GiB\n",
         li.logical_size / 1073741824.0, li.ram_size / 1073741824.0, li.ssd_size / 1073741824.0,
         (unsigned long long)li.stripe_size, li.cache_limit / 1073741824.0);

  const uint64_t PAGE = 4096;
  // Spread reads across a wide logical range (past 2*stripe so we hit SSD-tier
  // stripes), pseudo-random to defeat cache reuse across rounds.
  uint64_t span = li.logical_size - (uint64_t)batch * PAGE - li.stripe_size;
  unsigned seed = 12345;

  // Warm nothing: batch path
  double t_batch = 0, t_serial = 0;
  for (int r = 0; r < rounds; r++) {
    struct vmem_batch_prefetch bp;
    memset(&bp, 0, sizeof(bp));
    bp.count = batch;
    uint64_t base = ((uint64_t)rand_r(&seed) * PAGE) % span;
    base &= ~(PAGE - 1);
    for (int i = 0; i < batch; i++) bp.offsets[i] = base + (uint64_t)i * PAGE;
    double a = now_ms();
    if (ioctl(fd, VMEM_IOC_PREFETCH_BATCH, &bp)) {
      perror("PREFETCH_BATCH");
      return 1;
    }
    t_batch += now_ms() - a;
  }

  seed = 12345;  // same offsets for fair comparison
  for (int r = 0; r < rounds; r++) {
    uint64_t base = ((uint64_t)rand_r(&seed) * PAGE) % span;
    base &= ~(PAGE - 1);
    // shift by a stripe so these are fresh misses vs the batch pass
    base = (base + li.stripe_size) % span;
    base &= ~(PAGE - 1);
    double a = now_ms();
    for (int i = 0; i < batch; i++) {
      struct vmem_logical_range lr = {base + (uint64_t)i * PAGE, PAGE};
      if (ioctl(fd, VMEM_IOC_PREFETCH_LOGICAL, &lr)) {
        perror("PREFETCH_LOGICAL");
        return 1;
      }
    }
    t_serial += now_ms() - a;
  }

  printf("batch=%d rounds=%d\n", batch, rounds);
  printf("  BATCH  (concurrent): %.3f us/page  (%.3f ms/round)\n",
         t_batch * 1000.0 / (rounds * batch), t_batch / rounds);
  printf("  SERIAL (one-by-one): %.3f us/page  (%.3f ms/round)\n",
         t_serial * 1000.0 / (rounds * batch), t_serial / rounds);
  printf("  speedup (round latency): %.2fx\n", t_serial / t_batch);
  close(fd);
  return 0;
}
