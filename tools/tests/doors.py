#!/usr/bin/env python3
"""Checks the doors between dungeon rooms with zoom out on: Link walks through 14 dungeons at random.

usage: tools/tests/doors.py GAME_FOLDER [RUNNER]

A door between two rooms that can show each other must not scroll: the view does not jump there,
and Link has control again within a second. Everywhere else the view glides, so it never moves
more than kGlide pixels a frame past Link's own move.
"""
import random, re, sys, tempfile
from collections import defaultdict
from common import in_parallel, modern_config, play

ENTRANCES = '3 4 8 9 C 24 25 26 27 29 2B 2D 34 37'.split()
LOOK = re.compile(r'^frame (\d+): module (\d+)\.(\d+) room (\w+) link (\d+),(\d+) .* at (-?\d+),(-?\d+)$', re.M)
SEAMLESS = 27          # the submodule of a door with no scroll
CLOSING = 5            # the submodule of shutter doors that close behind Link
kGlide = 8             # pixels a frame, the limit in Zoom_RoomView (src/modern.c)
kDoorSlide = 4         # its limit in a doorway
kWait = 60             # frames without control at a door


def walk(config, entrance, script):
    # Into the dungeon, with 9 keys, all maps and compasses and the lamp; full health now and then.
    pokes = ['10:10E:' + entrance, '10:10:6', '10:11:0', '200:F36F:9', '200:F366:FF', '200:F367:FF', '200:F34A:1']
    pokes += ['%d:F36D:A0' % f for f in range(150, 5600, 360)]
    out = play(config, 2, script, '--trace', '1', *(x for p in pokes for x in ('--poke', p)))
    return entrance, script, [(m[4], *(int(m[i]) for i in (1, 2, 3, 5, 6, 7, 8))) for m in LOOK.finditer(out)]


random.seed(1)
MOVES = ['UP', 'DOWN', 'LEFT', 'RIGHT'] * 3 + ['UP+LEFT', 'UP+RIGHT', 'DOWN+LEFT', 'DOWN+RIGHT']
with tempfile.TemporaryDirectory() as tmp:
    config = tmp + '/modern.ini'
    modern_config(config)
    jobs = [(config, entrance, ','.join(['10:,120:,200:UP'] + ['%d:%s' % (random.choice([20, 40, 70, 120, 200]), random.choice(MOVES)) for _ in range(60)]))
            for entrance in ENTRANCES for _ in range(4)]
    walks = in_parallel(walk, jobs)

def slide(a, b):  # how far the view moved past Link's move, in the frames a and b
    return max(abs(b[6 + k] - a[6 + k]) - abs(b[4 + k] - a[4 + k]) for k in (0, 1))


doors, frames, fails = defaultdict(list), 0, []
for entrance, script, look in walks:
    frames += len(look)
    limit = [kGlide] * len(look)
    for i in range(1, len(look)):
        if look[i][2:4] != (7, SEAMLESS) or look[i - 1][2:4] != (7, 0):
            continue
        end = i
        while end < len(look) and look[end][3] in (SEAMLESS, CLOSING):
            end += 1
        for q in range(max(i - 3, 0), min(end + 45, len(look))):
            limit[q] = kDoorSlide
        door = '%s, room %s to %s' % (entrance, look[i - 1][0], look[min(end, len(look) - 1)][0])
        doors[door].append(end - i)
        if end - i > kWait:
            fails.append('no control for %d frames at entrance %s, frame %d, script %s' % (end - i, door, look[i][1], script))
    for i in range(1, len(look)):
        # Only while Link walks: a menu, a fall or stairs may place the view anew.
        if look[i - 1][2] == look[i][2] == 7 and {look[i - 1][3], look[i][3]} <= {0, SEAMLESS, CLOSING} and slide(look[i - 1], look[i]) > limit[i]:
            fails.append('the view jumps %d px: entrance %s, room %s, frame %d, script %s' % (slide(look[i - 1], look[i]), entrance, look[i][0], look[i][1], script))
for door, waits in sorted(doors.items()):
    print('entrance %s: %d times, no control for %d frames at most' % (door, len(waits), max(waits)))
if len(doors) < 5:
    fails.append('Link found only %d doors: the walks tested too little' % len(doors))
for text in fails[:20]:
    print('FAIL', text)
print('%d walks, %d frames, %d doors, %d failed' % (len(walks), frames, len(doors), len(fails)))
sys.exit(bool(fails))
