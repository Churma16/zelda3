#!/usr/bin/env python3
"""Checks the lock-on (keys LockOn and LockOnToggle): Link walks, fights and presses L at random.

usage: tools/tests/lockon.py GAME_FOLDER [RUNNER]

A lock starts only at a press of L. It takes an enemy in reach, the nearest one in front of Link
first, and never a person, a drop or a shot. It never goes from one enemy to another. Link faces the
enemy while he moves. The lock ends when L comes up (Hold) or at the next press (Toggle).
"""
import math, random, re, sys, tempfile
from collections import Counter
from common import in_parallel, modern_config, play

WATCH = '66e 2f 5d 3a 50 301 372 2e4'.split()  # the lock, Link's facing and state, and what keeps him from turning
FRAME = re.compile(r'(?m)^frame (\d+): module (\d+)\.(\d+) .*? link (\d+),(\d+) cam (-?\d+),(-?\d+) .*\n'
                   r'frame \d+: area \w+ cam \S+ sprites(.*?) \| overlords.*\nwatch \d+:' + ''.join(' %s=(\\w+)' % w for w in WATCH))
SPRITE = re.compile(r'(\d+):(\w+)@\w+\((\d+),(\d+)\)!?(=?)')
kTake, kKeep = 12 * 16, 15 * 16   # pixels: a lock starts and ends at these distances
kSlack = 12                       # pixels: Link and the enemy move between the lock and the print
kTurn = 5                         # frames: Link turns to the enemy this soon, also after his sword
kShot = 6                         # pixels a frame: only shots are so fast. Some have the type of their soldier.
SHOTS = {0x0c, 0x1b}              # an Octorok's stone, an arrow
PLAIN = {0x08, 0x12, 0x26, 0x41, 0x42, 0x46, 0x47, 0x4b}  # Octorok, Moblin, beetle, soldiers: the sword can always hurt them


def distance(sprite, link):
    return math.hypot(sprite[1] - link[0], sprite[2] - link[1])


def in_front(sprite, link, facing, degrees):
    x, y = {0: (0, -1), 2: (0, 1), 4: (-1, 0), 6: (1, 0)}[facing]
    return (sprite[1] - link[0]) * x + (sprite[2] - link[1]) * y > math.cos(math.radians(degrees)) * distance(sprite, link)


def direction(sprite, link):  # where Link must face, or None near a diagonal
    dx, dy = sprite[1] - link[0], sprite[2] - link[1]
    if abs(abs(dx) - abs(dy)) > 8 + kSlack:
        return (4 if dx < 0 else 6) if abs(dx) > abs(dy) else (0 if dy < 0 else 2)


def walk(config, toggle, name, start, script):
    options = [x for w in WATCH for x in ('--watch', w)]
    options += [x for f in range(150, 2400, 90) for x in ('--poke', '%d:F36D:A0' % f)]  # full health
    out = play(config, start[0], script, '--trace', '1', '--sprites', '1', *options, *start[1:])
    # Is L down, by frame? The game reads the buttons one frame late.
    held = [False] * 2 + ['L' in keys.split('+') for count, keys in (step.split(':') for step in script.split(',')) for _ in range(int(count))]
    fails, seen, before, locked = [], Counter(), None, 0
    for m in FRAME.finditer(out):
        frame, module, sub, x, y, cx, cy = (int(m[i]) for i in range(1, 8))
        target, facing, state, buttons, *busy = (int(m[i], 16) for i in range(9, 17))
        # The live sprites: type, the middle, and is it on the SNES screen?
        sprites = {int(k): (int(t, 16), int(sx) + 8, int(sy) + 8, cx <= int(sx) + 8 < cx + 256 and cy <= int(sy) + 8 < cy + 224)
                   for k, t, sx, sy, off in SPRITE.findall(m[8]) if not off}
        link, enemy, press = (x + 8, y + 12), sprites.get(target - 1), held[frame] and not held[frame - 1]
        old, sprites0, link0, facing0 = before or (0, {}, link, facing)
        before = target, sprites, link, facing
        what = None
        if target and not old:
            seen['locks'] += 1
            was = sprites0.get(target - 1, enemy)
            others = [s for k, s in sprites0.items() if k != target - 1 and s[3] and s[0] == (was and was[0]) and s[0] in PLAIN
                      and k in sprites and distance(sprites[k], s[1:3]) < kShot and in_front(s, link0, facing0, 55)]
            if not press:
                what = 'a lock with no press of L'
            elif not enemy or enemy[0] in SHOTS or enemy[0] >= 0xd8:
                what = 'a lock on no enemy'
            elif distance(enemy, link) > kTake + kSlack:
                what = 'a lock on an enemy too far away'
            elif not in_front(was, link0, facing0, 65) and others:
                what = 'a lock behind Link, with an enemy in front of him'
            elif any(distance(s, link0) < distance(was, link0) - kSlack for s in others):
                what = 'a lock on an enemy that is not the nearest'
        elif target and target != old:
            what = 'the lock goes to another enemy'
        elif target and (press if toggle else not held[frame]):
            what = 'the lock does not end'
        elif target and enemy and distance(enemy, link) > kKeep + kSlack:
            what = 'the lock stays on an enemy too far away'
        elif old and not target and not (press if toggle else not held[frame]):
            seen['ends by themselves'] += 1  # the enemy died or left
            if module in (7, 9) and sub == 0 and target - 1 in sprites and distance(sprites[old - 1], link) < 100:
                what = 'the lock is lost on a living enemy'
        elif press and not target and not old and module in (7, 9) and sub == 0:
            if any(s[3] and s[0] in PLAIN and distance(s, link0) < 100 and k in sprites and distance(sprites[k], s[1:3]) < kShot for k, s in sprites0.items()):
                what = 'no lock with an enemy near Link'
        # Link turns to the enemy, but not while he uses his sword, falls back or is held.
        locked = locked + 1 if target and target == old and enemy and state == 0 and sub == 0 and not buttons & 0x80 and not any(busy) else 0
        if locked > kTurn:
            seen['frames of a lock'] += 1
            if direction(enemy, link) not in (None, facing):
                what = 'Link does not face the enemy'
        if what:
            fails.append('%s: %s %s, frame %d, %s, script %s' % (what, 'enemy', enemy, frame, 'toggle, ' * toggle + name, script))
    return fails, seen


def steps():
    out = []
    for _ in range(45):
        way, l = random.choice(WAYS), random.random() < .6
        for _ in range(random.randint(1, 3)):
            keys = random.choice([way, random.choice(WAYS)]), 'L' * l, random.choice(['', '', 'B'])
            out.append('%d:%s' % (random.choice([4, 10, 20, 40]), '+'.join(k for k in keys if k)))
        out.append('%d:%s' % (random.choice([2, 8]), way))
    return ','.join(out)


def into(entrance, *options):
    return ['2', '--poke', '10:10E:' + entrance, '--poke', '10:10:6', '--poke', '10:11:0', *options]


random.seed(1)
WAYS = ['UP', 'DOWN', 'LEFT', 'RIGHT', 'UP+LEFT', 'UP+RIGHT', 'DOWN+LEFT', 'DOWN+RIGHT', '']
STARTS = [('save %d' % s, [str(s)], '30:,') for s in (1, 6, 8, 9, 11)]
STARTS += [('entrance ' + e, into(e), '10:,240:,60:UP,') for e in '4 8 9 C 18 26 29 2B 34'.split()]
# Octoroks, soldiers, archers and Zoras around Link
STARTS += [('4 of sprite %s' % t, into('8', '--spawn', '230:%s:4' % t), '10:,240:,60:UP,') for t in ('8', '41', '46', '47', '55')]
with tempfile.TemporaryDirectory() as tmp:
    hold, toggle = tmp + '/hold.ini', tmp + '/toggle.ini'
    modern_config(hold)
    with open(hold, newline='') as f, open(toggle, 'w', newline='') as g:
        g.write(f.read().replace('LockOnToggle = 0', 'LockOnToggle = 1'))
    walks = in_parallel(walk, [(config, config == toggle, name, start, first + steps()) for config in (hold, toggle)
                               for name, start, first in STARTS for _ in range(4)])
fails, seen = [f for walk_fails, _ in walks for f in walk_fails], sum((s for _, s in walks), Counter())
if seen['locks'] < 500:
    fails.append('only %d locks: the walks tested too little' % seen['locks'])
for text in fails[:20]:
    print('FAIL', text)
print('%d walks, %s, %d failed' % (len(walks), ', '.join('%d %s' % (n, k) for k, n in seen.items()), len(fails)))
sys.exit(bool(fails))
