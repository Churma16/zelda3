#!/usr/bin/env python3
"""Checks the seamless overworld: Link walks from area to area at random, with zoom out and without.

usage: tools/tests/seamless.py GAME_FOLDER [RUNNER]

Between two open areas nothing may stop or jump: Link keeps control, he and the camera move as in
any other frame, and the picture goes on as if there were no border. Only the borders in closed()
keep the game's own scroll. On every frame each ground tile on the screen must be the area's tile.
The walls are off (--cheat E), so the walks reach borders that Link can't reach on foot.
"""
import operator, random, re, sys, tempfile
from collections import Counter
from common import in_parallel, modern_config, picture, play, weather

SAVES = (2, 3, 4, 6, 7, 8, 9, 10, 11)
LOOK = re.compile(r'^frame (\d+): module (\d+)\.(\d+) area (\w+) link (\d+),(\d+) cam (-?\d+),(-?\d+)', re.M)
kSettle = 90      # frames: a save can start with the camera past the limit of the bigger view
kMove = 6         # pixels a frame, for Link and for the camera
kPictures = 8     # crossings of a walk whose pictures are compared
kSame = 0.88      # the part of the picture that must go on at a crossing; the clouds move by themselves
FOUND = [(11, '90:,200:LEFT,180:RIGHT')]  # save and script: once the edge of the picture was wrong as a scroll began
SWAMP = (0x3b, 0x7b)  # its water comes back when Link does, as in the original game


def closed(a, b):  # other weather, the two forests with a canopy, and the Pyramid
    # East of 05 and 45 lie two areas, and one of them has other weather: the whole side is closed.
    return weather(a) != weather(b) or bool({a, b} & {0, 0x40, 0x5b}) or (a, b) in ((5, 7), (0x45, 0x47))


def options(script):
    pokes = [x for f in range(30, 2400, 120) for x in ('--poke', '%d:F36D:A0' % f)]  # full health
    return [script, '--cheat', 'E'] + pokes


def at_the_worlds_edge(x, y):
    return min(x, y) < 16 or max(x, y) > 4096 - 48


def same(a, b, dx, dy):  # the part of picture b that shows what a shows, for a camera that moved dx, dy
    (w, h, pa), (_, _, pb) = a, b
    n = equal = 0
    for y in range(max(0, -dy), min(h, h - dy)):
        x0, x1 = max(0, -dx), min(w, w - dx)
        equal += sum(map(operator.eq, pa[(y + dy) * w + x0 + dx:(y + dy) * w + x1 + dx], pb[y * w + x0:y * w + x1]))
        n += x1 - x0
    return equal / n


def walk(config, zoom, save, script):
    out = play(config, save, *options(script), '--trace', '1', '--check-tiles')
    look = [(int(m[1]), int(m[2]), int(m[3]), int(m[4], 16), *(int(m[i]) for i in (5, 6, 7, 8))) for m in LOOK.finditer(out)][kSettle:]
    name = 'zoom %s, save %d, script %s' % (zoom, save, script)
    fails, walked, scrolled = [], [], 0
    for i, (a, b) in enumerate(zip(look, look[1:])):
        if a[1:3] != (9, 0):
            continue
        # The walk ends where no way leads on foot. The game has no place past the world's edge, and
        # it changes the main colors of the mountains and the mire only on its own ways to them.
        if at_the_worlds_edge(*a[4:6]) or weather(a[3]) != weather(b[3]):
            if b[1:3] == (9, 0) and a[3] != b[3]:
                fails.append('no scroll at the closed border %02x to %02x, frame %d, %s' % (a[3], b[3], b[0], name))
            look = look[:i + 1]
            break
        if b[1:3] == (9, 0):
            if max(abs(b[k] - a[k]) for k in (4, 5, 6, 7)) > kMove:
                fails.append('a jump from %s to %s in frame %d, %s' % (a[3:], b[3:], b[0], name))
            if a[3] != b[3]:
                walked.append((a, b))
                if closed(a[3], b[3]):
                    fails.append('no scroll at the closed border %02x to %02x, frame %d, %s' % (a[3], b[3], b[0], name))
        elif a[3] != b[3] and b[1] == 9:
            scrolled += 1
            if not closed(a[3], b[3]):
                fails.append('a scroll at the open border %02x to %02x, frame %d, %s' % (a[3], b[3], b[0], name))
    last = look[-1][0]
    wrong = [int(f) for f in re.findall(r'(?m)^frame (\d+): \d+ wrong tiles', out) if kSettle < int(f) <= last]
    if wrong:
        fails.append('wrong tiles in %d frames from frame %d, %s' % (len(wrong), wrong[0], name))
    with tempfile.TemporaryDirectory() as tmp:
        shots = [f for a, b in walked[:kPictures] for f in (a[0], b[0])]
        if shots:
            play(config, save, *options(script), *(x for f in shots for x in ('--shot', '%d:%s/%d.bmp' % (f, tmp, f))))
        for a, b in walked[:kPictures]:
            part = same(picture('%s/%d.bmp' % (tmp, a[0])), picture('%s/%d.bmp' % (tmp, b[0])), b[6] - a[6], b[7] - a[7])
            if part < kSame and b[3] not in SWAMP:
                fails.append('only %d%% of the picture goes on at %02x to %02x, frame %d, %s' % (part * 100, a[3], b[3], b[0], name))
    return fails, Counter((a[3], b[3]) for a, b in walked), scrolled, len(look)


random.seed(1)
with tempfile.TemporaryDirectory() as tmp:
    configs = {'150': tmp + '/zoom.ini', '100': tmp + '/plain.ini'}
    modern_config(configs['150'])
    with open(configs['150'], newline='') as f, open(configs['100'], 'w', newline='') as g:
        g.write(f.read().replace('ZoomOut = 150', 'ZoomOut = 100'))
    jobs = [(config, zoom, save, ','.join(['%d:' % kSettle] + ['%d:%s' % (random.choice([60, 120, 200, 300]), random.choice(['UP', 'DOWN', 'LEFT', 'RIGHT'])) for _ in range(12)]))
            for zoom, config in configs.items() for save in SAVES for _ in range(8 if zoom == '150' else 6)]
    jobs += [(config, zoom, *found) for zoom, config in configs.items() for found in FOUND]
    walks = in_parallel(walk, jobs)
fails, borders, scrolled, frames = [], Counter(), 0, 0
for f, w, s, n in walks:
    fails += f
    borders += w
    scrolled += s
    frames += n
if len(borders) < 20 or scrolled < 10:
    fails.append('Link crossed only %d open and %d closed borders: the walks tested too little' % (len(borders), scrolled))
for text in fails[:20]:
    print('FAIL', text)
print('%d walks, %d frames, %d crossings of %d open borders, %d scrolls at closed ones, %d failed' % (len(walks), frames, sum(borders.values()), len(borders), scrolled, len(fails)))
sys.exit(bool(fails))
