#!/usr/bin/env python3
"""Checks that no controller rumble goes on after its cause has ended.

usage: tools/tests/rumble.py GAME_FOLDER [RUNNER]

GAME_FOLDER is a scratch copy of the game folder: zelda3.ini, zelda3_assets.dat and saves/ref
(the game can write saves there). RUNNER is the headless runner (tools/headless.sh builds it).
It takes under a minute.

Each staged case starts a shake or a pulse, ends its cause at a known frame, and then allows no
more pulses. A case with no pulse before that frame fails too, because it tested nothing. The
random play has no known end, so there no rumble may last longer than kLongest seconds.
"""
import os, random, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

kLongest = 5  # seconds; the Quake medallion shakes for 2.5
FOLDER = os.path.abspath(sys.argv[1])
RUNNER = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else os.path.dirname(__file__) + '/../headless_zelda3')
VIBRATION = re.compile(r'^vibration (\d+): low \w+ high \w+ (\d+) ms', re.M)

# Pokes (see tools/headless.c), in hex. Entrance 8 is a dungeon with room for a fight.
ENTER = '10:10E:8 10:10:6 10:11:0'
CATFISH = ENTER + ' 215:D80:1 215:DF0:B0'  # it shakes the ground from about frame 215 to 390
LAST_ARMOS = ENTER + ' 230:FF8:1 ' + ' '.join('231:DD%d:0' % k for k in range(1, 6))

NO_FAIRY = ''.join(' 200:F35%s:2' % b for b in 'CDEF')  # empty bottles: a fairy would bring Link back to the fight

def fall(room):  # into a room with a moving wall that has not moved yet; it starts at frame 500
    flags = 0xF000 + 2 * room
    return ENTER + ' 5:%X:0 5:%X:0 150:A2:%X 150:A0:%X 150:11:7 150:B0:0 500:642:1' % (flags, flags + 1, room, room)


def cases():
    # name, save, options, pokes, the frame of the end, frames to play
    for cut in (250, 270, 290, 305):
        yield 'catfish gone in its shake', 2, '--spawn 200:C0:1', CATFISH + ' %d:DD0:0' % cut, cut, 1200
        yield 'menu opened in a shake', 2, '--spawn 200:C0:1 --script %d:,3:START,90:,3:START' % cut, CATFISH, 520, 1200
    for cut in range(700, 900, 37):  # at different places in the stomp
        yield 'last Armos Knight gone at its stomp', 2, '--spawn 200:53:6', LAST_ARMOS + ' %d:DD0:0' % cut, cut, 1500
        yield 'Link dies under the last Armos Knight', 2, '--spawn 200:53:6', LAST_ARMOS + NO_FAIRY + ' %d:F36D:4 %d:373:8' % (cut, cut), cut, 1500
    for entrance, end in ((1, 260), (2, 120), (3, 660), (4, 640), (5, 690)):
        yield 'palace entrance %d opens' % entrance, 8, '', '60:4C6:%X 60:B0:0 60:C8:0 60:C9:0' % entrance, end, 1500
    for room, end in ((0x1B, 1540), (0x43, 1070), (0x97, 1540)):
        yield 'moving wall in room %02X' % room, 2, '', fall(room), end, 2400
    yield 'the gem, and its chest taken', 0, '', '1:F300:40 600:403:1', 600, 1200


def play(config, save, options, pokes, frames):
    args = [RUNNER, '--dir', FOLDER, '--config', config, '--ref', str(save), '--frames', str(frames), '--vibration']
    args += options.split() + ([] if '--script' in options else ['--script', '10:'])
    for p in pokes.split():
        args += ['--poke', p]
    r = subprocess.run(args, capture_output=True, text=True, errors='replace', timeout=120)
    if r.returncode:
        sys.exit('the runner failed: %s\n%s' % (' '.join(args), r.stderr))
    # Each pulse as its first frame and the frame after its last.
    return [(int(m[1]), int(m[1]) + int(m[2]) * 60 / 1000) for m in VIBRATION.finditer(r.stdout)]


def staged(config, case):
    name, save, options, pokes, end, frames = case
    pulses = play(config, save, options, pokes, frames)
    late = [f for f, _ in pulses if f > end + 1]
    before = len(pulses) - len(late)
    return not late and before > 0, '%-38s %3d pulses, then %d after frame %d' % (name, before, len(late), end)


def key_off(folder_ini):
    pulses = play(folder_ini, 0, '', '1:F300:40', 600)
    return not pulses, '%-38s %3d pulses' % ('the gem, ControllerVibration off', len(pulses))


def random_play(config, seed):
    rnd, frames, steps, n = random.Random(seed), 4000, ['20:'], 20
    while n < frames:
        count = rnd.choice([2, 4, 8, 20, 40, 90])
        keys = [rnd.choice(['UP', 'DOWN', 'LEFT', 'RIGHT', 'UP+LEFT', 'DOWN+RIGHT', '']),
                rnd.choice(['', '', '', 'B', 'B', 'A', 'Y', 'Y', 'X', 'L', 'R', 'START', 'SELECT'])]
        steps.append('%d:%s' % (count, '+'.join(k for k in keys if k)))
        n += count
    # All the items that make a pulse, then health, magic and another item now and then.
    pokes = '5:F340:4 5:F341:2 5:F343:32 5:F347:1 5:F348:1 5:F349:1 5:F34B:1 5:F354:2 5:F355:1 5:F359:3'
    for f in range(30, frames, 300):
        pokes += ' %d:F36D:A0 %d:F36E:80 %d:202:%X' % (f, f, f, rnd.choice([1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12]))
    longest = start = end = 0
    for a, b in play(config, seed % 13, '--script ' + ','.join(steps), pokes, frames):
        if a > end + 12:  # a gap that a hand feels
            start = a
        end = max(end, b)
        longest = max(longest, (end - start) / 60)
    return longest <= kLongest, 'random play, save %2d %16s the longest rumble is %.1f s' % (seed % 13, '', longest)


with tempfile.TemporaryDirectory() as tmp:
    config = tmp + '/rumble.ini'
    with open(FOLDER + '/zelda3.ini', newline='') as f:
        text = f.read().replace('SecretDetector = 0', 'SecretDetector = 1')
    for path, value in ((config, '1'), (config + '.off', '0')):
        with open(path, 'w', newline='') as f:
            f.write(re.sub(r'(?m)^(ControllerVibration) = \d', r'\1 = ' + value, text))
    with ThreadPoolExecutor(4) as pool:
        jobs = [pool.submit(staged, config, c) for c in cases()] + [pool.submit(key_off, config + '.off')] + [pool.submit(random_play, config, s) for s in range(26)]
        results = [j.result() for j in jobs]
for ok, text in results:
    print('ok  ' if ok else 'FAIL', text)
bad = sum(not ok for ok, _ in results)
print('%d checks, %d failed' % (len(results), bad))
sys.exit(bad != 0)
