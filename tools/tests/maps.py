#!/usr/bin/env python3
"""Checks the detailed maps (key DetailedMap): the world map, the dungeon maps and the secrets.

usage: tools/tests/maps.py GAME_FOLDER [RUNNER]

The world map shows what the game shows, pixel for pixel: random walks end with a picture of the
game, and the same place of the map must equal it. The game stands still while a map is open: with
random buttons on the map, all of the game's RAM equals a run with no map. Every dungeon floor
shows its rooms, and every secret has its place on the map.
"""
import operator, random, re, sys, tempfile, zlib
from collections import Counter
from common import in_parallel, modern_config, picture, play, weather

STATE = re.compile(r'frame (\d+): module (\d+)\.(\d+) area (\w+) link \d+,\d+ cam (-?\d+),(-?\d+)')
CANOPY_AND_SKY = (0x00, 0x40, 0x5b)  # layers over the picture that move by themselves
kSide, kTop = 170, 55                # the zoomed-out view starts so far left of and above the camera
kHud, kRun = 40, 8                   # lines with hearts and items; pixels in a row that must be equal
kSame = 0.8                          # what is left differs: people, enemies and moving water
FLOORS = (3, 5, 2, 3, 7, 3, 2, 3, 2, 8, 6, 3, 4, 8)
EMPTY = 4, 0                         # the Castle Tower's 1F has no room in the original game either
kRoom = 250                          # pixels of rooms (one in 7 is looked at) that the smallest floor has
SECRETS = {'heart pieces': 16, 'chests': 160, 'hidden': 82, 'pot keys': 19}
PLACES = 0x5dab65d3                  # checksum of every secret's place on the map: change it only with a reason
HEALTH = [x for f in range(30, 2400, 90) for x in ('--poke', '%d:F36D:A0' % f)]


def length(script):
    return sum(int(step.split(':')[0]) for step in script.split(','))


def world_map(config, save, script):
    n = length(script)
    with tempfile.TemporaryDirectory() as tmp:
        out = play(config, save, script, '--cheat', 'E', '--trace', '1', *HEALTH, '--shot', '%d:%s/game.bmp' % (n, tmp), '--dump-map', tmp + '/map')
        look = [(int(m[2]), int(m[3]), int(m[4], 16), int(m[5]) - kSide, int(m[6]) - kTop) for m in STATE.finditer(out)]
        module, sub, area, x0, y0 = look[-1]
        w, h, game = picture(tmp + '/game.bmp')
        _, _, world = picture(tmp + ('/map-dark.bmp' if area & 0x40 else '/map-light.bmp'))
    # On foot through a wall Link takes the colors of one land to the next, so those walks do not count.
    if (module, sub) != (9, 0) or area in CANOPY_AND_SKY or len({weather(s[2]) for s in look}) > 1 or not (0 <= x0 <= 4096 - w and 0 <= y0 <= 4096 - h):
        return [], Counter()
    runs = [game[y * w + x:y * w + x + kRun] == world[(y0 + y) * 4096 + x0 + x:(y0 + y) * 4096 + x0 + x + kRun]
            for y in range(kHud, h) for x in range(0, w - kRun, kRun)]
    part = sum(runs) / len(runs)
    fails = [] if part >= kSame else ['only %d%% of the map equals the game in area %02x, save %d, script %s' % (part * 100, area, save, script)]
    return fails, Counter({'places of the world map': 1})


def open_map(config, start, before, buttons, after):
    """The same way twice: with a map open for a time, and with one that closes at once."""
    def run(buttons):
        script = ','.join((before, '1:X', buttons, '10:,1:X', after))  # a button still down when the map closes is the game's
        n = length(script)
        with tempfile.TemporaryDirectory() as tmp:
            out = play(config, start[0], script, '--watch', '1a', '--dump-ram', '%d:%s/ram' % (n, tmp), '--shot', '%d:%s/end.bmp' % (n, tmp), *start[1:])
            with open(tmp + '/ram', 'rb') as f, open(tmp + '/end.bmp', 'rb') as g:
                clock = re.findall(r' 1a=(\w+)', out)  # the game's own count of its frames
                return sum(map(operator.eq, clock, clock[1:])), f.read(), g.read()

    where = 'start %s, script %s' % (' '.join(start), ','.join((before, '1:X', buttons, '10:,1:X', after)))
    (held, ram, end), (held_least, plain_ram, plain_end) = run(buttons), run('2:')
    wrong = ['%x' % i for i in range(len(ram)) if ram[i] != plain_ram[i]]
    fails = []
    if held - held_least != length(buttons) - 2 or held_least < 2:
        fails.append('the game runs while the map is open, %s' % where)
    if wrong or end != plain_end:
        fails.append('%d bytes of the game differ after the map (%s), %s' % (len(wrong), ' '.join(wrong[:8]), where))
    return fails, Counter({'maps opened': 1})


def dungeon_maps(config, dungeon):
    with tempfile.TemporaryDirectory() as tmp:
        def floors(dungeon, *more):
            out = play(config, 0, '2:', *more, '--dump-dungeon', '%d:%s/%d' % (dungeon, tmp, dungeon))
            return [picture(path)[2][::7] for path in re.findall(r'(?m)^saved (.*)$', out)]

        frame = set(floors(EMPTY[0])[EMPTY[1]])  # the colors of a floor with no room
        shown = floors(dungeon, '--poke', '1:F368:FF', '--poke', '1:F369:FF')  # with the maps of all dungeons
    rooms = [sum(color not in frame for color in floor) for floor in shown]
    fails = ['dungeon %d, floor %d shows no room' % (dungeon, k) for k, n in enumerate(rooms) if n < kRoom and (dungeon, k) != EMPTY]
    if len(rooms) != FLOORS[dungeon]:
        fails.append('dungeon %d shows %d floors, not %d' % (dungeon, len(rooms), FLOORS[dungeon]))
    return fails, Counter({'dungeon floors': len(rooms)})


def secrets(config):
    out = play(config, 1, '2:', '--dump-secrets')
    listed, totals = out.count('\nsecret '), {k: int(n) for k, n in re.findall(r'(\w[a-z ]+) \d+/(\d+)', out)}
    fails = []
    if totals != SECRETS or listed != sum(SECRETS.values()):
        fails.append('%d secrets: %s, not %s' % (listed, totals, SECRETS))
    places = re.findall(r'(area|room) (\w+) x= *(\d+) y= *(\d+) .* map=(\w+),?(\w*)', out)
    for kind, where, x, y, map_x, map_y in places:
        if map_x == 'none':
            fails.append('a secret of %s %s has no place on the map' % (kind, where))
        elif kind == 'area' and int(where, 16) < 0x80 and (map_x, map_y) != ('LD'[int(where, 16) >> 6] + x, y):
            fails.append('a secret of area %s at %s,%s shows at %s,%s' % (where, x, y, map_x, map_y))
    found = zlib.crc32(repr([(p[0], p[1], *p[4:]) for p in places]).encode())
    if found != PLACES:
        fails.append('the secrets show at other places than before (checksum %#x)' % found)
    return fails, Counter({'secrets': listed})


def into(entrance):
    return ['2', '--poke', '10:10E:' + entrance, '--poke', '10:10:6', '--poke', '10:11:0']


def steps(count, times, buttons):
    return ','.join('%d:%s' % (random.choice(times), random.choice(buttons)) for _ in range(count))


random.seed(1)
WAYS = ['UP', 'DOWN', 'LEFT', 'RIGHT']
with tempfile.TemporaryDirectory() as tmp:
    config = tmp + '/modern.ini'
    modern_config(config)
    still = tmp + '/no-bird.ini'  # with FastTravel, A on the map can choose a flight
    with open(config, newline='') as f, open(still, 'w', newline='') as g:
        g.write(f.read().replace('FastTravel = 1', 'FastTravel = 0'))
    jobs = [(world_map, config, save, '90:,%s,30:' % steps(5, [60, 120, 200, 300], WAYS)) for save in range(1, 12) for _ in range(8)]
    jobs += [(open_map, still, start, before, steps(25, [1, 2, 10, 30], WAYS + ['L', 'R', 'A', 'Y', 'START', 'SELECT']), steps(4, [20, 40], WAYS + ['B']))
             for start, before in [([str(s)], '40:') for s in range(1, 12)] + [(['0'], '40:')] + [(into(e), '10:,300:') for e in ('4', '8', '9', 'C', '18', '24', '26', '34')] for _ in range(3)]
    jobs += [(dungeon_maps, config, dungeon) for dungeon in range(14)] + [(secrets, config)]
    checks = in_parallel(lambda check, *more: check(*more), jobs)
fails, seen = [f for check_fails, _ in checks for f in check_fails], sum((s for _, s in checks), Counter())
if seen['places of the world map'] < 20:
    fails.append('only %d places compared: the walks tested too little' % seen['places of the world map'])
for text in fails[:20]:
    print('FAIL', text)
print('%s, %d failed' % (', '.join('%d %s' % (n, k) for k, n in seen.items()), len(fails)))
sys.exit(bool(fails))
