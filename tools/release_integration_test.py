"""Static contract checks shared by the launcher, updater and release packager."""
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]


class ReleaseIntegrationTests(unittest.TestCase):
    def read(self, relative):
        return (ROOT / relative).read_text(encoding="utf-8-sig")

    def test_one_archive_per_release(self):
        package = self.read("tools/package_release.py")
        updater = self.read("port/runtime/host/updater.cpp")
        # Since 0.7.0 a release is one -win64.zip. The updater keeps the old DLSS5-Experimental
        # name only as a fallback for a release that has no -win64.zip.
        self.assertIn('zip_folder(args.out / f"{name}-win64.zip")', package)
        self.assertIn('"-win64.zip"', updater)
        self.assertIn("DLSS5-Experimental.zip", updater)

    def test_source_port_is_offered_only_when_installed(self):
        package = self.read("tools/package_release.py")
        launcher = self.read("port/app/launcher.cpp")
        self.assertIn("--source-exe", package)
        self.assertIn("--source-dll", package)
        self.assertIn("melee_source.exe", launcher)
        self.assertIn("Source Port (not installed)", launcher)
        self.assertIn("melee_game.snapexcl", package)

    def test_releases_use_standalone_packaging(self):
        for packager in ("tools/package_release.py", "tools/package_linux_release.py", "port/mac/package_full.py"):
            self.assertNotIn("yougame-native.json", self.read(packager))

    def test_standalone_runtime_has_no_provider_client(self):
        # Scan all translation units, including ones discovered by the runtime build globs.
        for directory in ("port/app", "port/runtime", "port/linux", "sourceport/game"):
            for path in (ROOT / directory).rglob("*"):
                if not path.is_file() or path.suffix not in {".cpp", ".h", ".c", ".inc", ".inl", ".cmake"}:
                    continue
                name = path.relative_to(ROOT)
                self.assertNotIn("yougame", path.name.lower(), str(name))
                code = path.read_text(encoding="utf-8", errors="replace").lower()
                self.assertIsNone(re.search(r'^\s*#\s*include\s*[<"][^">]*yougame', code, re.M), str(name))
                for marker in ("yougame.co", "yougame::", "yougame-native.json"):
                    self.assertFalse(marker in code, f"{name}: {marker}")


if __name__ == "__main__":
    unittest.main()
