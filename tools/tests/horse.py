#!/usr/bin/env python3
"""Checks the horse (key Horse): Link calls her, gets on, and rides at random from each save.

usage: tools/tests/horse.py GAME_FOLDER [RUNNER]

She needs the Master Sword. A call brings her to Link over ground of hers. Link gets on only with A
and with her in front of him. In the saddle she is at Link's place, at the speeds of a ride and a
gallop, and only while she has breath. A leap ends on open ground. She never goes indoors, and
after a ride she waits.
"""
import random, re, sys, tempfile
from collections import Counter
from common import in_parallel, modern_config, play

WAYS = {'UP': (0, -1), 'DOWN': (0, 1), 'LEFT': (-1, 0), 'RIGHT': (1, 0)}
BACK = {'UP': 'DOWN', 'DOWN': 'UP', 'LEFT': 'RIGHT', 'RIGHT': 'LEFT'}
WATCH = '10 11 1b 2f 5d'.split()  # the game's module, indoors, Link's facing and state
FRAME = re.compile(r'(?m)^horse (\d+): (\w+) world \w+ dir \d at (\d+),(\d+) rise (\d+) goal \S+ lost (\d+) spent (\d+)( tired)? '
                   r'leap (\d+) ground (\w+) link (\d+),(\d+)\nwatch \d+:' + ''.join(' %s=(\\w+)' % w for w in WATCH))
OPEN = {0x00, 0x09, 0x40, 0x48, 0x4a, 0x1d, 0x1e, 0x1f, 0x22}  # flat ground, shallow water, grass, stairs
kSword = {'1': '40', '2': '40', '3': '60'}   # these saves are from before the Master Sword
kNear, kReach, kReachSide = 24, (4, 28), 8   # pixels
kWalk, kRide, kGallop = 2, 2.5, 4            # pixels a frame
kBreath, kRested, kLeap = 60, 40, 14         # her full breath, when a tired horse gallops again, frames of a leap
CALLED = '40:,200:'                          # the call, and the time she gets to come


def frames(config, save, script, *options):
    options = ['--horse-call', '40', '--horse', '1', *options, *(x for w in WATCH for x in ('--watch', w))]
    options += [x for f in range(150, 2400, 90) for x in ('--poke', '%d:F36D:A0' % f)]  # full health
    return list(FRAME.finditer(play(config, save, script, *options)))


def ride(rnd, way):  # to her, on, and three rides; he gets off and turns back to her after each
    steps = ['3:' + way, '2:', '2:A', '20:']
    if rnd.random() < .3:  # to and fro at a gallop, until she is out of breath
        way = rnd.choice(list(WAYS))
        steps += ['25:%s+Y' % w for w in (way, BACK[way]) * 10]
    for _ in range(3):
        for _ in range(rnd.randint(4, 9)):
            way = rnd.choice(list(WAYS))
            steps.append('%d:%s' % (rnd.choice([15, 30, 60, 90]), way + rnd.choice(['', '+Y', '+Y', '+B', '+Y+B'])))
        steps += ['2:A', '40:', '4:' + BACK[way], '2:', '2:A', '30:']
    return ','.join(steps)


def walk(config, save, seed):
    fails, seen, script = [], Counter(), CALLED

    def fail(what):
        fails.append('%s: frame %d, save %s, script %s' % (what, frame, save, script))

    sword = ['--poke', '1:F300:' + kSword[save]] if save in kSword else []
    if seed == 0 and sword:
        frame = 240
        if any(m[2] != 'none' for m in frames(config, save, CALLED)):
            fail('she comes without the Master Sword')
    m = frames(config, save, CALLED, *sword)[-1]
    frame, dx, dy = int(m[1]), int(m[3]) - int(m[11]), int(m[4]) - int(m[12])
    if m[2] != 'follows' or max(abs(dx), abs(dy)) > kNear:
        fail('she does not come to Link')
    script += ',' + ride(random.Random(save + ' %d' % seed), max(WAYS, key=lambda w: dx * WAYS[w][0] + dy * WAYS[w][1]))
    held = [()] * 2 + [keys.split('+') for count, keys in (step.split(':') for step in script.split(',')) for _ in range(int(count))]
    before, waits_at, leap, start = None, None, 0, None
    for m in frames(config, save, script, *sword):
        frame, x, y, rise, lost, spent, leaps = (int(m[i]) for i in (1, 3, 4, 5, 6, 7, 9))
        mode, tired, ground, link = m[2], bool(m[8]), int(m[10], 16), (int(m[11]), int(m[12]))
        module, sub, indoors, facing, state = (int(m[i], 16) for i in range(13, 18))
        now = mode, (x, y), link, rise, spent, tired, leaps, state, facing, (module, sub)
        old, before = before or now, now
        old_mode, (ox, oy), old_link, old_rise, old_spent, old_tired, old_leaps, old_state, old_facing, old_module = old
        moved, link_moved = max(abs(x - ox), abs(y - oy)), max(abs(link[0] - old_link[0]), abs(link[1] - old_link[1]))
        plays = (module, sub) == old_module == (9, 0)
        keys, pressed = held[frame], 'A' in held[frame] or 'A' in held[frame - 1]
        if mode == 'ridden':
            seen['frames of a ride'] += 1
            if old_mode != 'ridden':
                seen['times on'] += 1
                (wx, wy), d = WAYS[('UP', 'DOWN', 'LEFT', 'RIGHT')[old_facing >> 1]], (ox - old_link[0], oy - old_link[1])
                ahead, side = d[0] * wx + d[1] * wy, abs(d[0] * wy + d[1] * wx)
                if not pressed or not kReach[0] <= ahead <= kReach[1] or side > ahead + kReachSide:
                    fail('Link gets on, but not with A and with her in front of him')
            if indoors or module == 7:
                fail('she is indoors')
            if rise == old_rise == 14 and (x, y) != link:
                fail('she is not under Link')
            if plays and rise == old_rise == 14 and state == old_state == 0 and not leaps and not old_leaps:
                gallops = 'Y' in keys and not old_tired
                if not start or start[0] != gallops:
                    start = gallops, frame - 1, old_link
                far = max(abs(link[0] - start[2][0]), abs(link[1] - start[2][1]))
                if far > (kGallop if gallops else kRide) * (frame - start[1]) + 1:
                    fail('a ride of %d px in %d frames' % (far, frame - start[1]))
                seen['frames of a gallop'] += link_moved > 3
            else:
                start = None
        elif old_mode == 'ridden':
            if not pressed and state == 0 and module == 9 and not indoors:
                fail('Link gets off by himself')
            seen['times off'] += 1
        if mode == 'waits' and old_mode != 'waits':
            waits_at = x, y
        if mode == 'waits' and max(abs(x - waits_at[0]), abs(y - waits_at[1])) > kNear:
            fail('she does not wait')
        if mode in ('waits', 'follows') and module == 9 and not indoors and ground not in OPEN and ground != 0xff:
            fail('she stands on ground %02x' % ground)
        if mode == old_mode and mode != 'ridden' and moved > (kGallop if mode == 'follows' else kWalk):
            fail('she jumps %d px' % moved)
        # Her breath: it goes only in a gallop, and an empty one must fill up first.
        if abs(spent - old_spent) > 1 or spent > kBreath or spent > old_spent and 'Y' not in keys:
            fail('her breath goes from %d to %d' % (kBreath - old_spent, kBreath - spent))
        if tired != (spent >= kBreath or old_tired and spent > kRested):
            fail('she is%s tired, with %d of %d spent' % ('' if tired else ' not', spent, kBreath))
        seen['times out of breath'] += tired and not old_tired
        if leaps and not old_leaps:
            seen['leaps'], leap = seen['leaps'] + 1, frame
            if 'Y' not in keys:
                fail('a leap with no gallop')
        if old_leaps and not leaps and mode == 'ridden' and (frame - leap != kLeap or ground not in OPEN):
            fail('a leap of %d frames that ends on ground %02x' % (frame - leap, ground))
    return fails, seen


with tempfile.TemporaryDirectory() as tmp:
    config = tmp + '/modern.ini'
    modern_config(config)
    walks = in_parallel(walk, [(config, str(save), seed) for save in range(1, 12) for seed in range(12)])
fails, seen = [f for walk_fails, _ in walks for f in walk_fails], sum((s for _, s in walks), Counter())
for what, least in (('times on', len(walks)), ('leaps', 10), ('times out of breath', 5)):
    if seen[what] < least:
        fails.append('only %d %s: the rides tested too little' % (seen[what], what))
for text in fails[:20]:
    print('FAIL', text)
print('%d walks, %s, %d failed' % (len(walks), ', '.join('%d %s' % (n, k) for k, n in seen.items()), len(fails)))
sys.exit(bool(fails))
