"""Offscreen checks for a Windows launcher preview. Only writes a temporary copy."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

def check(source):
    # A UI-only fixture can launch even if the game cannot generate Sys.
    manifest = source / "deltas" / "manifest.json"
    for entry in json.loads(manifest.read_text(encoding="utf8"))["files"]:
        assert (manifest.parent / entry["delta"]).is_file(), entry["delta"]
    assert (source / "Sys").is_dir()
    with tempfile.TemporaryDirectory(prefix="mu-settings-") as tmp:
        root = Path(tmp)
        exe = root / "MeleeUnlockedLauncher.exe"
        shutil.copy2(source / exe.name, exe)
        for name in ("melee_source.exe","melee_game.dll"):
            shutil.copy2(source / name, root)
        edition = source / "edition.txt"
        if edition.exists():
            shutil.copy2(edition, root)
        config = root / "launcher.ini"
        config.write_text("engine=1\nlook=2\nlobbybeta=1\nlobbypreview=1\n")
        settings = root / "port-settings.ini"
        settings.write_text("volume 70\nuntouched value with spaces\nchat_mute test|Test\n")
        env = dict(os.environ, MELEE_LAUNCHER_TEST="1", MELEE_LAUNCHER_TEST_SCRIPT="commands.txt",
                   LOCALAPPDATA=str(root), APPDATA=str(root))
        for name in ("MELEE_LAUNCHER_TEST_REAL_START", "MELEE_LAUNCHER_TEST_UPDATER"):
            env.pop(name, None)
        def run(script):
            (root / "commands.txt").write_text(script+"\nquit\n")
            subprocess.run([str(exe)], cwd=root, env=env, timeout=30, check=True, creationflags=0x08000000)
        run("""hub 0
click 280 122
hub 3
click 571 138
hub 9
click 273 122
click 273 171
click 273 219
hub 6
click 375 80
click 271 339
wait 1200
hub 7
click 1125 127""")
        lines = settings.read_text().splitlines()
        assert "unlock_all 0" in lines and "untouched value with spaces" in lines
        assert "chat_mute test|Test" in lines
        assert len([v for v in lines if v.startswith("volume ")])==1
        assert "volume 70" not in lines, lines
        prefs = root / "launcher-social.ini"
        saved = set(prefs.read_text().splitlines())
        assert {"@public 1","@chat 1","@invites 1","@mode 1","@size 4","@stocks 4","@items 0"} <= saved, saved
        actions = (root / "launcher-actions.log").read_text()
        assert "--create-friends-room private --room-rules 1,4,255 --room-settings 1,4,-" in actions, actions
        assert "--invite-code KIRB#221 --room-rules 1,4,255 --room-settings 1,4,-" in actions, actions
        run("""hub 0
click 280 122
hub 9
click 273 122
hub 6
click 271 339""")
        assert "unlock_all 1" in settings.read_text().splitlines()
        assert "@public 0" in prefs.read_text().splitlines()
        assert (root / "launcher-actions.log").read_text().count("--create-friends-room private --room-rules 1,4,255 --room-settings 1,4,-")==2
        # Switch the palette, reopen the launcher and switch back.
        current = int(edition.read_text()) if edition.exists() else 1
        delta = -1 if current == 3 else 1
        right, left = 700, 582
        for direction, expected in ((delta, current+delta), (-delta, current)):
            run(f"hub 11\nclick {right if direction>0 else left} 124")
            assert f"skinlook={expected}" in config.read_text().splitlines(), expected
        print(source.name, "slider, persistence, muted alerts, room, invite and palette restart checks passed")

if __name__=="__main__":
    check(Path(sys.argv[1]).resolve())
