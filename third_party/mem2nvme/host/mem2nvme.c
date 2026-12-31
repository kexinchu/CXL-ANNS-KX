#include <linux/acpi.h>
#include <linux/async.h>
#include <linux/dmi.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/kstrtox.h>
#include <linux/memremap.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/pci.h>
#include <linux/sizes.h>
#include <linux/string.h>

#include "shell.h"

enum {
    REG_CTRL         = 0x0010,

    REG_IADDR_L      = 0x0018, // inbound address
    REG_IADDR_H      = 0x001C,

    REG_SQ_EN        = 0x3200,

    REG_CQ_DB_L      = 0x3300, // nvme's cq doorbell reg
    REG_CQ_DB_H      = 0x3304,

    REG_SQ_DB_L      = 0x3400, // nvme's sq doorbell reg
    REG_SQ_DB_H      = 0x3404,

    REG_HPS_CMD      = 0x4000,
    REG_HPS_STATUS   = 0x4004,
    REG_HPS_ARG0_L   = 0x4008,
    REG_HPS_ARG0_H   = 0x400C,
    REG_HPS_ARG1_L   = 0x4010,
    REG_HPS_ARG1_H   = 0x4014,
    REG_HPS_ARG2_L   = 0x4018,
    REG_HPS_ARG2_H   = 0x401C,
    REG_HPS_RESULT_L = 0x4020,
    REG_HPS_RESULT_H = 0x4024,
    REG_HPS_DOORBELL = 0x4028,

    REG_SSD_SIZE_L       = 0x4030,
    REG_SSD_SIZE_H       = 0x4034,
    REG_PREFETCH_POLICY  = 0x4038,
    REG_PREFETCH_DEPTH   = 0x403C,
    REG_PREFETCH_HINT_L  = 0x4068,
    REG_PREFETCH_HINT_H  = 0x406C,
};

enum {
    HPS_STATUS_IDLE  = 0,
    HPS_STATUS_BUSY  = 1,
    HPS_STATUS_DONE  = 2,
    HPS_STATUS_ERROR = 3,
};

static u64 bar0;
static u8 __iomem *mmio;
static DEFINE_MUTEX(vmem_bar_lock);
static struct pci_dev *vmem_bar_pdev;
static resource_size_t vmem_bar_phys;
static resource_size_t vmem_bar_size;
static char *target_bdf = "";

module_param(target_bdf, charp, 0444);
MODULE_PARM_DESC(target_bdf,
		 "PCI BDF to bind, for example 0000:15:00.0 (empty = any match)");

/*
 * Userspace mmap of BAR0 hangs this FPGA (completion timeout). Keep the
 * single HPS status readl behind an explicit module param so a stray
 * sysfs cat cannot wedge the machine.
 */
static bool allow_hps_mmio;
module_param(allow_hps_mmio, bool, 0644);
MODULE_PARM_DESC(allow_hps_mmio,
		 "Permit one kernel readl of REG_HPS_STATUS via sysfs (default off)");

#define MEM2NVME_HPS_POLL_INTERVAL_US	1000
#define MEM2NVME_HPS_TIMEOUT_US		5000000

static inline void mem2nvme_writeq(u64 value, u8 __iomem *addr)
{
    writel(lower_32_bits(value), addr);
    writel(upper_32_bits(value), addr + sizeof(u32));
}

static inline u64 mem2nvme_readq(u8 __iomem *addr)
{
    u64 low = readl(addr);
    u64 high = readl(addr + sizeof(u32));

    return low | (high << 32);
}

static int mem2nvme_read_hps_status(u32 *status)
{
    if (!status)
        return -EINVAL;
    if (!allow_hps_mmio)
        return -EOPNOTSUPP;
    if (!mmio)
        return -ENODEV;

    *status = readl(mmio + REG_HPS_STATUS);
    if (*status > HPS_STATUS_ERROR)
        return -EOPNOTSUPP;

    return 0;
}

static int mem2nvme_read_prefetch_cfg(u32 *policy, u32 *depth)
{
    if (!policy || !depth)
        return -EINVAL;
    if (!allow_hps_mmio)
        return -EOPNOTSUPP;
    if (!mmio)
        return -ENODEV;

    *policy = readl(mmio + REG_PREFETCH_POLICY);
    *depth = readl(mmio + REG_PREFETCH_DEPTH);
    if (*policy == U32_MAX && *depth == U32_MAX)
        return -EOPNOTSUPP;
    if (*policy > VMEM_PREFETCH_ADAPTIVE)
        return -EIO;

    return 0;
}

/* sqcq : 0 is SQ, 1 is CQ*/
int shell_driver_get_queue_addr_ntc(int nvme_index, u64 *addr, int sqcq)
{
    static const u64 sqcq_map[] = {
        0x80000000, // SQ
        0x98000000, // CQ
    };
    if (sqcq < 0 || sqcq >= ARRAY_SIZE(sqcq_map))
        return -EINVAL;
    if (!mmio) {
        pr_err("mem2nvme: mmio not mapped, FPGA device not probed\n");
        return -ENODEV;
    }
    *addr = sqcq_map[sqcq] + bar0;
    return 0;
}

int shell_driver_set_db_reg_addr(u32 nidx, u32 qid, u64 sq_db_addr, u64 cq_db_addr)
{
    if (!mmio) {
        pr_err("mem2nvme: mmio not mapped, FPGA device not probed\n");
        return -ENODEV;
    }
    printk("nidx=%d, qid=%d, sq_db=%llx, cq_db=%llx\n", nidx, qid, sq_db_addr, cq_db_addr);
    writel(lower_32_bits(sq_db_addr), mmio + REG_SQ_DB_L);
    writel(upper_32_bits(sq_db_addr), mmio + REG_SQ_DB_H);

    writel(lower_32_bits(cq_db_addr), mmio + REG_CQ_DB_L);
    writel(upper_32_bits(cq_db_addr), mmio + REG_CQ_DB_H);

    return 0;
}

int shell_driver_enable_sq(u32 nvme_index, u32 en_mask)
{
    if (!mmio) {
        pr_err("mem2nvme: mmio not mapped, FPGA device not probed\n");
        return -ENODEV;
    }
    printk("en_mask=%x\n", en_mask);
    writel(en_mask, mmio + REG_SQ_EN);
    return 0;
}

int shell_driver_hps_status(u32 *status)
{
    return mem2nvme_read_hps_status(status);
}

bool shell_driver_hps_mmio_allowed(void)
{
    return allow_hps_mmio;
}

int shell_driver_hps_submit(u32 opcode, u64 src, u64 dst, u64 len, u64 *result)
{
    u32 status;
    int ret;

    if (!mmio) {
        pr_err("mem2nvme: mmio not mapped, FPGA device not probed\n");
        return -ENODEV;
    }

    ret = mem2nvme_read_hps_status(&status);
    if (ret)
        return ret;

    mem2nvme_writeq(src, mmio + REG_HPS_ARG0_L);
    mem2nvme_writeq(dst, mmio + REG_HPS_ARG1_L);
    mem2nvme_writeq(len, mmio + REG_HPS_ARG2_L);
    writel(opcode, mmio + REG_HPS_CMD);
    writel(1, mmio + REG_HPS_DOORBELL);

    ret = readl_poll_timeout(mmio + REG_HPS_STATUS, status,
                             status == HPS_STATUS_DONE ||
                             status == HPS_STATUS_ERROR ||
                             status > HPS_STATUS_ERROR,
                             MEM2NVME_HPS_POLL_INTERVAL_US,
                             MEM2NVME_HPS_TIMEOUT_US);
    if (ret) {
        pr_err("mem2nvme: HPS opcode %#x timed out (last status %#x)\n",
               opcode, status);
        return ret;
    }

    if (status > HPS_STATUS_ERROR)
        return -EOPNOTSUPP;

    if (status == HPS_STATUS_ERROR) {
        pr_err("mem2nvme: HPS opcode %#x failed\n", opcode);
        return -EIO;
    }

    if (result)
        *result = mem2nvme_readq(mmio + REG_HPS_RESULT_L);

    return 0;
}

u64 shell_driver_read_ssd_size(void)
{
    u64 size;

    if (!allow_hps_mmio || !mmio)
        return 0;

    size = mem2nvme_readq(mmio + REG_SSD_SIZE_L);
    if (size == U64_MAX) {
        pr_warn_once("mem2nvme: SSD size register is unavailable\n");
        return 0;
    }

    return size;
}

int shell_driver_set_prefetch_policy(u32 policy, u32 depth)
{
    u32 readback_policy;
    u32 readback_depth;
    int ret;

    if (policy > VMEM_PREFETCH_ADAPTIVE)
        return -EINVAL;
    ret = mem2nvme_read_prefetch_cfg(&readback_policy, &readback_depth);
    if (ret)
        return ret;

    writel(policy, mmio + REG_PREFETCH_POLICY);
    writel(depth,  mmio + REG_PREFETCH_DEPTH);
    readback_policy = readl(mmio + REG_PREFETCH_POLICY);
    readback_depth = readl(mmio + REG_PREFETCH_DEPTH);
    if (readback_policy != policy || readback_depth != depth)
        return -EIO;

    return 0;
}

int shell_driver_get_prefetch_policy(u32 *policy, u32 *depth)
{
    return mem2nvme_read_prefetch_cfg(policy, depth);
}

int shell_driver_write_prefetch_hint(u64 addr)
{
    u32 policy;
    u32 depth;
    int ret;

    ret = mem2nvme_read_prefetch_cfg(&policy, &depth);
    if (ret)
        return ret;

    mem2nvme_writeq(addr, mmio + REG_PREFETCH_HINT_L);
    return 0;
}

int shell_driver_get_vmem_bar(struct vmem_bar_info *info)
{
    struct pci_dev *pdev;
    int ret = 0;

    if (!info)
        return -EINVAL;

    mutex_lock(&vmem_bar_lock);
    pdev = vmem_bar_pdev;
    if (!pdev || !vmem_bar_size || !mmio) {
        ret = -ENODEV;
        goto out_unlock;
    }

    if (!try_module_get(THIS_MODULE)) {
        ret = -ENODEV;
        goto out_unlock;
    }

    get_device(&pdev->dev);
    memset(info, 0, sizeof(*info));
    info->dev = &pdev->dev;
    info->phys = vmem_bar_phys;
    info->size = vmem_bar_size;
    info->numa_node = dev_to_node(&pdev->dev);
    info->flags = VMEM_INFO_F_NVMEX_BAR;

out_unlock:
    mutex_unlock(&vmem_bar_lock);
    return ret;
}

void shell_driver_put_vmem_bar(struct device *dev)
{
    if (dev)
        put_device(dev);
    module_put(THIS_MODULE);
}

EXPORT_SYMBOL_GPL(shell_driver_enable_sq);
EXPORT_SYMBOL_GPL(shell_driver_get_queue_addr_ntc);
EXPORT_SYMBOL_GPL(shell_driver_set_db_reg_addr);
EXPORT_SYMBOL_GPL(shell_driver_hps_submit);
EXPORT_SYMBOL_GPL(shell_driver_hps_status);
EXPORT_SYMBOL_GPL(shell_driver_hps_mmio_allowed);
EXPORT_SYMBOL_GPL(shell_driver_read_ssd_size);
EXPORT_SYMBOL_GPL(shell_driver_set_prefetch_policy);
EXPORT_SYMBOL_GPL(shell_driver_get_prefetch_policy);
EXPORT_SYMBOL_GPL(shell_driver_write_prefetch_hint);
EXPORT_SYMBOL_GPL(shell_driver_get_vmem_bar);
EXPORT_SYMBOL_GPL(shell_driver_put_vmem_bar);

static int ntc_probe(struct pci_dev *pdev, const struct pci_device_id *id)
{
	int err = -ENOMEM;
    u32 ibar;
    resource_size_t bar_len;

    if (target_bdf[0] && strcmp(target_bdf, pci_name(pdev))) {
        dev_info(&pdev->dev, "skipping PCI function %s; target_bdf=%s\n",
                 pci_name(pdev), target_bdf);
        return -ENODEV;
    }

    bar_len = pci_resource_len(pdev, 0);
    if (bar_len < SZ_32G) {
        dev_info(&pdev->dev,
                 "skipping BAR0 size 0x%llx; reserved for vmem\n",
                 (unsigned long long)bar_len);
        return -ENODEV;
    }

    dev_info(&pdev->dev, "pci function %s\n", dev_name(&pdev->dev));
    err = pcim_enable_device(pdev);
    if (err < 0) {
        dev_err(&pdev->dev, "%s: pcim_enable_device failed: %d\n", __func__, err);
        return err;
    }
	pci_set_master(pdev);

    err = pcim_iomap_regions(pdev, BIT(0), "ntcx");
    if (err < 0) {
        dev_err(&pdev->dev, "%s: pcim_iomap_region 0 failed: %d\n", __func__, err);
        return err;
    }

    bar0 = pci_resource_start(pdev, 0);
    mmio = pcim_iomap_table(pdev)[0];
    mutex_lock(&vmem_bar_lock);
    vmem_bar_pdev = pdev;
    vmem_bar_phys = pci_resource_start(pdev, 0);
    vmem_bar_size = pci_resource_len(pdev, 0);
    mutex_unlock(&vmem_bar_lock);
    bar0 += (0x1UL << 32); // map to ssdinit address space

    ibar = bar0 >> 32;
    ibar -= 0x20;
    dev_info(&pdev->dev, "bar0=%016llx, ibar=%08x\n", bar0, ibar);
    writel(0,        mmio + REG_IADDR_L);
    writel(ibar, mmio + REG_IADDR_H);

    writel(0x1, mmio + REG_CTRL); // nvme device ready 

    return err;
}

static void ntc_remove(struct pci_dev *pdev)
{
    mutex_lock(&vmem_bar_lock);
    if (vmem_bar_pdev == pdev) {
        vmem_bar_pdev = NULL;
        vmem_bar_phys = 0;
        vmem_bar_size = 0;
        mmio = NULL;
        bar0 = 0;
    }
    mutex_unlock(&vmem_bar_lock);
}

static const struct pci_device_id ntc_id_table[] = {
	{ PCI_DEVICE(0x1172, 0x0000), },
	{ 0, }
};

MODULE_DEVICE_TABLE(pci, ntc_id_table);

static ssize_t hps_status_show(struct device *dev,
			       struct device_attribute *attr, char *buf)
{
	u32 raw;

	if (!allow_hps_mmio)
		return sysfs_emit(buf, "gated\n");
	if (!mmio)
		return sysfs_emit(buf, "unmapped\n");
	raw = readl(mmio + REG_HPS_STATUS);
	if (raw > HPS_STATUS_ERROR)
		return sysfs_emit(buf, "raw=0x%x unsupported\n", raw);
	return sysfs_emit(buf, "raw=0x%x\n", raw);
}
static DEVICE_ATTR_RO(hps_status);

static ssize_t hps_nop_store(struct device *dev,
			     struct device_attribute *attr,
			     const char *buf, size_t count)
{
	u64 result = 0;
	int ret;

	if (!allow_hps_mmio)
		return -EOPNOTSUPP;
	ret = shell_driver_hps_submit(HPS_NOP, 0, 0, 0, &result);
	if (ret)
		return ret;
	return count;
}
static DEVICE_ATTR_WO(hps_nop);

static struct attribute *ntc_attrs[] = {
	&dev_attr_hps_status.attr,
	&dev_attr_hps_nop.attr,
	NULL,
};
ATTRIBUTE_GROUPS(ntc);

static struct pci_driver ntc_driver = {
	.name		= "ntcx",
	.id_table	= ntc_id_table,
	.probe		= ntc_probe,
	.remove		= ntc_remove,
	.dev_groups	= ntc_groups,
};

static int __init ntc_init(void)
{
	return pci_register_driver(&ntc_driver);
}

static void __exit ntc_exit(void)
{
	pci_unregister_driver(&ntc_driver);
}

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("nvmex mem2nvme BAR provider");
MODULE_VERSION("1.0");
module_init(ntc_init);
module_exit(ntc_exit);
