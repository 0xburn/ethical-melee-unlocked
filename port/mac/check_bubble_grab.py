"""Check Sheik's boost grab with the packaged Mac game and isolated local inputs.

Supply MELEE_GAME_LIBRARY and MELEE_CHECK_DISC as for check_full.py.
"""
import csv
import json
import resource
import struct
import sys

sys.dont_write_bytecode = True
import check_full as check


def play(boost):
    name = 'bubble-boost' if boost else 'bubble-dash'
    work, env, args = check.isolation('reach-' + name)
    args[args.index('--headless')] = '--hidden'
    env.update(MELEE_AGENT_COPY='1', MELEE_SYNC_SHADERS='1', MELEE_TEST_SURFACE='1',
               MELEE_REACH_TRACE='1', MELEE_TEST_CSS_CHAR='19,2', MELEE_TEST_VS_STAGE='32',
               MELEE_TEST_SHOT=str(work) + ':348,349,350,351,352,353,359,360,361,362,365')
    (work / 'settings.ini').write_text(
        'reach_ports 1\nreach_attacks 2\nreach_mode 0\nreach_legend 1\nredesigned_ui 0\n')
    # Same Z press in both trials. After 44 run ticks, either start dash
    # attack and cancel on its third tick or spend those ticks running.
    (work / 'script.txt').write_text('1\n@matchrt\n180 sx=80\n' +
                                     ('224 sx=80 A\n' if boost else '') +
                                     '227 sx=80 Z\n228\n')
    args += ['--load-settings', '--pc-settings', '--no-music', '--window', '1280x720',
             '--true-widescreen=16:9', '--scale', '2', '--threaded-renderer',
             '--bubble-theory', '--bubble-frames', '12', '--time-base', '0',
             '--rng-seed', '0x12345678', '--state-digest', str(work / 'digest.csv'),
             '--frames', '427', '--script', str(work / 'script.txt'), '--match', '32:19:2']
    if check.checked_run(args, work, env):
        raise SystemExit(f'Game failed. See {work / "console.log"}')
    with (work / 'digest.csv').open(newline='') as src:
        rows = list(csv.DictReader(src))

    def action(row, port=0):
        return int(row[f'p{port}_action'], 16)

    def pos(row, port=0):
        return struct.unpack('>f', bytes.fromhex(row[f'p{port}_pos_x']))[0]

    z = next(i for i, row in enumerate(rows) if action(row) == 214)
    before = rows[z - 4]
    gap = pos(before, 1) - pos(before)
    sequence = [action(row) for row in rows[z - 3:z]]
    caught = [i - z for i, row in enumerate(rows)
              if action(row) == 215 and action(row, 1) == 226]
    if (action(before) != 21 or abs(gap - 42.6) > .001 or
            sequence != ([50] if boost else [21]) * 3 or
            (caught[0] if caught else None) != (8 if boost else None)):
        raise SystemExit(f'Unexpected inputs or grab in {work}')
    # The first dash attack appears at present 349. Both trials are still
    # in the exact same run animation in the previous displayed frame.
    shot = work / 'present-348.ppm'
    pixels = shot.read_bytes().split(b'\n', 3)[3]
    key, game = pixels[:3 * 1280 * 64], pixels[3 * 1280 * 64:]
    if key.count(bytes.fromhex('be91ff')) < 8 or game.count(bytes.fromhex('ff7998')) < 50:
        raise SystemExit(f'Missing grab forecast in {shot}')
    print(json.dumps(dict(test=name, gap=round(gap, 3), grab_frame=z + 1,
                          caught_at_tick=caught[0] if caught else None, forecast=str(shot))))
    return z, before, game


def main():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    dash = play(False)
    boost = play(True)
    if dash != boost:
        raise SystemExit('The two trials should have identical state and forecast before the input')


if __name__ == '__main__':
    main()
