#!/usr/bin/env python3
"""tools/package_linux_appimage.py: the AppDir it lays out and port/linux/appimage/AppRun, run against a scratch
folder with stand-in programs (install, keep a newer folder, refresh an older one, keep the player's files).
appimagetool itself is not run: that needs its download."""
import importlib.util
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('package_linux_appimage', ROOT / 'tools/package_linux_appimage.py')
appimage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(appimage)


@unittest.skipUnless(sys.platform == 'linux', 'AppRun is a Linux shell script')
class AppRunTest(unittest.TestCase):
    def test_appdir_and_apprun(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            release = tmp / 'MeleeUnlocked-1.2.3'
            (release / 'Replays').mkdir(parents=True)
            (release / 'MeleeUnlocked').write_text('#!/bin/sh\n')
            (release / 'melee_game.dbg').write_text('symbols')
            (release / '51-melee-unlocked-gc-adapter.rules').write_text('# rules\n')
            appdir = tmp / 'MeleeUnlocked.AppDir'
            appimage.build_appdir(release, appdir, '1.2.3')
            payload = appdir / 'usr/share/meleeunlocked'
            self.assertEqual((payload / 'VERSION').read_text().strip(), '1.2.3')
            self.assertFalse((payload / 'melee_game.dbg').exists())   # crash symbols stay out, as in the tar.gz
            self.assertTrue((appdir / 'meleeunlocked.png').read_bytes().startswith(b'\x89PNG'))
            desktop = (appdir / 'meleeunlocked.desktop').read_text()
            self.assertIn('Exec=MeleeUnlocked %u', desktop)
            self.assertIn('x-scheme-handler/meleeunlocked', desktop)
            appimage.check(appdir, '1.2.3')


if __name__ == '__main__':
    unittest.main()
