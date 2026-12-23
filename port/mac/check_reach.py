"""Exercise the packaged Bubble Theory overlay with private, muted game profiles.

Supply the same MELEE_GAME_LIBRARY and MELEE_CHECK_DISC as check_full.py.
--loopback also runs two peers on this Mac. No accounts or remote opponents.
"""
import argparse
import concurrent.futures
import csv
import json
import re
import resource
import socket
import statistics
import sys

sys.dont_write_bytecode = True
import check_full as check


PORT_COLORS = ('ff7998', '62b5ff')
GRAB_COLOR = 'be91ff'


def check_fields(off, on):
    """Count the solid center pixels of each antialiased contour below the key."""
    ports = [bytes.fromhex(rgb) for rgb in PORT_COLORS]
    pictures = [0, 0]
    for shot in sorted(on.parent.glob('present-*.ppm')):
        image, reference = [path.read_bytes().split(b'\n', 3)[3]
                            for path in (shot, off.parent / shot.name)]
        if len(image) != len(reference):
            raise SystemExit(f'Picture sizes differ for {shot.name}')
        for p, color in enumerate(ports):
            start = 3 * 1280 * 64
            pictures[p] += image.count(color, start) - reference.count(color, start) >= 40
    print(json.dumps(dict(bubble_pictures=pictures)), flush=True)
    # Fighters may have no attacks in range during hitstun or an animation.
    if min(pictures) < 2:
        raise SystemExit('Missing Bubble Theory range for a player in the local match')


def reach_counts(work):
    """Compare first display with completed work on the next picture, by port."""
    rows = [tuple(map(int, match)) for match in re.findall(
        r'reach-check (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)',
        (work / 'console.log').read_text(errors='replace'))]
    if not rows:
        raise SystemExit(f'No range diagnostics in {work}')
    counts = {}
    for i in range(8):
        bit = 1 << i
        count = dict(checked=0, expected=0, missing=0, fallback=0, extra=0, unresolved=0)
        for _, _, active, _, fallback, shown, done, expected in rows:
            if not active & bit:
                continue
            count['fallback'] += bool(fallback & bit)
            if not done & bit:
                count['unresolved'] += 1
                continue
            count['checked'] += 1
            count['expected'] += bool(expected & bit)
            count['missing'] += bool(expected & ~shown & bit)
            count['extra'] += bool(shown & ~expected & bit)
        if count['checked'] or count['unresolved']:
            label = f'P{i % 4 + 1}' + (' partner' if i >= 4 else '')
            counts[label] = count
    return counts


def exercise(name, enabled, options, peers=(), index=0):
    work, env, args = check.isolation('reach-' + name)
    args[args.index('--headless')] = '--hidden'
    args += ['--load-settings', '--pc-settings', '--no-music', '--window', '1280x720',
             '--true-widescreen=16:9', '--scale', '2', '--threaded-renderer',
             '--time-base', '0', '--rng-seed', '0x12345678',
             '--state-digest', str(work / 'digest.csv'), '--frames', '1050']
    # Exercise public switches against opposite saved preferences. The old
    # color mode must be ignored, even when it is present in a saved file.
    args += ['--bubble-theory' if enabled else '--no-bubble-theory',
             '--bubble-frames', str(options.frames_ahead)]
    (work / 'settings.ini').write_text(
        f'reach_enabled {int(not enabled)}\nreach_legend 1\nreach_mode 0\n'
        'reach_ports 15\nreach_attacks 3\nreach_opacity 100\nredesigned_ui 0\n')
    env.update(MELEE_AGENT_COPY='1', MELEE_SYNC_SHADERS='1',
               MELEE_SIM_TIMES=str(work / 'frame-times.csv'),
               MELEE_TEST_SHOT=str(work) + ':300,400,500,600,700,800,900')
    if enabled and options.trace:
        env['MELEE_REACH_TRACE'] = '1'
    if peers:
        env.update(MELEE_NET_LAG_MS='45', MELEE_NET_JITTER_MS='12')
        args += ['--online-test', 'direct', '--local-peer',
                 f'{index}:{peers[index]}:127.0.0.1:{peers[1-index]}', '--test-stage', '31',
                 '--script', str(check.ROOT / 'port/scripts/early_inputs_bot.txt')]
    else:
        args += ['--match', '31:2/c9:9/c9']
    if check.checked_run(args, work, env):
        raise SystemExit(f'Game failed. See {work / "console.log"}')

    # Check GPU output, independent of the host-side preferences.
    swatches = [bytes.fromhex(rgb) for rgb in (*PORT_COLORS, GRAB_COLOR)]
    shots = sorted(work.glob('present-*.ppm'))
    legends = 0
    for shot in shots:
        pixels = shot.read_bytes().split(b'\n', 3)[3][:3 * 1280 * 64]
        legends += all(pixels.count(color) >= 8 for color in swatches)
    if not shots or bool(legends) != enabled:
        raise SystemExit(f'Unexpected legend count {legends}/{len(shots)} in {work}')

    with (work / 'frame-times.csv').open(newline='') as src:
        sim = [float(row['sim_ms']) for row in csv.DictReader(src)
               if int(row['match_frame']) > 100]
    if len(sim) < 100:
        raise SystemExit(f'Too few match frames in {work}')
    result = dict(name=name, legends=legends, pictures=len(shots), sim_frames=len(sim),
                  sim_p95_ms=round(statistics.quantiles(sim, n=20)[18], 3))
    if enabled and options.trace:
        result['ranges'] = reach_counts(work)
    if peers:
        log = (work / 'host.log').read_text(errors='replace')
        counts = re.findall(r'\((\d+) compared, (\d+) mismatched\)', log)
        result['comparisons'] = max((int(n) for n, _ in counts), default=0)
        result['rollbacks'] = max(map(int, re.findall(r'rollbacks (\d+)', log)), default=0)
        if (result['comparisons'] < 100 or any(int(m) for _, m in counts) or
                not result['rollbacks'] or re.search(r'\bdesyncs [1-9]', log)):
            raise SystemExit(f'Check peer synchronization in {work / "host.log"}')
    print(json.dumps(result), flush=True)
    return work / 'digest.csv'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--loopback', action='store_true')
    parser.add_argument('--trace', action='store_true',
                        help='Compare ranges at first presentation with completed predictions.')
    parser.add_argument('--frames-ahead', type=int, choices=range(1, 31), default=11)
    args = parser.parse_args()
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    off = exercise('off', False, args)
    on = exercise('on', True, args)
    result = check.compare(off, on)
    print(json.dumps(result, indent=2), flush=True)
    if not result['passed']:
        return 1
    check_fields(off, on)
    if args.loopback:
        with socket.socket(type=socket.SOCK_DGRAM) as a, socket.socket(type=socket.SOCK_DGRAM) as b:
            a.bind(('127.0.0.1', 0))
            b.bind(('127.0.0.1', 0))
            peers = [a.getsockname()[1], b.getsockname()[1]]
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
            list(pool.map(lambda i: exercise(f'peer-{i}', i == 0, args, peers, i), range(2)))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
