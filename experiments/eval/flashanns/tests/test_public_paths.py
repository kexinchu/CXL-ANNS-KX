import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[4]
SCAN_ROOTS = ("tools", "motivation_exps", "serving", "experiments")
SCAN_SUFFIXES = {".sh", ".py", ".cpp", ".hpp", ".h"}


class PublicPathTest(unittest.TestCase):
    def test_public_sources_do_not_hardcode_mnt_disk0(self):
        offenders = []
        for folder in SCAN_ROOTS:
            for path in (ROOT / folder).rglob("*"):
                if not path.is_file() or path.suffix not in SCAN_SUFFIXES:
                    continue
                if "tests" in path.parts:
                    continue
                text = path.read_text(encoding="utf-8", errors="replace")
                if "/mnt/disk0" in text:
                    offenders.append(str(path.relative_to(ROOT)))
        self.assertEqual(offenders, [])

    def test_shell_scripts_default_cxl_anns_data_under_repo(self):
        sample = (ROOT / "tools" / "run_hide_10m_t1.sh").read_text(encoding="utf-8")
        self.assertIn("CXL_ANNS_DATA=${CXL_ANNS_DATA:-$ROOT/datasets}", sample)
        self.assertIn("SRV=$CXL_ANNS_DATA/serving_t2i_10m", sample)

    def test_public_scripts_use_overridable_device_ids(self):
        helper = (ROOT / "tools" / "cxl_anns_hw.sh").read_text(encoding="utf-8")
        self.assertIn("CXL_ANNS_NVME0=", helper)
        self.assertIn("CXL_ANNS_BDF0=", helper)
        offenders = []
        needles = (
            "/dev/nvme1n1",
            "/dev/nvme2n1",
            "7EU0A01P0XK1",
            "2F50A1360XK3",
            "S6USNE0TA08224",
            "/home/victoryang00",
            "/root/chukexin",
        )
        for path in (ROOT / "tools").glob("*.sh"):
            if path.name == "cxl_anns_hw.sh":
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            for needle in needles:
                if needle in text:
                    offenders.append(f"{path.name}:{needle}")
        self.assertEqual(offenders, [])

    def test_paper_driver_supports_dual_ssd_module_params(self):
        source = (ROOT / "third_party/mem2nvme/host/vmem_sw_main.c").read_text(
            encoding="utf-8"
        )
        self.assertTrue((ROOT / "third_party/mem2nvme/host/vmem_sw_backing.h").is_file())
        self.assertIn("nvme_devs", source)
        self.assertIn("target_bdfs", source)
        self.assertIn("cache_size_mib", source)


if __name__ == "__main__":
    unittest.main()
