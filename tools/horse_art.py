#!/usr/bin/env python3
"""Draws the horse art and writes src/horse_art.h.

The horse is drawn by the rules of the game's own sprites:
- the game's colors: its white and its two grays, its outline color, a ramp of two or three
  tones for each material;
- a dark outline around the figure, and dark lines inside it where one part is in front of
  another;
- round forms, light from above: a part is lightest at its top and darkest at its underside;
- the view from above and in front, so the back and the top of the head show.

A second set of colors makes her black, for the Dark World. The letter H is a sheen at the top
of a form: on the white coat it is the coat's own white, on the black coat it is a blue gray.

Usage: tools/horse_art.py src/horse_art.h [preview.png]  (the preview needs PIL)
"""
import sys

# letter, color in the Light World, color in the Dark World (24-bit)
PALETTE = [
    ('K', 0x282828, 0x080810),   # outline (the game's own outline color)
    ('H', 0xf8f8f8, 0x7078a0),   # coat, sheen
    ('W', 0xf8f8f8, 0x383850),   # coat, light
    ('w', 0xb8b8c8, 0x202030),   # coat, shade
    ('g', 0x787888, 0x101018),   # coat, dark shade
    ('d', 0x484858, 0x505068),   # hooves
    ('Y', 0xf8d038, 0xd0d0e8),   # mane and tail, light
    ('y', 0xb88820, 0x7880a8),   # mane and tail, shade
    ('P', 0xe8a0a0, 0x484860),   # muzzle
    ('L', 0xf0a068, 0xf0a068),   # saddle, light
    ('S', 0xb06028, 0xb06028),   # saddle
    ('s', 0x683810, 0x683810),   # saddle shade, straps
    ('R', 0xd83828, 0xd83828),   # blanket
    ('r', 0x901820, 0x901820),   # blanket shade
    ('E', 0x101010, 0xf85030),   # eye
]
COAT = ('H', 'W', 'w', 'g')
FAR = ('w', 'w', 'g', 'g')       # the legs on the far side
GOLD = ('Y', 'Y', 'y', 'y')


class Mask:
    """A set of pixels: the shape of one part."""

    def __init__(self):
        self.on = set()

    def ellipse(self, cx, cy, rx, ry):
        for y in range(int(cy - ry) - 1, int(cy + ry) + 2):
            for x in range(int(cx - rx) - 1, int(cx + rx) + 2):
                dx, dy = (x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry
                if dx * dx + dy * dy <= 1.0:
                    self.on.add((x, y))
        return self

    def rect(self, x0, y0, x1, y1):
        self.on.update((x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1))
        return self

    def poly(self, pts):
        ys = [p[1] for p in pts]
        for y in range(int(min(ys)) - 1, int(max(ys)) + 2):
            yy = y + 0.5
            xs = []
            for (x0, y0), (x1, y1) in zip(pts, pts[1:] + pts[:1]):
                if (y0 <= yy < y1) or (y1 <= yy < y0):
                    xs.append(x0 + (x1 - x0) * (yy - y0) / (y1 - y0))
            xs.sort()
            for a, b in zip(xs[::2], xs[1::2]):
                self.on.update((x, y) for x in range(int(round(a)), int(round(b))))
        return self

    def limb(self, pts, widths):
        """A thick line along the points; widths[i] is the width at point i."""
        for ((x0, y0), w0), ((x1, y1), w1) in zip(zip(pts, widths), zip(pts[1:], widths[1:])):
            n = int(max(abs(x1 - x0), abs(y1 - y0)) * 2) + 1
            for i in range(n + 1):
                t = i / n
                x, y, w = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, w0 + (w1 - w0) * t
                left = int(round(x - w / 2))
                for k in range(int(round(w))):
                    self.on.add((left + k, int(y)))
        return self

    def tube(self, pts, widths):
        """A thick line with a round brush, so a leg is as thick at a slant as upright."""
        for ((x0, y0), w0), ((x1, y1), w1) in zip(zip(pts, widths), zip(pts[1:], widths[1:])):
            n = int(max(abs(x1 - x0), abs(y1 - y0)) * 2) + 1
            for i in range(n + 1):
                t = i / n
                r = (w0 + (w1 - w0) * t) / 2
                self.ellipse(x0 + (x1 - x0) * t + 0.5, y0 + (y1 - y0) * t + 0.5, r, r)
        return self

    def pixels(self, pts):
        self.on.update(pts)
        return self

    def clip(self, other):
        self.on &= other.on
        return self

    def cut(self, other):
        self.on -= other.on
        return self


class Grid:
    """A frame. `ox` columns of room at the left: the figure's column 0 is the grid's `ox`."""

    def __init__(self, w, h, ox=0):
        self.w, self.h, self.ox = w, h, ox
        self.px = [['.'] * w for _ in range(h)]

    def set(self, x, y, c):
        if 0 <= x + self.ox < self.w and 0 <= y < self.h:
            self.px[y][x + self.ox] = c

    def get(self, x, y):
        return self.px[y][x + self.ox] if 0 <= x + self.ox < self.w and 0 <= y < self.h else '.'

    def put(self, pts, c, only=None):
        for x, y in pts:
            if only is None or self.get(x, y) in only:
                self.set(x, y, c)

    def line(self, x0, y0, x1, y1, c, only=None):
        n = int(max(abs(x1 - x0), abs(y1 - y0)) * 2) + 1
        for i in range(n + 1):
            t = i / n
            self.put([(int(round(x0 + (x1 - x0) * t)), int(round(y0 + (y1 - y0) * t)))], c, only)

    def stamp(self, m, tones, top=0, under=(0, 0), right=0, left=0, edge=None):
        """Draws a part. tones: sheen, light, shade, dark. The top `top` rows of each column
        get the sheen; the lowest under[0] rows the shade and the lowest under[1] the dark
        tone; `right` and `left` columns at the sides get the shade. `edge`: a line of that
        color where the part covers something drawn before."""
        if edge:
            for x, y in m.on:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    if (x + dx, y + dy) not in m.on and self.get(x + dx, y + dy) != '.':
                        self.set(x + dx, y + dy, edge)
        hi, base, mid, dark = tones
        for x, y in m.on:
            run = lambda dx, dy: next(k for k in range(1, 99) if (x + dx * k, y + dy * k) not in m.on) - 1
            c = base
            if run(0, -1) < top:
                c = hi
            if run(1, 0) < right or run(-1, 0) < left:
                c = mid
            if run(0, 1) < under[0]:
                c = mid
            if run(0, 1) < under[1]:
                c = dark
            self.set(x, y, c)

    def outline(self, c='K'):
        add = [(x, y) for y in range(self.h) for x in range(-self.ox, self.w - self.ox)
               if self.get(x, y) == '.' and any(self.get(x + dx, y + dy) != '.' for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))]
        for x, y in add:
            self.set(x, y, c)

    def rows(self):
        return [''.join(r) for r in self.px]


def leg(g, pts, tones, widths=(4, 3, 3), edge=None):
    """A leg from the body to the ground: the points are the joint at the body, the knee and
    the hoof's base. The last two rows are the hoof."""
    m = Mask().limb(pts, widths)
    g.stamp(m, tones, right=1, edge=edge)
    hx, hy = pts[-1]
    hoof = {(x, y) for x, y in m.on if y >= hy - 1}
    g.put(hoof, 'd')
    return m


def swing(g, pts, tones, widths, over=()):
    """A leg of the gallop, at any slant: the joint at the body, the knee and the hoof. Its
    underside is in the shade. A dark line shows where it covers a pixel of `over`."""
    m = Mask().tube(pts, widths)
    g.put([(x + dx, y + dy) for x, y in m.on for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))
           if (x + dx, y + dy) in over and (x + dx, y + dy) not in m.on], 'K')
    g.stamp(m, tones, under=(1, 0))
    hx, hy = pts[-1]
    g.put([(x, y) for x, y in m.on if (x - hx) ** 2 + (y - hy) ** 2 <= 4.5], 'd')
    return m


# The gallop from the side, in the order of its four poses: gathered, with her legs crossed
# under her and no hoof on the ground; her hind legs land; stretched out; her front legs
# carry her. Each: how high the body is, how far the head reaches forward and down, where
# the tip of the tail is, then the legs (far front, far hind, near front, near hind).
GALLOP = [
    (2, (0, 0), 1, [(29, 18), (31, 23), (25, 25)], [(14, 18), (19, 22), (27, 24)],
     [(24, 19), (26, 24), (20, 27)], [(9, 19), (14, 24), (22, 26)]),
    (1, (1, 1), 0, [(29, 18), (34, 20), (39, 22)], [(14, 18), (17, 23), (20, 28)],
     [(24, 19), (29, 21), (33, 25)], [(9, 19), (11, 25), (14, 30)]),
    (0, (2, 2), -1, [(29, 18), (35, 21), (40, 24)], [(14, 18), (9, 22), (4, 25)],
     [(24, 19), (29, 23), (34, 26)], [(9, 19), (4, 23), (-1, 27)]),
    (1, (1, 1), 0, [(29, 18), (29, 23), (27, 28)], [(14, 18), (10, 22), (12, 26)],
     [(24, 19), (24, 25), (22, 30)], [(9, 19), (4, 23), (7, 27)]),
]


def side(step, gallop=None):
    """The horse from the side, facing right. step 0 stands, 1 and 2 are the strides. With
    `gallop`, a pose of GALLOP: the frame is wider, for the tail and the legs."""
    g = Grid(50, 32, 5) if gallop else Grid(42, 32)
    b = -gallop[0] if gallop else 0 if step == 0 else -1   # the body rises in a stride
    up = lambda pts: [(x, y + b) for x, y in pts]
    hx, hy = gallop[1] if gallop else (0, 0)
    hd = lambda pts: [(x + hx, y + b + hy) for x, y in pts]   # the head and what is on it
    # The far legs: a little higher on the screen, and in the shade.
    f_far = {0: [(29, 18), (29, 23), (29, 28)], 1: [(29, 18), (27, 23), (25, 27)], 2: [(29, 18), (32, 22), (34, 26)]}[step]
    h_far = {0: [(14, 18), (13, 23), (14, 28)], 1: [(14, 18), (16, 22), (18, 26)], 2: [(14, 18), (11, 23), (10, 27)]}[step]
    far = set()
    if gallop:
        joint = lambda pts: [(pts[0][0], pts[0][1] + b)] + pts[1:]
        far |= swing(g, joint(gallop[3]), FAR, (3, 2.5, 2.5)).on
        far |= swing(g, joint(gallop[4]), FAR, (3.2, 2.5, 2.5), far).on
        # The tail flies behind her: thick at the rump, a thin tip.
        tip = gallop[2]
        tail = Mask().tube(up([(7, 11), (2, 10), (-2, 11), (-5, 12 + tip)]), (5, 4.2, 3.2, 1.5))
        g.stamp(tail, GOLD, under=(1, 0))
        g.put(up([(4, 10), (3, 10), (0, 11), (-1, 11)]), 'y', only='Y')
    else:
        leg(g, f_far, FAR, (3, 3, 3))
        leg(g, h_far, FAR, (3, 3, 3))
        # The tail: a thick tuft that hangs behind the rump.
        sway = {0: 0, 1: 1, 2: -1}[step]
        tail = Mask().poly(up([(7, 9), (4, 10), (1, 14), (0, 20), (1 + sway, 26), (3 + sway, 29), (5 + sway, 27), (5, 21), (6, 16), (8, 12)]))
        g.stamp(tail, GOLD, right=1, under=(2, 0))
        for x, y in ((2, 16), (2, 17), (3, 21), (3, 22), (2 + sway, 25)):
            g.put([(x, y + b)], 'y', only='Y')
    # Rump, barrel, chest and neck: one round form.
    body = Mask().ellipse(11.5, 14.5 + b, 6.5, 6.6).ellipse(18, 15.2 + b, 9, 5.6).ellipse(25, 14.5 + b, 5.6, 6.6)
    body.poly(up([(21, 11)]) + hd([(26, 3), (30, 2), (32, 8)]) + up([(31, 12), (30, 17), (23, 17)]))
    g.stamp(body, COAT, top=1, under=(4, 2), edge='K')
    # The ear, then the head: a round cheek and a long nose that drops to the muzzle.
    ear = Mask().pixels(hd([(30, 0), (29, 1), (30, 1), (31, 1), (29, 2), (30, 2), (31, 2), (30, 3), (31, 3)]))
    g.stamp(ear, COAT, right=1, edge='K')
    head = Mask().ellipse(31.5 + hx, 6.5 + b + hy, 4.3, 4.3).poly(hd([(31, 2), (35, 3), (39, 6), (41, 9), (41, 12), (39, 13), (35, 13), (32, 11)]))
    g.stamp(head, COAT, top=1, under=(2, 0))
    g.put(hd([(30, 11), (31, 12), (32, 12), (33, 13)]), 'g')                # under the jaw
    g.put(up([(29, 12), (29, 13), (29, 14), (28, 15), (28, 16)]), 'w', only='HW')   # the throat's shade on the chest
    g.put(up([(22, 12), (22, 13), (23, 14), (23, 15), (23, 16)]), 'w', only='HW')   # the shoulder
    g.put(up([(13, 11), (14, 12), (14, 13), (15, 14), (15, 15), (14, 16)]), 'w', only='HW')  # the thigh
    g.put(hd([(39, 10), (40, 10), (40, 11), (39, 11), (38, 11)]), 'P')      # muzzle
    g.put(hd([(40, 9)]), 'K')                                               # nostril
    g.put(hd([(38, 12), (39, 12)]), 'g')                                    # mouth
    g.put(hd([(34, 5), (34, 6)]), 'E')                                      # eye
    # The near legs.
    f_near = {0: [(24, 19), (24, 24), (24, 30)], 1: [(24, 19), (27, 23), (30, 28)], 2: [(24, 19), (22, 24), (20, 29)]}[step]
    h_near = {0: [(9, 19), (8, 24), (9, 30)], 1: [(9, 19), (7, 24), (5, 29)], 2: [(9, 19), (11, 23), (13, 28)]}[step]
    f_near[0] = (f_near[0][0], f_near[0][1] + b)
    h_near[0] = (h_near[0][0], h_near[0][1] + b)
    if gallop:
        hind = swing(g, joint(gallop[6]), COAT, (4.2, 3, 2.5), far)
        swing(g, joint(gallop[5]), COAT, (3.2, 2.5, 2.5), far | hind.on)
    else:
        leg(g, f_near, COAT, (4, 3, 3))
        leg(g, h_near, COAT, (5, 3, 3))
    # The mane: locks along the crest of the neck, behind the ear.
    mane = Mask().poly(hd([(26, 2), (29, 3), (28, 5), (27, 7)]) + up([(26, 10), (24, 12), (21, 13), (20, 10), (22, 9)]) + hd([(23, 6), (24, 3)]))
    g.stamp(mane, GOLD, left=1, edge='K')
    g.put(up([(26, 6), (25, 8), (24, 10), (23, 11)]), 'y', only='Y')
    g.put(hd([(32, 2), (33, 3)]), 'Y')                                      # forelock
    # Blanket, saddle and straps.
    blanket = Mask().rect(12, 9 + b, 21, 17 + b).clip(body)
    g.stamp(blanket, ('R', 'R', 'r', 'r'), right=1, edge='K')
    g.put([(x, 17 + b) for x in range(12, 22)], 'Y', only='Rr')
    saddle = Mask().rect(13, 9 + b, 20, 12 + b).pixels(up([(13, 8), (14, 8), (15, 8), (20, 8), (13, 7), (14, 7)]))
    g.stamp(saddle, ('L', 'S', 's', 's'), top=1, under=(1, 0), edge='K')
    g.put(up([(17, 13), (17, 14), (17, 15), (17, 16), (17, 17)]), 's')      # the stirrup's strap
    g.put(up([(16, 18), (17, 18), (18, 18), (16, 19), (18, 19), (16, 20), (17, 20), (18, 20)]), 'd')   # the stirrup
    g.line(21, 9 + b, 36 + hx, 8 + b + hy, 's')                             # reins
    g.put(hd([(36, 5), (36, 6), (36, 7), (37, 9), (37, 10), (37, 11), (37, 12)]), 's')   # bridle
    g.put(hd([(36, 8)]), 'Y')
    g.outline()
    return g


def front(step):
    """The horse from the front (she faces down). step 0 stands, 1 lifts one front leg, 2 is
    the gallop with her legs gathered under her."""
    g = Grid(24, 38)
    b = -step
    tuck = 2 if step == 2 else 0
    up = lambda pts: [(x, y + b) for x, y in pts]
    # The back and the rump, far away: seen from above.
    back = Mask().ellipse(12, 9.5 + b, 8, 8)
    g.stamp(back, COAT, top=1, left=2, right=2)
    blanket = Mask().rect(4, 5 + b, 19, 11 + b).clip(back)
    g.stamp(blanket, ('R', 'R', 'r', 'r'), left=1, right=1, edge='K')
    saddle = Mask().rect(8, 4 + b, 15, 8 + b).pixels(up([(x, 3) for x in range(9, 15)]))
    g.stamp(saddle, ('L', 'S', 's', 's'), top=1, left=1, right=1, edge='K')
    # The hind legs show between the front legs, in the shade.
    g.put([(x, y) for x in (9, 10, 13, 14) for y in range(27, 32 - tuck)], 'g')
    g.put([(x, y) for x in (9, 10, 13, 14) for y in (32 - tuck, 33 - tuck)], 'd')
    # Chest and shoulders, in the shade of the head.
    chest = Mask().ellipse(12, 22.5 + b, 8, 6.8)
    g.stamp(chest, ('W', 'w', 'g', 'g'), top=3, under=(2, 0), edge='K')
    lift, other = (0, 3, 5)[step], 5 if step == 2 else 0
    leg(g, [(7, 27 + b), (7, 31 - lift), (7, 36 - lift)], COAT, (4, 4, 4), edge='K')
    leg(g, [(17, 27 + b), (17, 31 - other), (17, 36 - other)], COAT, (4, 4, 4), edge='K')
    # The neck rises to the head; the mane lies on its crest.
    neck = Mask().poly(up([(8, 9), (16, 9), (17, 17), (7, 17)]))
    g.stamp(neck, COAT, left=1, right=1, edge='K')
    mane = Mask().rect(10, 8 + b, 13, 13 + b)
    g.stamp(mane, GOLD, left=1, edge='K')
    # The head: the forehead between the ears, the eyes at its sides, a long nose.
    left_ear = [(6, 10), (5, 11), (6, 11), (5, 12), (6, 12), (7, 12), (5, 13), (6, 13), (7, 13), (6, 14), (7, 14)]
    ears = Mask().pixels(up(left_ear + [(23 - x, y) for x, y in left_ear]))
    g.stamp(ears, COAT, edge='K')
    g.put(up([(6, 12), (17, 12)]), 'P')
    head = Mask().poly(up([(7, 15), (17, 15), (18, 18), (18, 22), (16, 25), (15, 29), (14, 31), (10, 31), (9, 29), (8, 25), (6, 22), (6, 18)]))
    g.stamp(head, COAT, top=1, left=1, right=1, under=(1, 0), edge='K')
    forelock = Mask().pixels(up([(10, 15), (11, 15), (12, 15), (13, 15), (10, 16), (11, 16), (12, 16), (13, 16),
                                 (11, 17), (12, 17), (13, 17), (11, 18), (12, 18), (12, 19)]))
    g.stamp(forelock, GOLD, left=1)
    g.put(up([(7, 20), (7, 21), (16, 20), (16, 21)]), 'E')                  # eyes
    g.put(up([(x, 24) for x in range(8, 16)]), 's')                         # the bridle's noseband
    g.put(up([(x, y) for x in range(10, 14) for y in (27, 28, 29)]), 'w', only='HW')   # muzzle
    g.put(up([(11, 30), (12, 30)]), 'P')
    g.put(up([(10, 28), (13, 28)]), 'K')                                    # nostrils
    g.outline()
    return g


def back(step):
    """The horse from behind (she faces up). step 0 stands, 1 lifts one hind leg, 2 is the
    gallop with her legs gathered under her."""
    g = Grid(24, 38)
    b = -step
    up = lambda pts: [(x, y + b) for x, y in pts]
    # The head, far away, with the ears; then the neck.
    ears = Mask().pixels(up([(8, 1), (7, 2), (8, 2), (7, 3), (8, 3), (9, 3), (15, 1), (15, 2), (16, 2), (14, 3), (15, 3), (16, 3)]))
    g.stamp(ears, COAT)
    head = Mask().ellipse(12, 6.5 + b, 5, 3.8)
    g.stamp(head, COAT, top=1, left=1, right=1)
    neck = Mask().poly(up([(9, 7), (15, 7), (16, 14), (8, 14)]))
    g.stamp(neck, COAT, left=1, right=1)
    # The hind legs.
    lift, other = (0, 3, 5)[step], 5 if step == 2 else 0
    leg(g, [(6, 25 + b), (6, 31 - lift), (6, 36 - lift)], COAT, (4, 4, 4))
    leg(g, [(18, 25 + b), (18, 31 - other), (18, 36 - other)], COAT, (4, 4, 4))
    # The back, wider toward the rump, and the round rump.
    body = Mask().poly(up([(7, 11), (17, 11), (19, 14), (20, 19), (20, 25), (4, 25), (4, 19), (5, 14)])).ellipse(12, 22.5 + b, 8.6, 6.6)
    g.stamp(body, COAT, top=1, under=(3, 1), left=1, right=1, edge='K')
    blanket = Mask().rect(3, 13 + b, 20, 19 + b).clip(body)
    g.stamp(blanket, ('R', 'R', 'r', 'r'), left=1, right=1, edge='K')
    g.put(up([(x, 19) for x in range(4, 20)]), 'Y', only='Rr')
    saddle = Mask().rect(8, 12 + b, 15, 17 + b).pixels(up([(x, 18) for x in range(9, 15)]))
    g.stamp(saddle, ('L', 'S', 's', 's'), top=1, left=1, right=1, under=(1, 0), edge='K')
    # The mane on the crest of the neck, between the ears.
    mane = Mask().rect(11, 3 + b, 12, 7 + b).rect(10, 8 + b, 13, 11 + b)
    g.stamp(mane, GOLD, right=1, edge='K')
    # The tail: a thick tuft that hangs from the top of the rump.
    sway = 0 if step == 0 else 1
    if step == 2:   # at a gallop it flies toward the viewer: it looks short
        tail = Mask().poly(up([(10, 20), (14, 20), (15, 24), (15, 28), (13, 31), (11, 31), (9, 28), (9, 24)]))
    else:
        tail = Mask().poly(up([(10, 20), (14, 20), (15, 24), (15 + sway, 30), (13 + sway, 34), (11 + sway, 34), (9 + sway, 30), (9, 24)]))
    g.stamp(tail, GOLD, right=1, under=(1, 0), edge='K')
    g.put(up([(11, 24), (11, 25), (12 + sway, 28), (12 + sway, 29)] + ([] if step == 2 else [(11 + sway, 31)])), 'y', only='Y')
    g.outline()
    return g


def icon():
    """The head, for the call tile of the item bar."""
    g = Grid(16, 16)
    neck = Mask().poly([(2, 15), (3, 9), (6, 4), (9, 3), (10, 8), (9, 12), (10, 15)])
    g.stamp(neck, COAT, right=1)
    head = Mask().ellipse(9, 5.6, 3.6, 3.6).poly([(8, 2), (11, 3), (14, 7), (15, 10), (13, 12), (10, 10), (8, 8)])
    g.stamp(head, COAT, top=1, under=(1, 0))
    g.put([(7, 0), (6, 1), (7, 1), (8, 1)], 'W')                            # ear
    mane = Mask().poly([(1, 15), (2, 9), (5, 4), (7, 2), (8, 3), (6, 6), (5, 9), (4, 15)])
    g.stamp(mane, GOLD, left=1, edge='K')
    g.put([(9, 2), (10, 2), (10, 3)], 'Y')                                  # forelock
    g.put([(13, 10), (14, 10), (13, 11)], 'P')                              # muzzle
    g.put([(14, 9)], 'K')                                                   # nostril
    g.put([(10, 5), (10, 6)], 'E')                                          # eye
    g.put([(12, 5), (12, 6), (12, 7), (11, 9), (11, 10)], 's')              # bridle
    g.outline()
    return g


FRAMES = [
    ('Side0', side(0)), ('Side1', side(1)), ('Side2', side(2)),
    ('SideG0', side(0, GALLOP[0])), ('SideG1', side(0, GALLOP[1])), ('SideG2', side(0, GALLOP[2])), ('SideG3', side(0, GALLOP[3])),
    ('Down0', front(0)), ('Down1', front(1)), ('DownG', front(2)),
    ('Up0', back(0)), ('Up1', back(1)), ('UpG', back(2)),
    ('Icon', icon()),
]


def write_header(path):
    out = []
    out.append('// The horse art: our own drawing, made by tools/horse_art.py. Each frame is a list of')
    out.append('// rows; a letter is a color of kHorseArt_Colors and a dot is empty. The side frames')
    out.append('// face right.')
    out.append('#ifndef ZELDA3_HORSE_ART_H_')
    out.append('#define ZELDA3_HORSE_ART_H_')
    out.append('')
    out.append('// The letters, in the order of the colors (24-bit RGB): her colors in the Light World,')
    out.append('// then those in the Dark World, where she is black.')
    out.append('static const char kHorseArt_Letters[] = "%s";' % ''.join(c for c, _, _ in PALETTE))
    out.append('static const uint32 kHorseArt_Colors[2][%d] = {' % len(PALETTE))
    for k in (1, 2):
        out.append('  { ' + ', '.join('0x%06x' % p[k] for p in PALETTE) + ' },')
    out.append('};')
    for name, g in FRAMES:
        out.append('')
        out.append('// %d x %d' % (g.w, g.h))
        out.append('static const char *const kHorseArt_%s[] = {' % name)
        for r in g.rows():
            out.append('  "%s",' % r)
        out.append('};')
    out.append('')
    out.append('#endif  // ZELDA3_HORSE_ART_H_')
    with open(path, 'w', newline='\n') as f:
        f.write('\n'.join(out) + '\n')


def preview(path, scale=6):
    """Both sets of colors: on the Light World's grass and on the Dark World's ground."""
    from PIL import Image
    pad = 4
    W = sum(g.w + pad for _, g in FRAMES) + pad
    H = max(g.h for _, g in FRAMES) + 2 * pad
    im = Image.new('RGB', (W, 2 * H), (72, 160, 72))
    im.paste((176, 168, 104), (0, H, W, 2 * H))
    for k in (1, 2):
        colors = {p[0]: p[k] for p in PALETTE}
        x0 = pad
        for _, g in FRAMES:
            for y in range(g.h):
                for x in range(g.w):
                    v = colors.get(g.px[y][x])
                    if v is not None:
                        im.putpixel((x0 + x, (k - 1) * H + pad + y), (v >> 16, v >> 8 & 255, v & 255))
            x0 += g.w + pad
    im.resize((W * scale, 2 * H * scale), Image.NEAREST).save(path)


if __name__ == '__main__':
    assert len(PALETTE) <= 15
    write_header(sys.argv[1])
    if len(sys.argv) > 2:
        preview(sys.argv[2])
