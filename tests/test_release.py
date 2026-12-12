import importlib.util
from pathlib import Path
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("release", Path(__file__).resolve().parents[1] / "scripts/release-metadata.py")
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)

class ReleaseTests(unittest.TestCase):
    def parse(self, version, tag=None):
        with patch.object(Path, "read_text", return_value=version):
            return release.metadata(tag or "v" + version)

    def test_versions(self):
        self.assertEqual(self.parse("1.2.3")["prerelease"], "false")
        self.assertEqual(self.parse("0.1.0-alpha.1")["rpm_version"], "0.1.0~alpha.1")
        self.assertEqual(self.parse("1.2.3-rc.1+build.9")["rpm_version"], "1.2.3~rc.1+build.9")

    def test_reject_invalid_identity(self):
        for version in ["01.2.3", "1.2", "1.2.3-alpha.01", "1.2.3-", "1.2.3;echo bad"]:
            with self.subTest(version=version), self.assertRaises(ValueError):
                self.parse(version)
        with self.assertRaises(ValueError):
            self.parse("1.2.3", "v1.2.4")

if __name__ == "__main__":
    unittest.main()
