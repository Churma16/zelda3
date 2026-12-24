#!/usr/bin/env python3
"""Draws the title screen's side art (key WideTitleScreen) and writes src/title_sides.h.

On a wide screen the title screen's picture goes on at both sides. Left of it the mountain
range goes on, with a cloud, and the lake shows both. Right of it the castle wall goes on.
The art is ours, drawn here by rule in the picture's own colors. Where the picture repeats
itself (sky, forest, water, bricks) the art does not hold those pixels: it names the place
in the picture, and the game reads the pixel from its own graphics. So the header holds no
pixel of the game.

The tool needs the picture to know where trees stand in front of the mountains, and for
the preview. Make it with the headless runner, in a scratch game folder (TM = 0 hides the
logo, the sword and the text):
  tools/headless_zelda3 --dir <scratch> --config <a 4:3 ini> --frames 1000 \
    --poke 990:1C:0 --shot 1000:title.bmp

Usage: .venv/bin/python tools/title_sides.py title.bmp src/title_sides.h [preview.png]
"""
import sys
from PIL import Image

SIDE, H = 96, 144        # columns of art on each side, rows of the picture
TOP = 31                 # the picture's first row in a 224-row screenshot

# The picture's colors: a letter for this file, the color, and its CGRAM index on the title
# screen (palettes 2 to 5 of BG2).
COLORS = {
    'm': ((99, 99, 189), 33), 'd': ((82, 99, 173), 34), 'l': ((156, 173, 239), 35),
    'W': ((165, 189, 247), 36),                                          # mountains, haze
    '1': ((24, 74, 24), 37), '2': ((33, 115, 33), 38), '3': ((57, 165, 66), 39),      # forest
    'r': ((66, 66, 148), 49), 'k': ((24, 41, 90), 53), 't': ((33, 99, 107), 54),
    'T': ((74, 132, 123), 55),                                           # shore, mirror images
    'a': ((123, 132, 214), 65), '.': ((132, 148, 222), 66), ',': ((140, 156, 222), 67),
    'b': ((115, 123, 214), 70), 'c': ((189, 198, 247), 71),              # sky, water, snow
    'D': ((82, 66, 49), 81), 'S': ((74, 82, 107), 82), 's': ((99, 123, 140), 83),     # castle
    'B': ((107, 99, 74), 85), 'M': ((148, 140, 115), 86), 'H': ((214, 206, 189), 87),
}
LETTER = {rgb: c for c, (rgb, _) in COLORS.items()}

g = []                   # the picture as letters, g[y][x]
art = {}                 # (x, y) -> a letter (our pixel) or (sx, sy) (the picture's pixel there)


def base(x, y):
    """Sky, forest and lake: every row of the picture repeats each 16 pixels."""
    return 96 + x % 16, y


def letter(p):
    return p if isinstance(p, str) else g[p[1]][p[0]]


def put(x, y, p):
    if (-SIDE <= x < 0 or 256 <= x < 256 + SIDE) and 0 <= y < H:
        art[(x, y)] = p


def cloud(at):
    """The picture's cloud (32 pixels wide at x = 0) and its mirror image in the lake."""
    for y in list(range(49, 54)) + list(range(122, 127)):
        for i in range(32):
            put(at + i, y, (i, y))


# ---------------------------------------------------------------- left: the mountains
# The ridge: (x, y) points from right to left, straight lines between them.
RIDGE = [(0, 60), (-7, 67), (-10, 66), (-16, 62), (-22, 59), (-27, 57), (-30, 56), (-36, 56),
         (-39, 58), (-43, 61), (-46, 64), (-49, 63), (-53, 60), (-55, 59), (-59, 59), (-62, 61),
         (-66, 65), (-70, 68), (-75, 71), (-80, 73), (-86, 76), (-92, 79)]
SPURS = [-83, -76, -69, -64, -58, -50, -44, -40, -33, -27, -21, -14]


def seg(x):
    for (x1, y1), (x0, y0) in zip(RIDGE, RIDGE[1:]):
        if x0 <= x <= x1:
            return x0, y0, x1, y1
    return None


def ridge(x):
    s = seg(x)
    if s is None:
        return None
    x0, y0, x1, y1 = s
    return int(round(y0 + (y1 - y0) * (x - x0) / (x1 - x0)))


def solid(x, y):
    if x >= 0:
        return y <= 77 and g[y][x] in 'bcd'
    r = ridge(x)
    return r is not None and r <= y <= 77


def rnd(a, b=0):
    """A fixed number 0..255 for a place: the same picture at each run."""
    h = (a * 73856093) ^ (b * 19349663) ^ 0x5bd1e995
    h = (h ^ (h >> 13)) * 0x5bd1e995
    return ((h ^ (h >> 15)) >> 4) & 255


def mountain(x, y):
    """The mountain's color at (x, y) in the sky half, or None."""
    if not solid(x, y):
        return None
    if y >= 72:
        return 'd'
    t = y - ridge(x)
    if t == 0:
        return 'c'                                # the ridge line
    if x >= -7:                                   # the left flank of the picture's first peak
        return 'b' if y <= 65 else 'd'
    x0, y0, x1, y1 = seg(x)
    lit = y1 > y0                                 # the ridge goes down to the right: snow side
    dr = 0                                        # pixels of mountain to the right in this row
    while dr < 12 and solid(x + dr + 1, y):
        dr += 1
    if dr < 3 + rnd(y, 7) % 4 and (lit or dr < 2) and y <= 69:
        return 'c'                                # snow along a right edge
    if y >= 66:                                   # the foot: dark, with spurs that end in a point
        k = 71 - y
        for sx in SPURS:
            first = sx + k // 3
            if first <= x < first + 1 + (2 * k + 1) // 3:
                return 'b'
        return 'd'
    u = x + y                                     # the same along a streak of shade
    if not lit and t >= 2 + (u // 9) % 2 and (u + 4) % 9 < 3:
        return 'd'
    if lit and t >= 4 and (u % 11) < 2 and y >= 62:
        return 'd'
    return 'b'


def draw_left():
    cloud(-63)
    for x in range(-SIDE, 0):
        for y in range(40, 78):
            m = mountain(x, y)
            if m is None:
                continue
            if letter(base(x, y)) not in '123':           # the tree tops stay in front
                put(x, y, m)
            yr = 175 - y                                   # the lake is a mirror
            if 98 <= yr < H and letter(base(x, yr)) not in 'tT':
                put(x, yr, m)


# ---------------------------------------------------------------- right: the castle wall
def y_top(x):      # the first row of the wall's top edge
    return 34 - (x - 255) // 3


def y_shade(x):    # the first row of the shade under the top
    return 46 - (x - 253) // 4


def y_brick(x):    # the first row of the bricks
    return 51 - (x - 250) // 6


def y_edge(x):     # the dark line at the foot of the wall
    return 119 + (x - 253) // 6


def brick(x, y):
    """The wall's bricks: the picture's two brick tiles, in turn."""
    tile = 240 if ((x - 256) // 8) % 2 == 0 else 248
    return tile + x % 8, 56 + (y - 56) % 8


def boulder(x, y):
    """The big stones under row 113: courses that go down with the foot of the wall."""
    course = (y_edge(x) - y - 1) // 6
    i = (x - 252 - 4 * (course % 2)) % 8
    if i == 7:
        return 'D'                                 # the gap between two stones
    e = y_edge(x - i + 3)                          # one stone is upright: it has one foot row
    d = e - y - 1
    if d < 0 or d // 6 != course or d % 6 == 5:
        return 'D'                                 # under the stone, or the line above it
    r = 4 - d % 6                                  # 0 is the stone's top row
    if r == 0:
        return 'D' if i in (0, 6) else ('M' if i <= 3 else 'B')
    if r == 4:
        return 'D' if i == 0 else 'B'
    return 'M' if i == 0 or (r == 1 and i == 1) else 'B'


def draw_right():
    # The marks on the wall's top, further apart as the wall comes nearer.
    marks = []
    mx, step = 250, 9
    while mx < 256 + SIDE:
        mx += step
        step += 1
        marks.append(mx)
    for x in range(256, 256 + SIDE):
        t, s, b, e = y_top(x), y_shade(x), y_brick(x), y_edge(x)
        for y in range(max(t, 0), H):
            if y < t + 3:
                c = 'H'
            elif y < s:
                c = 'M'
            elif y < b:
                c = 'D'
            elif y < b + 3:
                c = 'B'
            elif y < 104:
                c = brick(x, y)
            elif y < 114:
                c = (248 + x % 8, y)               # the picture's course of small stones
            elif y < e:
                c = boulder(x, y)
            elif y == e:
                c = 'D'
            else:
                c = 'S'                            # the wall's mirror image
            put(x, y, c)
        for m in marks:
            wide = 3 if m < 285 else 4
            d = x - m
            if 0 <= d < wide:
                for y in range(y_top(m) + 5, y_shade(m) + (2 if d == wide - 1 else 0)):
                    put(x, y, 'H' if d == 0 else ('D' if d == wide - 1 else 'M'))
    # Ripples in the wall's mirror image, as the picture has them.
    for rx, ry in [(259, 132), (266, 140), (281, 137), (296, 130), (312, 141), (329, 135)]:
        if ry > y_edge(rx + 2) + 2:
            for i in range(3):
                put(rx + i, ry, 's')
                put(rx + i - 1, ry + 1, 's')


# ---------------------------------------------------------------- output
def runs(row):
    """A row's pixels as runs: [count, a, r] (PpuSideRun in snes/ppu.h)."""
    out = []
    for p in row:
        new = [1, COLORS[p][1], 0] if isinstance(p, str) else [1, p[0], p[1] + 1]
        last = out[-1] if out else None
        if last and last[0] < 255 and last[2] == new[2] and new[1] == last[1] + (last[0] if new[2] else 0):
            last[0] += 1
        else:
            out.append(new)
    return out


def main():
    im = Image.open(sys.argv[1]).convert('RGB')
    if im.size == (256, 224):
        im = im.crop((0, TOP, 256, TOP + H))
    assert im.size == (256, H), im.size
    g.extend([LETTER[im.getpixel((x, y))] for x in range(256)] for y in range(H))
    xs = list(range(-SIDE, 0)) + list(range(256, 256 + SIDE))
    for y in range(H):
        for x in xs:
            art[(x, y)] = base(x, y)
    draw_left()
    draw_right()

    rows, starts = [], []
    for y in range(H):
        starts.append(sum(len(r) for r in rows))
        rows.append(runs([art[(x, y)] for x in xs]))
    out = ["// The title screen's side art, made by tools/title_sides.py: runs of pixels (PpuSideRun in",
           '// snes/ppu.h). A row is the 96 pixels left of the SNES screen, then the 96 pixels right of',
           '// it. {n, a, 0} is n pixels of our own art, with the CGRAM index a. {n, a, r} is n pixels',
           '// that the picture itself has from column a on in its row r - 1: the game reads them.',
           'static const PpuSideRun kTitleSides[] = {']
    out += ['  ' + ''.join('{%d,%d,%d},' % tuple(r) for r in row) for row in rows]
    out += ['};', "// Each row's first run.", 'static const uint16 kTitleSides_Rows[] = {']
    out += ['  ' + ''.join('%d,' % s for s in starts[i:i + 16]) for i in range(0, H, 16)]
    out += ['};']
    with open(sys.argv[2], 'w', newline='\n') as f:
        f.write('\n'.join(out) + '\n')

    if len(sys.argv) > 3:                          # the picture with both sides, for a look
        wide = Image.new('RGB', (256 + 2 * SIDE, H))
        wide.paste(im, (SIDE, 0))
        for (x, y), p in art.items():
            wide.putpixel((x + SIDE, y), COLORS[letter(p)][0])
        wide.save(sys.argv[3])


if __name__ == '__main__':
    main()
