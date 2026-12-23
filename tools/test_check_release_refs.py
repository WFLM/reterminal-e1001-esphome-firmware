import tempfile
import unittest
from pathlib import Path

import check_release_refs

REPO = "github://WFLM/reterminal-e1001-esphome-firmware"


class CheckReleaseRefsTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        (self.root / "packages").mkdir()
        (self.root / "example").mkdir()

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, name, text):
        (self.root / name).write_text(text, encoding="utf-8")

    def test_all_refs_match(self):
        self.write("packages/e1001.yaml", f"  component_source: {REPO}@1.0.0\n")
        self.write("example/e1001.yaml", f"  e1001: {REPO}/packages/e1001.yaml@1.0.0\n")
        self.assertEqual(check_release_refs.check("1.0.0", self.root), 0)

    def test_one_mismatch_fails(self):
        self.write("packages/e1001.yaml", f"  component_source: {REPO}@1.0.0\n")
        self.write("example/e1001.yaml", f"  e1001: {REPO}/packages/e1001.yaml@0.9.0\n")
        self.assertEqual(check_release_refs.check("1.0.0", self.root), 1)

    def test_no_refs_fails(self):
        self.write("packages/e1001.yaml", "substitutions: {}\n")
        self.assertEqual(check_release_refs.check("1.0.0", self.root), 1)

    def test_quoted_and_backticked_refs_match(self):
        self.write("example/e1001.yaml", f'  e1001: "{REPO}/packages/e1001.yaml@1.0.0"\n')
        self.write("README.md", f"Use `{REPO}/packages/e1001.yaml@1.0.0` in your config.\n")
        self.assertEqual(check_release_refs.check("1.0.0", self.root), 0)

    def test_firmware_version_must_match_too(self):
        ref = f"  component_source: {REPO}@1.0.0\n"
        self.write("packages/e1001.yaml", f"  firmware_version: 1.0.0-dev\n{ref}")
        self.assertEqual(check_release_refs.check("1.0.0", self.root), 1)
        self.write("packages/e1001.yaml", f'  firmware_version: "1.0.0"\n{ref}')
        self.assertEqual(check_release_refs.check("1.0.0", self.root), 0)


if __name__ == "__main__":
    unittest.main()
