#!/usr/bin/env python3
"""Package the Linux release as an AppImage: release/MeleeUnlocked-<version>-x86_64.AppImage.

The AppImage carries the same folder as release/MeleeUnlocked-<version>-linux-x86_64.tar.gz (made by
tools/package_linux_release.py, which this reads: its staged folder, or the archive itself) under
usr/share/meleeunlocked, and port/linux/appimage/AppRun as its entry point. The game is a portable folder that
writes beside itself and updates in place, so AppRun copies that folder into ~/.local/share/MeleeUnlocked (or
$MELEE_UNLOCKED_HOME) when the AppImage is newer than what is there, and starts the launcher from it. Settings, saves,
replays and mods stay in that folder; the launcher's own updater keeps working on it.

The tar.gz stays the release's main Linux download (the updater reads it). This file is one more way to install:
download, chmod +x, double-click; it also suits Steam Deck and immutable distributions (no package manager needed).

    python3 tools/package_linux_release.py
    python3 tools/package_linux_appimage.py

appimagetool (it also needs desktop-file-validate: apt install desktop-file-utils) is the pinned 1.9.0 release, downloaded once into build/appimage/ and checked against its SHA-256,
unless --appimagetool names one. It needs no FUSE here (APPIMAGE_EXTRACT_AND_RUN). --check runs the built AppImage's
AppRun against a scratch folder: install, keep a newer folder, refresh an older one.
"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import stat
import struct
import subprocess
import sys
import tarfile
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
APPIMAGETOOL_URL = 'https://github.com/AppImage/appimagetool/releases/download/1.9.0/appimagetool-x86_64.AppImage'
APPIMAGETOOL_SHA256 = '46fdd785094c7f6e545b61afcfb0f3d98d8eab243f644b4b17698c01d06083d1'
APP_ID = 'meleeunlocked'

DESKTOP = """[Desktop Entry]
Type=Application
Name=Melee Unlocked
Comment=Super Smash Bros. Melee, natively
Exec=MeleeUnlocked %u
Icon={app_id}
Terminal=false
Categories=Game;
MimeType=x-scheme-handler/meleeunlocked;
StartupWMClass=MeleeUnlocked
X-AppImage-Version={version}
"""


def largest_png_in_ico(ico: Path) -> bytes:
    """The biggest PNG picture in a Windows .ico (port/app/launcher.ico has 16 to 256 px, all PNG)."""
    data = ico.read_bytes()
    reserved, kind, count = struct.unpack_from('<HHH', data, 0)
    if reserved != 0 or kind != 1:
        raise SystemExit(f'{ico}: not an icon file')
    best = None
    for i in range(count):
        w, h, _, _, _, _, size, offset = struct.unpack_from('<BBBBHHII', data, 6 + 16 * i)
        side = w or 256
        picture = data[offset:offset + size]
        if picture.startswith(b'\x89PNG\r\n\x1a\n') and (best is None or side > best[0]):
            best = (side, picture)
    if not best:
        raise SystemExit(f'{ico}: no PNG picture inside')
    return best[1]


def appimagetool(path: Path | None) -> Path:
    if path:
        return path
    tool = ROOT / 'build/appimage/appimagetool-1.9.0-x86_64.AppImage'
    if not tool.is_file() or hashlib.sha256(tool.read_bytes()).hexdigest() != APPIMAGETOOL_SHA256:
        tool.parent.mkdir(parents=True, exist_ok=True)
        print(f'downloading {APPIMAGETOOL_URL}', flush=True)
        with urllib.request.urlopen(APPIMAGETOOL_URL, timeout=120) as response:
            body = response.read()
        if hashlib.sha256(body).hexdigest() != APPIMAGETOOL_SHA256:
            raise SystemExit('appimagetool download does not match its pinned SHA-256')
        tool.write_bytes(body)
    tool.chmod(tool.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    return tool


def release_folder(args, version: str, scratch: Path) -> Path:
    """The release folder: --folder, else the staged one package_linux_release.py left, else unpacked from the archive."""
    if args.folder:
        return args.folder
    staged = ROOT / 'release/linux-stage' / f'MeleeUnlocked-{version}'
    if staged.is_dir() and not args.archive:
        return staged
    archive = args.archive or ROOT / 'release' / f'MeleeUnlocked-{version}-linux-x86_64.tar.gz'
    if not archive.is_file():
        raise SystemExit(f'missing {archive} (run tools/package_linux_release.py first, or pass --folder)')
    with tarfile.open(archive) as tar:
        tar.extractall(scratch, filter='data')
    folders = [p for p in scratch.iterdir() if p.is_dir()]
    if len(folders) != 1:
        raise SystemExit(f'{archive}: expected one top folder')
    return folders[0]


def build_appdir(folder: Path, appdir: Path, version: str):
    if not (folder / 'MeleeUnlocked').is_file():
        raise SystemExit(f'{folder} has no MeleeUnlocked launcher: not a release folder')
    payload = appdir / 'usr/share' / APP_ID
    # The crash symbols stay out, as in the tar.gz.
    shutil.copytree(folder, payload, symlinks=True, ignore=shutil.ignore_patterns('*.dbg'))
    (payload / 'VERSION').write_text(version + '\n', encoding='utf-8')
    shutil.copy2(ROOT / 'port/linux/appimage/AppRun', appdir / 'AppRun')
    os.chmod(appdir / 'AppRun', 0o755)
    (appdir / f'{APP_ID}.desktop').write_text(DESKTOP.format(app_id=APP_ID, version=version), encoding='utf-8')
    icon = largest_png_in_ico(ROOT / 'port/app/launcher.ico')
    (appdir / f'{APP_ID}.png').write_bytes(icon)
    icons = appdir / 'usr/share/icons/hicolor/256x256/apps'
    icons.mkdir(parents=True)
    (icons / f'{APP_ID}.png').write_bytes(icon)
    os.symlink(f'{APP_ID}.png', appdir / '.DirIcon')


def run_apprun(appdir: Path, home: Path, *args: str) -> subprocess.CompletedProcess:
    env = dict(os.environ, MELEE_UNLOCKED_HOME=str(home))
    return subprocess.run([str(appdir / 'AppRun'), *args], env=env, capture_output=True, text=True, timeout=600)


def check(appdir: Path, version: str):
    """AppRun on a scratch folder, with stand-in programs: what it copies, keeps and starts."""
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        fake = tmp / 'AppDir'
        shutil.copytree(appdir / 'usr/share' / APP_ID, fake / 'usr/share' / APP_ID, symlinks=True,
                        ignore=shutil.ignore_patterns('lib', 'bin', 'tools', 'ProAI', 'Sys*', 'ui_sources', 'shadercache'))
        shutil.copy2(appdir / 'AppRun', fake / 'AppRun')
        payload = fake / 'usr/share' / APP_ID

        def stand_in(path: Path, says: str):
            path.write_text(f'#!/bin/sh\n{says}\n', encoding='utf-8')
            path.chmod(0o755)
        stand_in(payload / 'MeleeUnlocked', 'echo "launcher $*"')
        stand_in(payload / 'melee_source', f'[ "$1" = --version ] && echo {version}')
        home = tmp / 'home'

        r = run_apprun(fake, home, '--play')
        assert r.returncode == 0 and r.stdout.strip() == 'launcher --play', r
        assert f'installing {version}' in r.stderr, r.stderr
        assert (home / '.installed-version').read_text().strip() == version
        assert os.access(home / 'MeleeUnlocked', os.X_OK)
        (home / 'port-settings.ini').write_text('kept\n')
        (home / 'Replays/Game_1.slp').write_text('kept\n')

        # Same version: nothing copied.
        r = run_apprun(fake, home)
        assert r.returncode == 0 and 'installing' not in r.stderr and 'updating' not in r.stderr, r.stderr

        # The folder's updater moved it past this AppImage: it is started as it is.
        stand_in(home / 'melee_source', '[ "$1" = --version ] && echo 99.0.0')
        r = run_apprun(fake, home)
        assert r.returncode == 0 and 'newer than this AppImage' in r.stderr, r.stderr
        assert '99.0.0' in (home / 'melee_source').read_text()

        # An older folder is refreshed; the player's files stay.
        stand_in(home / 'melee_source', '[ "$1" = --version ] && echo 0.0.1')
        r = run_apprun(fake, home)
        assert r.returncode == 0 and f'updating {home} from 0.0.1 to {version}' in r.stderr, r.stderr
        assert (home / 'port-settings.ini').read_text() == 'kept\n'
        assert (home / 'Replays/Game_1.slp').read_text() == 'kept\n'

        r = run_apprun(fake, home, '--data-folder')
        assert r.stdout.strip() == str(home), r
    print('AppRun: installs, keeps a newer folder, refreshes an older one, keeps the player\'s files')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--folder', type=Path, help='a release folder (default: release/linux-stage/MeleeUnlocked-<version>)')
    parser.add_argument('--archive', type=Path, help='a release .tar.gz to unpack instead of the staged folder')
    parser.add_argument('--appimagetool', type=Path, help='an appimagetool to use instead of the pinned download')
    parser.add_argument('--out', type=Path, default=ROOT / 'release')
    parser.add_argument('--version', default=(ROOT / 'VERSION').read_text().strip())
    parser.add_argument('--check', action='store_true', help='also run AppRun against a scratch folder')
    args = parser.parse_args()
    if sys.platform != 'linux':
        parser.error('run this inside Linux (WSL is fine)')
    version = args.version
    if not shutil.which('desktop-file-validate'):
        raise SystemExit('appimagetool needs desktop-file-validate (apt install desktop-file-utils)')
    with tempfile.TemporaryDirectory() as scratch:
        scratch = Path(scratch)
        folder = release_folder(args, version, scratch / 'unpacked')
        appdir = args.out / 'appimage-stage' / 'MeleeUnlocked.AppDir'
        if appdir.parent.exists():
            shutil.rmtree(appdir.parent)
        appdir.parent.mkdir(parents=True)
        build_appdir(folder, appdir, version)
        if args.check:
            check(appdir, version)
        out = args.out / f'MeleeUnlocked-{version}-x86_64.AppImage'
        if out.exists():
            out.unlink()
        env = dict(os.environ, ARCH='x86_64', APPIMAGE_EXTRACT_AND_RUN='1', VERSION=version)
        subprocess.run([str(appimagetool(args.appimagetool)), '--no-appstream', str(appdir), str(out)], env=env, check=True)
    shutil.rmtree(args.out / 'appimage-stage', ignore_errors=True)
    print(f'{out} ({out.stat().st_size / 1e6:.1f} MB)')


if __name__ == '__main__':
    main()
