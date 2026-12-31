# mem2nvme (paper dual-SSD snapshot)

This directory is the driver tree used by the paper evaluation. It is a
vendored snapshot of the local dual-SSD `vmem_sw` bring-up, not the public
GitHub `main` pin of `https://github.com/vickiegpt/mem2nvme`.

The paper contract loads two NVMe backings:

```bash
make -C /lib/modules/$(uname -r)/build M=$PWD/host VMEM_SW_ONLY=1 modules
sudo insmod host/vmem_sw.ko \
  nvme_devs="$CXL_ANNS_NVME0,$CXL_ANNS_NVME1" \
  target_bdfs="$CXL_ANNS_BDF0,$CXL_ANNS_BDF1" \
  expected_ssd_sizes_bytes=1920383410176,1920383410176 \
  ram_size_gib=28 cache_size_gib=4 stripe_size_mib=2
```

`vmem_sw` sources carry `SPDX-License-Identifier: GPL-2.0`.
