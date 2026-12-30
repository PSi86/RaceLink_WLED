import json
import pathlib
import shutil
import unittest
from uuid import uuid4

from scripts.bump_release_version import bump_release_version, render_header

ROOT = pathlib.Path(__file__).resolve().parents[1]


class BumpReleaseVersionTests(unittest.TestCase):
    def _write_version_file(self, version: str) -> pathlib.Path:
        temp_dir = ROOT / f".bump-release-version-{uuid4().hex}"
        temp_dir.mkdir()
        version_file = temp_dir / "version.json"
        version_file.write_text(
            json.dumps({"version": version}, indent=2) + "\n",
            encoding="utf-8",
        )
        self.addCleanup(lambda: shutil.rmtree(temp_dir, ignore_errors=True))
        return version_file

    @staticmethod
    def _bump(version_file, version: str) -> str:
        return bump_release_version(
            version_file=version_file, header_file=version_file.with_name("version.h"), version=version)

    def test_explicit_version_is_normalized(self):
        version_file = self._write_version_file("0.1.0")

        version = self._bump(version_file, "v1.2.3")

        self.assertEqual(version, "1.2.3")
        self.assertEqual(
            json.loads(version_file.read_text(encoding="utf-8"))["version"],
            "1.2.3",
        )

    def test_empty_version_increments_patch(self):
        version_file = self._write_version_file("0.1.0")

        version = self._bump(version_file, "")

        self.assertEqual(version, "0.1.1")

    def test_invalid_explicit_version_fails(self):
        version_file = self._write_version_file("0.1.0")

        with self.assertRaisesRegex(ValueError, "Version must look like semantic versioning"):
            self._bump(version_file, "banana")

    def test_invalid_current_version_fails(self):
        version_file = self._write_version_file("banana")

        with self.assertRaisesRegex(ValueError, "Current release version is not valid semver"):
            self._bump(version_file, "")

    def test_header_carries_the_same_version(self):
        version_file = self._write_version_file("0.1.9")
        self._bump(version_file, "1.2.3-rc1")
        header = version_file.with_name("version.h").read_text(encoding="utf-8")
        self.assertIn('#define RACELINK_VERSION "1.2.3-rc1"\n', header)
        for line in ("_MAJOR 1", "_MINOR 2", "_PATCH 3"):
            self.assertIn(f"#define RACELINK_VERSION{line}\n", header)

    def test_version_that_no_device_can_report_changes_nothing(self):
        version_file = self._write_version_file("0.1.9")
        before = version_file.read_bytes()
        for version in ("8.0.0", "1.32.0", "1.0.256"):
            with self.assertRaisesRegex(ValueError, "does not fit"):
                self._bump(version_file, version)
        self.assertEqual(version_file.read_bytes(), before)

    def test_committed_header_belongs_to_version_json(self):
        root = ROOT
        version = json.loads((root / "version.json").read_text(encoding="utf-8"))["version"]
        self.assertEqual((root / "racelink_version.h").read_text(encoding="utf-8"), render_header(version))

    def test_release_commits_the_header(self):
        workflow = (ROOT / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        self.assertIn("git add version.json racelink_version.h\n", workflow)


if __name__ == "__main__":
    unittest.main()
