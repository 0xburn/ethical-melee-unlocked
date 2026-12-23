"""Check every playable fighter in isolated, muted matches on Final Destination.

Use the same packaged game, MELEE_GAME_LIBRARY and MELEE_CHECK_DISC as
check_reach.py. Each pair starts idle so the native attack options are known.
"""
import argparse
import concurrent.futures
import json
import re
import resource
import sys

sys.dont_write_bytecode = True
import check_full as check
from check_reach import PORT_COLORS, reach_counts


# The character select order differs from live fighter IDs. Both Ice Climbers
# share one selection. Zelda and Sheik swap their active fighter on down B.
KINDS = (2, 3, 1, 24, 4, 5, 6, 17, 0, 18, 16, 8, 9, 12, 10, 15, 13, 14,
         19, 7, 22, 20, 21, 26, 23, 25)


def exercise(first):
    second = first + 1
    work, env, args = check.isolation(f'reach-roster-{first:02d}-{second:02d}')
    args[args.index('--headless')] = '--hidden'
    env.update(MELEE_AGENT_COPY='1', MELEE_SYNC_SHADERS='1', MELEE_TEST_SURFACE='1',
               MELEE_REACH_TRACE='1', MELEE_TEST_CSS_CHAR=f'{first},{second}',
               MELEE_TEST_VS_STAGE='32', MELEE_TEST_SHOT=str(work) + ':270,290,310')
    (work / 'settings.ini').write_text(
        'reach_enabled 1\nreach_ports 15\nreach_attacks 3\n'
        'reach_legend 1\nreach_opacity 100\nredesigned_ui 0\n')
    commands = '1\n@matchrt\n'
    frames = 350
    if first == 18:
        commands += '210 sy=-80 B\n210 p=2 sy=-80 B\n211\n211 p=2\n'
        frames = 520
    (work / 'script.txt').write_text(commands)
    args += ['--load-settings', '--pc-settings', '--no-music', '--window', '1280x720',
             '--true-widescreen=16:9', '--scale', '2', '--threaded-renderer',
             '--bubble-theory', '--time-base', '0',
             '--rng-seed', '0x12345678', '--frames', str(frames),
             '--script', str(work / 'script.txt'), '--match', f'32:{first}:{second}']
    if check.checked_run(args, work, env):
        raise SystemExit(f'Game failed. See {work / "console.log"}')

    log = (work / 'console.log').read_text(errors='replace')
    seen = {}
    for slot, kind, jumps in re.findall(r'reach-fighter (\d+) (\d+) (\d+)', log):
        seen.setdefault(int(slot), {}).setdefault(int(kind), set()).add(int(jumps))
    expected = {0: [KINDS[first]], 1: [KINDS[second]]}
    if first == 14:
        expected[4] = [11]
    if first == 18:
        expected[0].append(7)
        expected[1].append(19)
    if {slot: list(kinds) for slot, kinds in seen.items()} != expected:
        raise SystemExit(f'Wrong active fighters in {work}: {seen}')
    counts = reach_counts(work)
    for slot, kinds in seen.items():
        for kind, jumps in kinds.items():
            if (6 if kind in (4, 15) else 2) not in jumps:
                raise SystemExit(f'Invalid jumps for fighter {kind} in {work}: {jumps}')
        label = f'P{slot % 4 + 1}' + (' partner' if slot >= 4 else '')
        stats = counts.get(label)
        if not stats or stats['expected'] - stats['missing'] < 10 or stats['extra']:
            raise SystemExit(f'Missing or stale forecast for {label} in {work}: {stats}')
    shots = [path.read_bytes().split(b'\n', 3)[3][3 * 1280 * 64:]
             for path in sorted(work.glob('present-*.ppm'))]
    for i, color in enumerate(PORT_COLORS):
        if not any(pixels.count(bytes.fromhex(color)) >= 40 for pixels in shots):
            raise SystemExit(f'P{i + 1} contour missing in {work}')
    print(json.dumps(dict(chars=[first, second], kinds=expected, ranges=counts)), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pair', type=int, choices=range(0, len(KINDS), 2),
                        help='Run only the pair starting with this character select ID.')
    args = parser.parse_args()
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    if args.pair is not None:
        exercise(args.pair)
    else:
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
            list(pool.map(exercise, range(0, len(KINDS), 2)))
        print('Verified 26 playable characters, both Climbers and both transformations.')


if __name__ == '__main__':
    main()
