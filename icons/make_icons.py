#!/usr/bin/env python3
"""Draw the Nightreign Spectacles icons.

Big, chunky, high-contrast pictures a 5-year-old can tell apart at a glance:
every icon sits on a white round badge with a thick dark outline, so it pops
on the game's dark menus, and the picture inside uses the colour a kid would
expect (red heart, yellow lightning, orange fire, ...).

Outputs (all regenerated, all committed):
  icons/png/<name>.png   one 128x128 PNG per icon
  icons/atlas.png        all icons in one 1024x512 sheet (what the game loads)
  icons/atlas.txt        name x y w h, one line per icon (the sheet's layout)
  icons/legend.png       a printable "what does this picture mean" poster
                         (built-ins + the extra icons listed in icons/extra_icons.txt)
  builder/assets/        copies of atlas.png + atlas.txt (embedded in the installer)

Only needs Pillow.  python3 icons/make_icons.py
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

CELL = 128          # final icon size in the atlas
S = 4               # supersampling factor
W = CELL * S        # drawing canvas size
C = W / 2           # centre

INK = (30, 24, 40, 255)          # outline colour
BADGE = (255, 252, 240, 255)     # badge fill
OUT = 14 * S // 4 * 2            # outline width on the canvas (≈7px final... scaled)

# Order matters: it is the order of cells in the atlas (row-major, 8 per row).
ICONS = [
    "fire", "lightning", "frost", "holy", "magic", "poison", "rot", "blood",
    "sleep", "madness", "death", "ghost", "heart", "fp", "stamina", "sparkle",
    "wand", "bow", "hide", "coin", "shield", "muscle", "sword", "gift",
    "bad", "great", "superbad", "supergreat",
]

MEANING = {
    "fire": "Fire", "lightning": "Lightning", "frost": "Ice / frost",
    "holy": "Holy light", "magic": "Magic crystal", "poison": "Poison",
    "rot": "Scarlet rot", "blood": "Bleeding", "sleep": "Sleep",
    "madness": "Madness", "death": "Death", "ghost": "Ghost helpers",
    "heart": "Health (HP)", "fp": "Magic juice (FP)", "stamina": "Run more (stamina)",
    "sparkle": "Special power", "wand": "Spells", "bow": "Bows & throwing",
    "hide": "Sneaky", "coin": "Money & treasure", "shield": "Defense",
    "muscle": "Stronger stats", "sword": "Hit harder", "gift": "Free item at start",
    "bad": "BAD! (a curse)", "great": "GREAT pick!",
    "superbad": "VERY BAD!", "supergreat": "SUPER GREAT pick!",
}


def P(x, y):
    """Point in 0..1 unit space -> canvas pixels."""
    return (x * W, y * W)


def poly(d, pts, fill, outline=INK, width=None):
    pts = [P(x, y) for x, y in pts]
    w = OUT if width is None else width
    d.polygon(pts, fill=fill)
    if w:
        d.line(pts + [pts[0]], fill=outline, width=w, joint="curve")


def circle(d, cx, cy, r, fill, outline=INK, width=None):
    w = OUT if width is None else width
    box = [P(cx - r, cy - r), P(cx + r, cy + r)]
    d.ellipse([box[0][0], box[0][1], box[1][0], box[1][1]], fill=fill,
              outline=outline if w else None, width=w)


def badge(d, fill=BADGE):
    circle(d, 0.5, 0.5, 0.47, fill, width=int(OUT * 1.3))


def thick_line(d, pts, fill, width, outline=INK):
    pts = [P(x, y) for x, y in pts]
    d.line(pts, fill=outline, width=width + OUT, joint="curve")
    for p in (pts[0], pts[-1]):
        r = (width + OUT) / 2
        d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=outline)
    d.line(pts, fill=fill, width=width, joint="curve")
    for p in (pts[0], pts[-1]):
        r = width / 2
        d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], fill=fill)


def star_points(cx, cy, r_out, r_in, n=5, rot=-90):
    pts = []
    for i in range(n * 2):
        r = r_out if i % 2 == 0 else r_in
        a = math.radians(rot + i * 180 / n)
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def teardrop(d, cx, cy, r, tip, fill, shine=True):
    pts = [(cx, tip)]
    dist = cy - tip
    half = math.acos(min(0.999, r / dist))   # angle between down-axis... tangent
    # tangent points: angle from centre, measured from the upward direction
    a_start = -math.pi / 2 + half
    a_end = -math.pi / 2 - half + 2 * math.pi
    n = 60
    for i in range(n + 1):
        a = a_start + (a_end - a_start) * i / n
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    poly(d, pts, fill)
    if shine:
        circle(d, cx - r * 0.38, cy - r * 0.25, r * 0.18, (255, 255, 255, 200), width=0)


# --- the icons ---------------------------------------------------------------

def draw_fire(d):
    badge(d)
    outer = [(0.50, 0.12), (0.62, 0.30), (0.72, 0.28), (0.78, 0.48), (0.76, 0.66),
             (0.66, 0.82), (0.50, 0.88), (0.34, 0.82), (0.24, 0.66), (0.24, 0.48),
             (0.32, 0.36), (0.38, 0.44), (0.42, 0.26)]
    poly(d, outer, (255, 96, 20, 255))
    inner = [(0.52, 0.40), (0.60, 0.54), (0.64, 0.66), (0.58, 0.78), (0.50, 0.81),
             (0.42, 0.78), (0.37, 0.67), (0.40, 0.56), (0.46, 0.60)]
    poly(d, inner, (255, 214, 40, 255), width=0)


def draw_lightning(d):
    badge(d)
    bolt = [(0.58, 0.10), (0.26, 0.54), (0.46, 0.54), (0.38, 0.90), (0.74, 0.42),
            (0.54, 0.42), (0.64, 0.10)]
    poly(d, bolt, (255, 222, 0, 255))


def draw_frost(d):
    badge(d, (225, 245, 255, 255))
    col = (40, 160, 255, 255)
    for k in range(6):
        a = math.radians(k * 60 - 90)
        x2, y2 = 0.5 + 0.34 * math.cos(a), 0.5 + 0.34 * math.sin(a)
        thick_line(d, [(0.5, 0.5), (x2, y2)], col, 9 * S)
        for side in (-1, 1):
            b = a + side * math.radians(40)
            mx, my = 0.5 + 0.22 * math.cos(a), 0.5 + 0.22 * math.sin(a)
            thick_line(d, [(mx, my), (mx + 0.10 * math.cos(b), my + 0.10 * math.sin(b))], col, 7 * S)
    circle(d, 0.5, 0.5, 0.07, (255, 255, 255, 255))


def draw_holy(d):
    badge(d)
    gold = (255, 190, 0, 255)
    for k in range(8):
        a = math.radians(k * 45 - 90)
        tri = [(0.5 + 0.43 * math.cos(a), 0.5 + 0.43 * math.sin(a)),
               (0.5 + 0.22 * math.cos(a + 0.36), 0.5 + 0.22 * math.sin(a + 0.36)),
               (0.5 + 0.22 * math.cos(a - 0.36), 0.5 + 0.22 * math.sin(a - 0.36))]
        poly(d, tri, gold, width=OUT // 2)
    circle(d, 0.5, 0.5, 0.23, (255, 222, 60, 255))
    circle(d, 0.43, 0.43, 0.06, (255, 255, 255, 220), width=0)


def draw_magic(d):
    badge(d)
    gem = [(0.50, 0.12), (0.76, 0.40), (0.50, 0.88), (0.24, 0.40)]
    poly(d, gem, (60, 110, 255, 255))
    poly(d, [(0.50, 0.12), (0.62, 0.40), (0.50, 0.88), (0.38, 0.40)], (130, 190, 255, 255), width=OUT // 2)
    poly(d, [(0.24, 0.40), (0.76, 0.40), (0.50, 0.46)], (180, 220, 255, 255), width=OUT // 2)
    for (x, y, r) in [(0.20, 0.20, 0.05), (0.80, 0.70, 0.04)]:
        poly(d, star_points(x, y, r * 1.6, r * 0.5, 4, -90), (255, 255, 255, 255), width=OUT // 2)


def draw_poison(d):
    badge(d, (230, 255, 225, 255))
    teardrop(d, 0.50, 0.60, 0.24, 0.12, (60, 200, 60, 255))
    for (x, y, r) in [(0.24, 0.30, 0.06), (0.76, 0.26, 0.05), (0.80, 0.46, 0.035)]:
        circle(d, x, y, r, (120, 230, 100, 255), width=OUT // 2)


def draw_rot(d):
    badge(d)
    # a red toadstool
    poly(d, [(0.42, 0.52), (0.58, 0.52), (0.62, 0.84), (0.38, 0.84)], (250, 235, 210, 255))
    cap = []
    for i in range(41):
        a = math.pi + math.pi * i / 40
        cap.append((0.5 + 0.34 * math.cos(a), 0.56 + 0.36 * math.sin(a)))
    poly(d, cap, (230, 40, 70, 255))
    for (x, y, r) in [(0.36, 0.42, 0.05), (0.52, 0.32, 0.06), (0.66, 0.44, 0.045)]:
        circle(d, x, y, r, (255, 255, 255, 255), width=0)


def draw_blood(d):
    badge(d)
    teardrop(d, 0.50, 0.60, 0.25, 0.10, (215, 0, 30, 255))


def draw_sleep(d):
    badge(d, (235, 228, 255, 255))
    # crescent moon
    moon = Image.new("L", (W, W), 0)
    md = ImageDraw.Draw(moon)
    md.ellipse([P(0.16, 0.24)[0], P(0.16, 0.24)[1], P(0.64, 0.24 + 0.48)[0], P(0.64, 0.72)[1]], fill=255)
    md.ellipse([P(0.30, 0.16)[0], P(0.30, 0.16)[1], P(0.74, 0.60)[0], P(0.74, 0.60)[1]], fill=0)
    edge = moon.filter(__import__("PIL.ImageFilter", fromlist=["MaxFilter"]).MaxFilter(OUT // 2 * 2 + 1))
    d._image.paste(INK, (0, 0), edge)
    d._image.paste((150, 100, 240, 255), (0, 0), moon)
    # Z z
    for (x, y, s) in [(0.62, 0.30, 0.16), (0.76, 0.52, 0.11)]:
        z = [(x, y), (x + s, y), (x, y + s), (x + s, y + s)]
        thick_line(d, z, (150, 100, 240, 255), int(8 * S * s / 0.16))


def draw_madness(d):
    badge(d)
    pts = []
    for i in range(200):
        t = i / 199
        a = t * math.pi * 5.0
        r = 0.04 + 0.32 * t
        pts.append((0.5 + r * math.cos(a), 0.5 + r * math.sin(a)))
    thick_line(d, pts, (255, 150, 0, 255), 11 * S)


def draw_death(d):
    badge(d, (220, 220, 225, 255))
    circle(d, 0.5, 0.44, 0.27, (255, 255, 255, 255))
    poly(d, [(0.36, 0.60), (0.64, 0.60), (0.62, 0.80), (0.38, 0.80)], (255, 255, 255, 255))
    circle(d, 0.40, 0.45, 0.075, INK, width=0)
    circle(d, 0.60, 0.45, 0.075, INK, width=0)
    poly(d, [(0.50, 0.54), (0.46, 0.62), (0.54, 0.62)], INK, width=0)
    for x in (0.44, 0.50, 0.56):
        thick_line(d, [(x, 0.68), (x, 0.78)], INK, 3 * S, outline=INK)


def draw_ghost(d):
    badge(d, (225, 235, 255, 255))
    body = []
    for i in range(31):
        a = math.pi + math.pi * i / 30
        body.append((0.5 + 0.26 * math.cos(a), 0.44 + 0.26 * math.sin(a)))
    body += [(0.76, 0.80), (0.67, 0.72), (0.58, 0.82), (0.50, 0.73), (0.42, 0.82), (0.33, 0.72), (0.24, 0.80)]
    poly(d, body, (255, 255, 255, 255))
    circle(d, 0.42, 0.44, 0.05, INK, width=0)
    circle(d, 0.58, 0.44, 0.05, INK, width=0)
    circle(d, 0.50, 0.58, 0.04, INK, width=0)


def heart_points(cx, cy, s, n=80):
    pts = []
    for i in range(n):
        t = 2 * math.pi * i / n
        x = 16 * math.sin(t) ** 3
        y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
        pts.append((cx + x * s, cy - y * s))
    return pts


def draw_heart(d):
    badge(d)
    poly(d, heart_points(0.5, 0.50, 0.020), (235, 20, 60, 255))
    circle(d, 0.38, 0.40, 0.05, (255, 255, 255, 210), width=0)


def draw_fp(d):
    badge(d)
    # a round potion bottle full of blue
    poly(d, [(0.42, 0.14), (0.58, 0.14), (0.58, 0.34), (0.42, 0.34)], (200, 150, 100, 255))
    circle(d, 0.5, 0.60, 0.27, (40, 120, 255, 255))
    poly(d, [(0.43, 0.30), (0.57, 0.30), (0.57, 0.38), (0.43, 0.38)], (40, 120, 255, 255), width=0)
    thick_line(d, [(0.43, 0.30), (0.43, 0.38)], INK, 1)
    circle(d, 0.40, 0.54, 0.06, (255, 255, 255, 210), width=0)


def draw_stamina(d):
    badge(d, (230, 255, 225, 255))
    # a green running shoe
    shoe = [(0.20, 0.66), (0.24, 0.40), (0.40, 0.38), (0.50, 0.52), (0.72, 0.58),
            (0.82, 0.66), (0.82, 0.74), (0.20, 0.74)]
    poly(d, shoe, (40, 190, 80, 255))
    poly(d, [(0.20, 0.70), (0.82, 0.70), (0.82, 0.76), (0.20, 0.76)], (255, 255, 255, 255))
    for x in (0.10, 0.06):
        pass
    # speed lines
    for y in (0.40, 0.52):
        thick_line(d, [(0.08, y + 0.06), (0.16, y + 0.06)], (40, 190, 80, 255), 5 * S)


def draw_sparkle(d):
    badge(d)
    poly(d, star_points(0.46, 0.52, 0.34, 0.09, 4, -90), (190, 80, 255, 255))
    poly(d, star_points(0.76, 0.26, 0.12, 0.035, 4, -90), (255, 120, 220, 255))
    poly(d, star_points(0.24, 0.24, 0.08, 0.025, 4, -90), (90, 200, 255, 255))


def draw_wand(d):
    badge(d)
    thick_line(d, [(0.26, 0.78), (0.58, 0.42)], (130, 70, 30, 255), 12 * S)
    poly(d, star_points(0.64, 0.34, 0.20, 0.08, 5, -90), (255, 120, 220, 255))
    for (x, y) in [(0.30, 0.30), (0.82, 0.62)]:
        circle(d, x, y, 0.035, (190, 80, 255, 255), width=OUT // 2)


def draw_bow(d):
    badge(d)
    # bullseye target with an arrow in it
    for r, col in [(0.33, (230, 30, 40, 255)), (0.24, (255, 255, 255, 255)),
                   (0.15, (230, 30, 40, 255)), (0.06, (255, 255, 255, 255))]:
        circle(d, 0.5, 0.5, r, col)
    thick_line(d, [(0.50, 0.50), (0.86, 0.14)], (120, 70, 30, 255), 6 * S)
    poly(d, [(0.80, 0.10), (0.92, 0.08), (0.90, 0.20)], (60, 180, 255, 255), width=OUT // 2)


def draw_hide(d):
    badge(d, (225, 225, 235, 255))
    # a black "sneaky" eye mask, like a cartoon robber
    mask = []
    for i in range(41):
        t = i / 40
        x = 0.14 + 0.72 * t
        mask.append((x, 0.40 - 0.07 * math.sin(math.pi * t) + 0.05 * math.sin(2 * math.pi * t) ** 2))
    for i in range(41):
        t = 1 - i / 40
        x = 0.14 + 0.72 * t
        dip = 0.06 * math.exp(-((t - 0.5) / 0.08) ** 2)
        mask.append((x, 0.62 - dip + 0.02 * math.sin(math.pi * t)))
    poly(d, mask, (40, 36, 52, 255), width=OUT // 2)
    for cx in (0.34, 0.66):
        circle(d, cx, 0.50, 0.075, (255, 255, 255, 255), width=0)
        circle(d, cx + 0.02, 0.51, 0.035, INK, width=0)
    # ribbon ends
    poly(d, [(0.14, 0.46), (0.06, 0.40), (0.08, 0.58)], (40, 36, 52, 255), width=OUT // 2)
    poly(d, [(0.86, 0.46), (0.94, 0.40), (0.92, 0.58)], (40, 36, 52, 255), width=OUT // 2)


def draw_coin(d):
    badge(d)
    circle(d, 0.5, 0.5, 0.33, (255, 196, 20, 255))
    circle(d, 0.5, 0.5, 0.24, (255, 220, 80, 255), width=OUT // 2)
    poly(d, star_points(0.5, 0.5, 0.15, 0.065, 5, -90), (255, 170, 0, 255), width=OUT // 2)
    circle(d, 0.38, 0.36, 0.05, (255, 255, 255, 220), width=0)


def draw_shield(d):
    badge(d)
    sh = [(0.50, 0.12), (0.80, 0.22), (0.78, 0.50), (0.68, 0.70), (0.50, 0.88),
          (0.32, 0.70), (0.22, 0.50), (0.20, 0.22)]
    poly(d, sh, (40, 110, 230, 255))
    inner = [(0.50, 0.22), (0.70, 0.29), (0.68, 0.50), (0.60, 0.65), (0.50, 0.76)]
    poly(d, inner + [(0.50, 0.22)], (120, 180, 255, 255), width=0)
    thick_line(d, [(0.50, 0.20), (0.50, 0.78)], (255, 215, 60, 255), 5 * S)
    thick_line(d, [(0.28, 0.40), (0.72, 0.40)], (255, 215, 60, 255), 5 * S)


def draw_muscle(d):
    badge(d)
    # dumbbell
    gray = (110, 115, 130, 255)
    thick_line(d, [(0.28, 0.5), (0.72, 0.5)], (190, 190, 200, 255), 8 * S)
    for x in (0.20, 0.72):
        poly(d, [(x, 0.30), (x + 0.08, 0.30), (x + 0.08, 0.70), (x, 0.70)], gray)
    for x in (0.12, 0.80):
        poly(d, [(x, 0.38), (x + 0.08, 0.38), (x + 0.08, 0.62), (x, 0.62)], gray)


def draw_sword(d):
    badge(d)
    blade = [(0.78, 0.14), (0.86, 0.14), (0.86, 0.22), (0.44, 0.64), (0.36, 0.56)]
    poly(d, blade, (215, 225, 240, 255))
    thick_line(d, [(0.30, 0.50), (0.50, 0.70)], (255, 190, 30, 255), 8 * S)   # guard
    thick_line(d, [(0.38, 0.62), (0.22, 0.78)], (140, 80, 40, 255), 8 * S)    # grip
    circle(d, 0.19, 0.81, 0.05, (255, 190, 30, 255))                          # pommel


def draw_gift(d):
    badge(d)
    poly(d, [(0.22, 0.42), (0.78, 0.42), (0.78, 0.82), (0.22, 0.82)], (235, 40, 70, 255))
    poly(d, [(0.18, 0.32), (0.82, 0.32), (0.82, 0.44), (0.18, 0.44)], (255, 80, 110, 255))
    poly(d, [(0.45, 0.32), (0.55, 0.32), (0.55, 0.82), (0.45, 0.82)], (255, 215, 40, 255))
    for side in (-1, 1):
        loop = [(0.50, 0.32), (0.50 + side * 0.20, 0.14), (0.50 + side * 0.24, 0.28)]
        poly(d, loop, (255, 215, 40, 255))


def draw_bad(d):
    circle(d, 0.5, 0.5, 0.47, (225, 20, 30, 255), width=int(OUT * 1.3))
    thick_line(d, [(0.30, 0.30), (0.70, 0.70)], (255, 255, 255, 255), 16 * S)
    thick_line(d, [(0.70, 0.30), (0.30, 0.70)], (255, 255, 255, 255), 16 * S)


def draw_great(d):
    # no badge: a big gold star is the whole icon
    poly(d, star_points(0.5, 0.54, 0.47, 0.20, 5, -90), (255, 205, 0, 255), width=int(OUT * 1.3))
    poly(d, star_points(0.5, 0.54, 0.30, 0.13, 5, -90), (255, 236, 110, 255), width=0)
    circle(d, 0.40, 0.42, 0.05, (255, 255, 255, 230), width=0)


# three of the "bad" / "great" pictures in one: a triangle of them
TRIO = [(0.5, 0.29), (0.27, 0.70), (0.73, 0.70)]


def draw_superbad(d):
    for cx, cy in TRIO:
        circle(d, cx, cy, 0.265, (225, 20, 30, 255), width=OUT)
        k = 0.115
        thick_line(d, [(cx - k, cy - k), (cx + k, cy + k)], (255, 255, 255, 255), 9 * S)
        thick_line(d, [(cx + k, cy - k), (cx - k, cy + k)], (255, 255, 255, 255), 9 * S)


def draw_supergreat(d):
    # no badge, like "great": three gold stars are the whole icon
    for cx, cy in TRIO:
        cy += 0.02
        poly(d, star_points(cx, cy, 0.30, 0.125, 5, -90), (255, 205, 0, 255), width=OUT)
        poly(d, star_points(cx, cy, 0.19, 0.08, 5, -90), (255, 236, 110, 255), width=0)
        circle(d, cx - 0.055, cy - 0.06, 0.028, (255, 255, 255, 230), width=0)


def render(name):
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    globals()["draw_" + name](d)
    return img.resize((CELL, CELL), Image.LANCZOS)


def font(size):
    for f in ["/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
              "C:/Windows/Fonts/arialbd.ttf", "/Library/Fonts/Arial Bold.ttf"]:
        if os.path.exists(f):
            return ImageFont.truetype(f, size)
    return ImageFont.load_default()


def load_extra_icons(here):
    """(name, label) pairs written by make_extra_icons.py; none if it never ran."""
    path = os.path.join(here, "extra_icons.txt")
    if not os.path.exists(path):
        return []
    out = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if line and not line.startswith("#"):
                name, label = line.split("\t", 1)
                out.append((name, label))
    return out


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    os.makedirs(os.path.join(here, "png"), exist_ok=True)
    cols = 8
    rows = math.ceil(len(ICONS) / cols)
    atlas = Image.new("RGBA", (cols * CELL, 512 if rows <= 4 else rows * CELL), (0, 0, 0, 0))
    layout = []
    imgs = {}
    for i, name in enumerate(ICONS):
        im = render(name)
        imgs[name] = im
        im.save(os.path.join(here, "png", name + ".png"))
        x, y = (i % cols) * CELL, (i // cols) * CELL
        atlas.paste(im, (x, y))
        layout.append(f"{name} {x} {y} {CELL} {CELL}")
    assets = os.path.join(here, "..", "builder", "assets")
    os.makedirs(assets, exist_ok=True)
    for folder in (here, assets):
        atlas.save(os.path.join(folder, "atlas.png"))
        with open(os.path.join(folder, "atlas.txt"), "w", newline="\n") as f:
            f.write("\n".join(layout) + "\n")

    # printable legend poster for the kids (and the grown-ups): the built-ins,
    # then the extra icons from make_extra_icons.py (mod/my-icons)
    meaning = dict(MEANING)
    names = list(ICONS)
    for name, label in load_extra_icons(here):
        imgs[name] = Image.open(os.path.join(here, "..", "mod", "my-icons", name + ".png")).convert("RGBA")
        meaning[name] = label
        names.append(name)
    big = 160
    lc, lr = 4, math.ceil(len(names) / 4)
    pw, ph = lc * 300, 140 + lr * (big + 70)
    poster = Image.new("RGB", (pw, ph), (24, 22, 34))
    pd = ImageDraw.Draw(poster)
    pd.text((pw // 2, 60), "Nightreign Spectacles - what the pictures mean", fill=(255, 255, 255),
            font=font(40), anchor="mm")
    for i, name in enumerate(names):
        x = (i % lc) * 300 + 150
        y = 140 + (i // lc) * (big + 70)
        im = imgs[name].resize((big, big), Image.LANCZOS)
        poster.paste(im, (x - big // 2, y), im)
        pd.text((x, y + big + 22), meaning[name], fill=(255, 240, 200), font=font(24), anchor="mm")
    poster.save(os.path.join(here, "legend.png"))
    print(f"{len(ICONS)} icons -> icons/png, icons/atlas.png ({atlas.size[0]}x{atlas.size[1]}), "
          f"icons/legend.png ({len(names)} pictures)",
          file=sys.stderr)


if __name__ == "__main__":
    main()
