"""Proximity voice chat, local pair: two hidden Source Port games in a Direct pair on local peering, the
pairing counted as a YouGame match (MELEE_TEST_VOICE_PEER, local test peering only).

Player 1's microphone is a 440 Hz test tone held on push to talk (MELEE_TEST_VOICE_TONE, _TALK); player 2's is
an 880 Hz tone never pushed (no real microphone is ever opened, and push to talk released must send nothing). Player 2's
output is recorded silently (MELEE_AUDIO_DEVICE_DUMP: the device plays silence) with the game's own sound
at 1%, voices at full. Nothing is ever heard on this PC.

    python tools/voice_pair_check.py --bin <Release folder>                 # both on: voice must work
    python tools/voice_pair_check.py --bin <...> --off 2                    # player 2 keeps it off
    python tools/voice_pair_check.py --bin <...> --slippi                   # a Slippi pairing: never voice

Pass (both on): one game started, checksums compared with none mismatched, both voice sessions on, frames
sent by player 1 and received by player 2, nothing sent by player 2, the tone clearly in player 2's recording, and,
lined up against player 2's position trace, its loudness following voice_scene's volume and its left/right
balance following the pan (correlations; only judged when the fighters moved enough to tell). --off 2 and --slippi: no voice session on either
side and no frame sent.
"""
import argparse
import math
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from warmup_pair_check import bot, parse   # noqa: E402  the same menus and log reading


def read_float_wav(path):
    try:
        data = path.read_bytes()
    except OSError:
        return 0, []
    if len(data) < 44 or data[:4] != b"RIFF":
        return 0, []
    channels, rate = struct.unpack_from("<HI", data, 22)
    at = 12
    while at + 8 <= len(data):
        tag, size = data[at:at + 4], struct.unpack_from("<I", data, at + 4)[0]
        if tag == b"data":
            body = data[at + 8:] if size == 0 else data[at + 8:at + 8 + size]
            n = len(body) // 4
            samples = struct.unpack(f"<{n}f", body[:n * 4])
            return rate, [samples[c::channels] for c in range(min(channels, 2))]
        at += 8 + size
    return 0, []


def goertzel(x, rate, freq):
    k = 2 * math.cos(2 * math.pi * freq / rate)
    s1 = s2 = 0.0
    for v in x:
        s1, s2 = v + k * s1 - s2, s1
    return math.sqrt(max(0.0, s1 * s1 + s2 * s2 - k * s1 * s2)) / max(1, len(x))


def corr(a, b):
    n = len(a)
    if n < 3:
        return 0.0
    ma, mb = sum(a) / n, sum(b) / n
    va = sum((x - ma) ** 2 for x in a)
    vb = sum((y - mb) ** 2 for y in b)
    if va <= 0 or vb <= 0:
        return 0.0
    return sum((x - ma) * (y - mb) for x, y in zip(a, b)) / math.sqrt(va * vb)


def sd(a):
    if len(a) < 2:
        return 0.0
    m = sum(a) / len(a)
    return math.sqrt(sum((x - m) ** 2 for x in a) / len(a))


def align(rate, ears, trace):
    """The recording in 50 ms steps (the tone's level per ear) against the trace in steps of three frames, at the
    offset where the tone's loudness best matches voice_scene's volume."""
    res = {'offset_s': 0.0, 'r_volume': 0.0, 'r_pan': 0.0, 'volume_sd': 0.0, 'pan_sd': 0.0, 'n_pan': 0}
    if not rate or len(ears) != 2 or not trace.exists():
        return res
    rows = [l.split(',') for l in trace.read_text().splitlines()[1:]]
    rows = [r for r in rows if len(r) == 10]
    vol = [float(r[7]) for r in rows]
    pan = [float(r[8]) for r in rows]
    v3 = [sum(vol[i:i + 3]) / 3 for i in range(0, len(vol) - 2, 3)]
    p3 = [sum(pan[i:i + 3]) / 3 for i in range(0, len(pan) - 2, 3)]
    step = rate // 20
    amp, bal = [], []
    for start in range(0, len(ears[0]) - step, step):
        l = goertzel(ears[0][start:start + step], rate, 440)
        r = goertzel(ears[1][start:start + step], rate, 440)
        amp.append(math.hypot(l, r))
        bal.append((r - l) / (r + l) if r + l > 1e-6 else 0.0)
    best = (-2.0, 0)
    for k in range(0, max(1, len(amp) - len(v3) // 2)):
        n = min(len(v3), len(amp) - k)
        if n < 40:
            break
        c = corr(amp[k:k + n], v3[:n])
        if c > best[0]:
            best = (c, k)
    c, k = best
    n = min(len(v3), len(amp) - k)
    pairs = [(bal[k + i], p3[i]) for i in range(n) if v3[i] > 0.05 and amp[k + i] > 0]
    res.update(offset_s=k * 0.05, r_volume=c, volume_sd=sd(v3[:n]), pan_sd=sd([p for _, p in pairs]), n_pan=len(pairs),
               r_pan=corr([b for b, _ in pairs], [p for _, p in pairs]))
    return res


def voice_log(path):
    try:
        text = open(path, errors="replace").read()
    except OSError:
        text = ""
    ends = re.findall(r"voice: session off \((\d+) frames sent, (\d+) received\)", text)
    return {"session_on": "voice: session on" in text, "mic_open": "voice: microphone open" in text,
            "sent": sum(int(e[0]) for e in ends), "received": sum(int(e[1]) for e in ends)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", type=Path, default=ROOT / "build-avx2/port/Release")
    ap.add_argument("--off", type=int, default=0, choices=[0, 1, 2], help="this player keeps voice chat off")
    ap.add_argument("--slippi", action="store_true", help="no MELEE_TEST_VOICE_PEER: the pairing stays a Slippi one")
    ap.add_argument("--range", type=int, default=0, help="voice_range for both (0: the default)")
    ap.add_argument("--frames", type=int, default=6000)
    ap.add_argument("--out", default="reports/voice-pair")
    ap.add_argument("--compare-only", action="store_true")
    args = ap.parse_args()
    out = (ROOT / args.out).resolve()
    exe = (args.bin / "melee_source.exe").resolve()
    if not args.compare_only:
        if not exe.is_file():
            sys.exit(f"missing {exe}")
        out.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ)
        scripts = []
        for i in range(2):
            d = out / f"p{i + 1}"
            d.mkdir(parents=True, exist_ok=True)
            for old in (d / "heard.wav", d / "voice.csv"):
                old.unlink(missing_ok=True)
            s = out / f"bot{i}.txt"
            s.write_text(bot(i))
            scripts.append(str(s))
            settings = out / f"settings{i + 1}.ini"
            lines = "startup 0\nvolume 0\nslippi_spectator 0\n"
            if args.off != i + 1:
                lines += "voice_enabled 1\n"
            if args.range:
                lines += f"voice_range {args.range}\n"
            settings.write_text(lines)
            slot = [] if args.slippi else ["MELEE_TEST_VOICE_PEER=1"]
            slot.append(f"MELEE_TEST_VOICE_TRACE={(d / 'voice.csv').as_posix()}")
            if i == 0:
                slot += ["MELEE_TEST_VOICE_TONE=440", "MELEE_TEST_VOICE_TALK=1"]
            else:
                slot += ["MELEE_TEST_VOICE_TONE=880"]   # a microphone of its own that is never pushed
                slot += [f"MELEE_AUDIO_DEVICE_DUMP={(d / 'heard.wav').as_posix()}", "MELEE_AUDIO_DUMP_VOLUME=1"]
            env[f"QUAD_SLOT{i}_ENV"] = " ".join(slot + ["MELEE_TEST_ARENA_AUTOLOCK=1"])
            env[f"QUAD_SLOT{i}_EXTRA"] = f"--settings-path {settings.as_posix()} --load-settings"
        cmd = [sys.executable, str(ROOT / "tools/online_quad.py"), "--players", "2", "--engines", f"{exe},{exe}",
               "--scripts", ",".join(scripts), "--frames", str(args.frames), "--out", str(out),
               "--timeout", str(args.frames / 50 + 120)]
        print(" ".join(cmd), flush=True)
        subprocess.run(cmd, cwd=ROOT, env=env)

    problems = []
    logs = [parse(out / f"p{i + 1}" / "log.txt") for i in range(2)]
    voices = [voice_log(out / f"p{i + 1}" / "log.txt") for i in range(2)]
    for i, (r, v) in enumerate(zip(logs, voices)):
        games = ", ".join(f"game {k + 1}: {g['compared']} compared {g['mismatched']} mismatched" for k, g in enumerate(r["games"]))
        print(f"P{i + 1} connections {r['connected']} games {r['starts']} ({games})  voice {v}")
        if r["crash"]:
            problems.append(f"P{i + 1} crashed: {r['crash']}")
        if r["desync"]:
            problems.append(f"P{i + 1} desync: {r['desync'][0]}")
        if r["starts"] < 1 or not r["games"] or r["games"][0]["compared"] == 0 or r["games"][0]["mismatched"]:
            problems.append(f"P{i + 1}: no clean game ({games or 'none started'})")
    if args.off or args.slippi:
        for i, v in enumerate(voices):
            if v["session_on"] or v["sent"] or v["received"]:
                problems.append(f"P{i + 1} had voice: {v}")
    else:
        for i, v in enumerate(voices):
            if not v["session_on"]:
                problems.append(f"P{i + 1} voice session never started")
        if voices[0]["sent"] < 100:
            problems.append(f"P1 sent {voices[0]['sent']} frames")
        if voices[1]["received"] < 100:
            problems.append(f"P2 received {voices[1]['received']} frames")
        if voices[1]["sent"] or voices[0]["received"]:
            problems.append(f"P2 never pushed to talk but sent {voices[1]['sent']} frames")
        rate, ears = read_float_wav(out / "p2" / "heard.wav")
        tone = side = 0.0
        aligned = align(rate, ears, out / "p2" / "voice.csv")
        if rate and len(ears) == 2:
            chunk = rate // 10
            left = right = other = 0.0
            for start in range(0, len(ears[0]) - chunk, chunk * 3):   # every third 100 ms: plenty, and quick
                l, r = ears[0][start:start + chunk], ears[1][start:start + chunk]
                left += goertzel(l, rate, 440)
                right += goertzel(r, rate, 440)
                other += goertzel(l, rate, 610) + goertzel(r, rate, 610)
            tone = (left + right) / max(other, 1e-9)
            side = (right - left) / max(left + right, 1e-9)
        weighted = total = 0.0
        rows = 0
        trace = out / "p2" / "voice.csv"
        if trace.exists():
            for line in trace.read_text().splitlines()[1:]:
                f = line.split(",")
                if len(f) == 10:
                    rows += 1
                    if f[9] == "1":
                        weighted += float(f[7]) * float(f[8])
                        total += float(f[7])
        placed = weighted / total if total else 0.0
        print(f"P2 heard: tone {tone:.1f}x the neighbour band, balance {side:+.3f} (right positive); "
              f"placed {placed:+.3f} over {rows} traced frames (volume sum {total:.0f})")
        if tone < 5:
            problems.append(f"the tone is not in P2's recording ({tone:.2f}x)")
        if rows == 0:
            problems.append("P2 traced no positions")
        if abs(placed) >= 0.05 and (side > 0) != (placed > 0):
            problems.append(f"heard on the other side from where it was placed ({side:+.3f} vs {placed:+.3f})")
        print(f"P2 lined up: offset {aligned['offset_s']:+.2f} s, loudness vs volume r={aligned['r_volume']:.3f} "
              f"(volume spread {aligned['volume_sd']:.3f}), balance vs pan r={aligned['r_pan']:.3f} "
              f"(pan spread {aligned['pan_sd']:.3f}, {aligned['n_pan']} moments)")
        if aligned['volume_sd'] > 0.05 and aligned['r_volume'] < 0.8:
            problems.append(f"loudness does not follow distance (r={aligned['r_volume']:.3f})")
        if aligned['pan_sd'] > 0.05 and aligned['n_pan'] > 20 and aligned['r_pan'] < 0.8:
            problems.append(f"left/right does not follow the fighters (r={aligned['r_pan']:.3f})")
    for p in problems:
        print("  -", p)
    print("\nPASS" if not problems else "\nFAIL")
    return 0 if not problems else 1


if __name__ == "__main__":
    sys.exit(main())
