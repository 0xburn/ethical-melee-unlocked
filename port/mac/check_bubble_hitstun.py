"""Check the first legal Rest and its projected position during hitstun.

Use the same MELEE_GAME_LIBRARY and MELEE_CHECK_DISC as check_reach.py.
"""
import csv
import json
import re
import resource
import struct
import sys

sys.dont_write_bytecode = True
import check_full as check
from check_reach import PORT_COLORS


def outline(work, picture):
    data = (work / f'present-{picture}.ppm').read_bytes().split(b'\n', 3)[3]
    color = bytes.fromhex(PORT_COLORS[0])
    return [divmod(m.start() // 3, 1280) for m in re.finditer(color, data)
            if m.start() >= 3 * 1280 * 64 and m.start() % 3 == 0]


def play(tick):
    work, env, args = check.isolation(f'reach-rest-{tick}')
    args[args.index('--headless')] = '--hidden'
    env.update(MELEE_AGENT_COPY='1', MELEE_SYNC_SHADERS='1', MELEE_TEST_SURFACE='1',
               MELEE_TEST_CSS_CHAR='15,20', MELEE_TEST_VS_STAGE='32',
               MELEE_TEST_SHOT=str(work) + ':428,429,438')
    (work / 'settings.ini').write_text(
        'reach_ports 1\nreach_attacks 1\nreach_legend 1\nredesigned_ui 0\n')
    # Falco runs up and forward smashes. Puff presses Down B for one tick
    # either immediately before hitstun ends or on the first actionable tick.
    (work / 'script.txt').write_text(
        '1\n@matchrt\n180 p=2 sx=-80\n238 p=2\n263 p=2 cx=-80\n264 p=2\n'
        f'{304 + tick} sy=-80 B\n{305 + tick}\n')
    args += ['--load-settings', '--pc-settings', '--no-music', '--window', '1280x720',
             '--true-widescreen=16:9', '--scale', '2', '--threaded-renderer',
             '--bubble-theory', '--bubble-frames', '9', '--time-base', '0',
             '--rng-seed', '0x12345678', '--state-digest', str(work / 'digest.csv'),
             '--frames', '477', '--script', str(work / 'script.txt'), '--match', '32:15:20']
    if check.checked_run(args, work, env):
        raise SystemExit(f'Game failed. See {work / "console.log"}')
    with (work / 'digest.csv').open(newline='') as src:
        rows = {int(row['frame']): row for row in csv.DictReader(src)}

    def value(frame, name):
        return struct.unpack('>f', bytes.fromhex(rows[frame]['p0_' + name]))[0]

    first = next((frame for frame, row in rows.items() if int(row['p0_action'], 16) == 372), None)
    if (int(rows[432]['p0_action'], 16) != 87 or value(432, 'anim_frame') != 24 or
            first != (441 if tick == 9 else None)):
        raise SystemExit(f'Unexpected Rest timing in {work}')
    if first and (abs(value(first, 'pos_x') + 97.005) > .001 or
                  abs(value(first, 'pos_y') - 6.695) > .001 or outline(work, 438)):
        raise SystemExit(f'Unexpected Rest position or recovery forecast in {work}')

    # Present 429 corresponds to digest row 432. This camera puts the first
    # contact at (428, 385). Omitting knockback moves the outline down and right.
    ring = outline(work, 429)
    if outline(work, 428) or len(ring) < 40:
        raise SystemExit(f'Unexpected forecast timing in {work}')
    y, x = [round(sum(axis) / len(ring), 1) for axis in zip(*ring)]
    if abs(x - 428) > 4 or abs(y - 385) > 4:
        raise SystemExit(f'Unexpected Rest forecast at ({x}, {y}) in {work}')
    print(json.dumps(dict(input_tick=tick, rest_frame=first, center=[x, y],
                          forecast=str(work / 'present-429.ppm'))), flush=True)


if __name__ == '__main__':
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    play(8)
    play(9)
