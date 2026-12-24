#!/usr/bin/env python3
"""Checks that a landing gives the controller one tick, and that nothing else gives that tick.

usage: tools/tests/landing.py GAME_FOLDER [RUNNER]

Link walks and jumps at random from 10 of the reference saves. He lands after a jump (key Jump),
after a hop off a ledge, and after a hop out of the water.
"""
import random, re, sys, tempfile
from collections import Counter
from common import in_parallel, modern_config, play

SAVES = (1, 2, 3, 4, 5, 7, 9, 10, 11, 12)
# Values of link_player_handler_state (5d). 6 is also a hop out of the water.
IN_THE_AIR = {6: 'hop, state 6', 11: 'hop off a ledge, south', 12: 'hop off a ledge, east or west',
              13: 'hop off a ledge, diagonal', 14: 'hop off a ledge, diagonal', 31: 'jump'}
ON_THE_GROUND = (0, 17, 23, 28)  # stands, starts a dash, and the two bunny states
PULSE = re.compile(r'(?m)^vibration (\d+): low (\w+) high (\w+) (\d+) ms')
TICK = ('e000', 'e000')


def walk(config, save, script):
    out = play(config, save, script, '--vibration', '--watch', '5d', '--watch', '10', '--watch', '11')
    pulses = [(int(m[1]), (m[2], m[3]), int(m[4]) * 60 // 1000) for m in PULSE.finditer(out)]
    ticks = {frame for frame, strength, _ in pulses if strength == TICK}
    landings, before = {}, None
    for m in re.finditer(r'(?m)^watch (\d+): 5d=(\w+) 10=(\w+) 11=(\w+)', out):
        frame, state, module, submodule = int(m[1]), *(int(v, 16) for v in m.groups()[1:])
        # A door, a menu or a fall can also end a jump: those are not landings.
        if before in IN_THE_AIR and state in ON_THE_GROUND and module in (7, 9) and submodule == 0:
            # A longer pulse (an explosion, a hit) goes on over the landing.
            if frame in ticks or not any(f < frame <= f + length for f, strength, length in pulses if strength != TICK):
                landings[frame] = IN_THE_AIR[before]
        before = state
    return save, script, ticks, landings


random.seed(1)
MOVES = ['A', 'A', 'DOWN+A', 'LEFT+A', 'DOWN+LEFT+A', 'DOWN+RIGHT+A', 'UP+A', 'UP', 'DOWN', 'LEFT', 'RIGHT',
         'DOWN+LEFT', 'DOWN+RIGHT', 'UP+LEFT', 'UP+RIGHT', 'DOWN']
with tempfile.TemporaryDirectory() as tmp:
    config = tmp + '/modern.ini'
    modern_config(config)
    jobs = [(config, save, ','.join(['20:'] + ['%d:%s' % (random.choice([2, 50, 90]), random.choice(MOVES)) for _ in range(14)]))
            for save in SAVES for _ in range(36)]
    walks = in_parallel(walk, jobs)
count, bad = Counter(), 0
for save, script, ticks, landings in walks:
    count.update(landings.values())
    for frame in sorted(ticks ^ set(landings)):
        bad += 1
        print('FAIL %s: save %d, frame %d, script %s' % ('a landing with no tick' if frame in landings else 'a tick with no landing', save, frame, script))
for how, n in sorted(count.items()):
    print('%4d landings after a %s' % (n, how))
if count['jump'] < 100 or len(count) < 3:
    bad += 1
    print('FAIL too few landings: the walks tested nothing')
print('%d walks, %d failed' % (len(walks), bad))
sys.exit(bad != 0)
