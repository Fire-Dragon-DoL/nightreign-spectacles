#!/usr/bin/env python3
"""Draw the extra Nightreign Spectacles icons (the ones beyond the 26 built-ins).

Same look as icons/make_icons.py (cream badge, thick dark outline), but drawn
as SVG and rendered with rsvg-convert, 4x supersampled.

Outputs (all regenerated, all committed):
  mod/my-icons/<name>.png   one 128x128 PNG per icon. Shipped in the zip's
                            my-icons folder, so spectacles-builder.exe adds
                            them as new icons usable in effects.csv/powers.csv
  icons/extra_icons.txt     name<TAB>legend label, read by make_icons.py to
                            add these icons to the legend poster

Needs Pillow + rsvg-convert.  python3 icons/make_extra_icons.py
"""
import os, subprocess, sys, tempfile
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "mod", "my-icons")

D = "#1E1828"          # outline
CREAM = "#FFFCF0"      # badge
SW = 4.5               # outline width

def svg(body):
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="0 0 128 128">
<g stroke="{D}" stroke-width="{SW}" stroke-linejoin="round" stroke-linecap="round">
<defs><clipPath id="c"><circle cx="64" cy="64" r="58"/></clipPath></defs>
<circle cx="64" cy="64" r="59.5" fill="{CREAM}" stroke="none"/>
<g clip-path="url(#c)">{body}</g>
<circle cx="64" cy="64" r="59.5" fill="none" stroke-width="6"/>
</g></svg>'''

# ---------- building blocks ----------
def flame(tx, ty, s):
    return f'''<g transform="translate({tx} {ty}) scale({s})">
<path fill="#FF6014" d="M20 1 C27 9 35 14 34 25 C33 34 27 39 20 39 C12 39 6 33 6 25 C6 18 11 15 12 8 C15 12 16 15 16.5 18 C19 12 20 7 20 1Z"/>
<path fill="#FFD628" stroke="none" d="M20 17 C24 22 28 25 27 30 C26 34 23 36 20 36 C16 36 13 33 13 30 C13 26 17 24 20 17Z"/></g>'''

def bolt(tx, ty, s):
    return f'''<g transform="translate({tx} {ty}) scale({s})">
<path fill="#FFE135" d="M25 1 L7 23 L18 23 L13 39 L33 15 L22 15 L28 1Z"/></g>'''

def crystal(tx, ty, s):
    return f'''<g transform="translate({tx} {ty}) scale({s})">
<path fill="#7DB8FF" d="M20 1 L34 18 L20 39 L6 18Z"/>
<path fill="#2E6BE6" stroke="none" d="M20 1 L20 39 L6 18Z"/>
<path fill="none" stroke-width="2.5" d="M6 18 L34 18"/></g>'''

def sun(tx, ty, s):
    rays = "".join(
        f'<path fill="#F2B51C" stroke-width="3" transform="rotate({a} 20 20)" d="M20 1 L24 9 L16 9Z"/>'
        for a in range(0, 360, 45))
    return f'''<g transform="translate({tx} {ty}) scale({s})">{rays}
<circle cx="20" cy="20" r="9.5" fill="#FFE135"/></g>'''

def sword(blade="#D7DCE4"):
    # vertical sword, tip at top (64,18), pommel at (64,119)
    return f'''<path fill="{blade}" d="M57.5 92 L57.5 30 L64 17 L70.5 30 L70.5 92Z"/>
<path fill="none" stroke="#FFFFFF" stroke-width="2.5" d="M61 34 L61 86"/>
<rect x="45" y="91" width="38" height="9" rx="4" fill="#F2B51C"/>
<rect x="59.5" y="100" width="9" height="15" rx="2" fill="#8B5A2B"/>
<circle cx="64" cy="119" r="5" fill="#F2B51C"/>'''

def sword_flames():
    return '''<path fill="#FF6014" d="M64 2 C72 12 70 20 80 26 C90 34 82 44 90 52 C98 62 88 72 94 82 L92 96 L36 96 L34 82 C40 72 30 62 38 52 C46 44 38 34 48 26 C58 20 56 12 64 2Z"/>
<path fill="#FFD628" stroke="none" d="M64 14 C70 24 70 30 78 38 C84 48 78 56 82 66 L82 92 L46 92 L46 66 C50 56 44 48 50 38 C58 30 58 24 64 14Z"/>'''

def flaming_sword():
    return sword_flames() + sword()

def arm(fill="#F6B37E"):
    return f'''<path fill="{fill}" d="M22 106 C16 86 20 64 28 46 L56 46 C56 58 57 65 60 71 C66 50 94 44 106 62 C112 72 112 90 110 106 Z"/>
<path fill="none" stroke-width="3" d="M64 80 C70 72 80 70 88 72"/>
<path fill="#FFFFFF" fill-opacity="0.55" stroke="none" d="M72 58 C80 53 92 54 98 61 C90 59 81 60 75 63Z"/>
<rect x="20" y="12" width="42" height="38" rx="13" fill="{fill}"/>
<path fill="none" stroke-width="3" d="M62 24 C54 24 50 27 50 31"/>
<path fill="none" stroke-width="3" d="M62 36 C54 36 50 39 50 43"/>
<path fill="none" stroke-width="3" d="M30 22 C36 17 44 18 48 24"/>'''

def shield():
    return f'''<path fill="#2E7BE6" d="M64 30 L92 40 C92 66 82 84 64 96 C46 84 36 66 36 40Z"/>
<path fill="#FFD628" d="M60.5 38 L67.5 38 L67.5 52 L81 52 L81 59 L67.5 59 L67.5 86 L60.5 86 L60.5 59 L47 59 L47 52 L60.5 52Z"/>'''

def potion(tx, ty, s, col="#2E7BE6"):
    return f'''<g transform="translate({tx} {ty}) scale({s})">
<rect x="15" y="2" width="10" height="9" rx="2" fill="#C68A4E"/>
<rect x="14" y="10" width="12" height="9" rx="1.5" fill="{col}"/>
<circle cx="20" cy="29" r="12.5" fill="{col}"/>
<circle cx="15" cy="25" r="3.5" fill="#FFFFFF" fill-opacity="0.8" stroke="none"/></g>'''

import math
def book(tx, ty, s):
    return f'''<g transform="translate({tx} {ty}) scale({s})">
<path fill="#7B3FD0" d="M2 12 L20 16 L38 12 L38 36 L20 40 L2 36Z"/>
<path fill="#FFFFFF" d="M5 8 C11 7 16 9 20 13 L20 36 C16 33 11 31 5 32Z"/>
<path fill="#FFFFFF" d="M35 8 C29 7 24 9 20 13 L20 36 C24 33 29 31 35 32Z"/>
<path fill="#FF5FC8" stroke-width="2" d="M28 15 L29.6 19 L33.5 19.3 L30.5 21.8 L31.5 25.8 L28 23.6 L24.5 25.8 L25.5 21.8 L22.5 19.3 L26.4 19Z"/>
<path fill="none" stroke-width="2.2" d="M9 17 L16 18.5 M9 22 L16 23.5 M9 27 L15 28"/></g>'''

def orb(cx=64, cy=64, R=46):
    def pt(r, a):
        a = math.radians(a)
        return f"{cx + r*math.cos(a):.1f} {cy + r*math.sin(a):.1f}"
    out = ""
    for t, col in ((-90, "#FF6014"), (30, "#2E7BE6"), (150, "#FFD628")):
        out += (f'<path fill="{col}" d="M{cx} {cy} Q{pt(R*0.8, t+105)} {pt(R, t)} '
                f'A{R} {R} 0 0 1 {pt(R, t+120)} Q{pt(R*0.8, t+225)} {cx} {cy}Z"/>')
    out += f'<circle cx="{cx}" cy="{cy}" r="{R}" fill="none"/>'
    out += f'<circle cx="{cx}" cy="{cy}" r="{R*0.17:.1f}" fill="#FFFFFF"/>'
    out += f'<path fill="#FFFFFF" fill-opacity="0.6" stroke="none" d="M{cx-R*0.62:.1f} {cy-R*0.25:.1f} C{cx-R*0.6:.1f} {cy-R*0.6:.1f} {cx-R*0.3:.1f} {cy-R*0.78:.1f} {cx:.1f} {cy-R*0.8:.1f} C{cx-R*0.3:.1f} {cy-R*0.62:.1f} {cx-R*0.5:.1f} {cy-R*0.45:.1f} {cx-R*0.62:.1f} {cy-R*0.25:.1f}Z"/>'
    return out

def heart(tx, ty, s):
    return f'''<g transform="translate({tx} {ty}) scale({s})">
<path fill="#E8173A" d="M20 37 C6 27 2 19 2 13 C2 6 7 2 12.5 2 C16 2 19 4.5 20 8 C21 4.5 24 2 27.5 2 C33 2 38 6 38 13 C38 19 34 27 20 37Z"/>
<circle cx="11" cy="11" r="3.5" fill="#FFFFFF" fill-opacity="0.85" stroke="none"/></g>'''

def wand():
    # vertical wand, star at top, centred like sword()
    return '''<rect x="59" y="44" width="10" height="74" rx="4" fill="#8B5A2B"/>
<path fill="#FF5FC8" d="M64 10 L70.5 26 L87.5 27.2 L74.4 38 L78.5 54.5 L64 45.4 L49.5 54.5 L53.6 38 L40.5 27.2 L57.5 26Z"/>
<circle cx="59" cy="28" r="3" fill="#FFFFFF" stroke="none"/>'''

# ---------- the 8 icons ----------
ICONS = {}

ICONS["affinity"] = ("Affinity attack (magic swirl)", orb())

ARM = f'<g transform="translate(66 68) scale(0.86) translate(-64 -60)">{arm()}</g>'
ICONS["strongarm"] = ("Physical attack (strong arm)", ARM)

ICONS["tank"] = ("Poise (little tank)", '''
<rect x="18" y="74" width="92" height="28" rx="14" fill="#5E626E"/>
<circle cx="33" cy="88" r="6" fill="#B8BDC7"/><circle cx="52" cy="88" r="6" fill="#B8BDC7"/>
<circle cx="76" cy="88" r="6" fill="#B8BDC7"/><circle cx="95" cy="88" r="6" fill="#B8BDC7"/>
<path fill="#4CAF50" d="M24 75 L33 60 L97 60 L104 75Z"/>
<rect x="76" y="45" width="36" height="9" rx="3" fill="#3E8E41"/>
<path fill="#3E8E41" d="M42 61 C42 46 50 39 62 39 C74 39 82 46 82 61Z"/>
<circle cx="56" cy="48" r="3" fill="#FFFFFF" fill-opacity="0.7" stroke="none"/>''')

ICONS["flamesword"] = ("Skill attack (flaming sword)",
    f'<g transform="translate(64 64) rotate(42) scale(0.80) translate(-64 -62)">{flaming_sword()}</g>')

ICONS["cheapskill"] = ("Cheaper skill (magic juice + sword)",
    potion(22, 20, 1.85)
    + f'<g transform="translate(93 37) rotate(42) scale(0.48) translate(-64 -62)">{flaming_sword()}</g>')

def fan(angles, scale):
    return "".join(
        f'<g transform="translate(64 112) rotate({a}) scale({scale}) translate(-64 -112)">{sword()}</g>'
        for a in angles)

ICONS["comboattack"] = ("Combo attack (3 swords)",
    f'<g transform="translate(0 -6)">{fan([-38, 38, 0], 0.86)}</g>')

ICONS["combodefense"] = ("Combo defense (2 swords + shield)",
    f'<g transform="translate(0 -6)">{fan([-46, 46], 0.88)}</g>'
    + f'<g transform="translate(64 74) scale(0.80) translate(-64 -63)">{shield()}</g>')

ICONS["cheapspell"] = ("Cheaper spells (juice + book)",
    potion(22, 20, 1.85) + book(70, 14, 0.95))

ICONS["healthyattack"] = ("Attack at full HP",
    orb(54, 74, 34)
    + f'<g transform="translate(54 74) rotate(38) scale(0.66) translate(-64 -66)">{sword()}</g>'
    + heart(72, 17, 0.88))

def arrow():
    # pointing down, centred on 0,0
    return '''<rect x="-3.5" y="-36" width="7" height="58" rx="2" fill="#8B5A2B"/>
<path fill="#C9CED8" d="M0 40 L-10 18 L10 18Z"/>
<path fill="#E8173A" d="M-3.5 -36 L-11 -44 L-11 -30 L-3.5 -22Z"/>
<path fill="#E8173A" d="M3.5 -36 L11 -44 L11 -30 L3.5 -22Z"/>'''

def bar(y=92, fill=0.62):
    w = 84
    return (f'<rect x="22" y="{y}" width="{w}" height="18" rx="9" fill="#3A3545"/>'
            f'<rect x="26" y="{y+4}" width="{(w-8)*fill:.1f}" height="10" rx="5" fill="#4CD964" stroke="none"/>')

def drop(tx, ty, s, col="#3CC23C"):
    return f'''<g transform="translate({tx} {ty}) scale({s})">
<path fill="{col}" d="M20 2 C28 14 36 21 36 28 C36 35.5 29 40 20 40 C11 40 4 35.5 4 28 C4 21 12 14 20 2Z"/>
<circle cx="13" cy="28" r="3.5" fill="#FFFFFF" fill-opacity="0.8" stroke="none"/></g>'''

def red_plus(cx, cy, r):
    a, b = r*0.28, r*0.72
    return (f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="#FFFFFF"/>'
            f'<path fill="#E8173A" stroke-width="3" d="M{cx-a} {cy-b} H{cx+a} V{cy-a} H{cx+b} V{cy+a} H{cx+a} V{cy+b} H{cx-a} V{cy+a} H{cx-b} V{cy-a} H{cx-a}Z"/>')

def clock(cx, cy, r):
    return (f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="#FFFFFF"/>'
            f'<path fill="none" stroke-width="4" d="M{cx} {cy-r*0.6} L{cx} {cy} L{cx+r*0.5} {cy+r*0.2}"/>'
            f'<circle cx="{cx}" cy="{cy}" r="2.5" fill="{D}" stroke="none"/>')

def burst(cx, cy, r1, r2, n=8, col="#FFB020"):
    pts = []
    for i in range(n*2):
        r = r2 if i % 2 == 0 else r1
        a = math.radians(-90 + i*180/n)
        pts.append(f"{cx + r*math.cos(a):.1f} {cy + r*math.sin(a):.1f}")
    return f'<path fill="{col}" d="M{" L".join(pts)}Z"/>'

def limb(points, col, w=9):
    d = "M" + " L".join(f"{x} {y}" for x, y in points)
    return (f'<path fill="none" stroke-width="{w+6}" d="{d}"/>'
            f'<path fill="none" stroke="{col}" stroke-width="{w}" d="{d}"/>')

ICONS["arrowdrop"] = ("Arrows drop off (3 falling arrows)", "".join(
    f'<g transform="translate({x} {y}) rotate(28) scale(0.95)">{arrow()}</g>'
    for x, y in ((40, 56), (66, 66), (92, 76))))

ICONS["chargeattack"] = ("Charge attack (sword + bar)",
    f'<g transform="translate(64 50) rotate(45) scale(0.80) translate(-64 -68)">{sword()}</g>' + bar())

ICONS["poisonheal"] = ("Poison/rot nearby heals (drop + heart)",
    drop(10, 20, 2.15) + '<circle cx="88" cy="38" r="22" fill="#FFFFFF"/>' + heart(73.5, 24, 0.73))

ICONS["jumpattack"] = ("Jump attack (sword smashing down)",
    '<path fill="none" stroke-width="5" d="M42 12 V34 M86 12 V34 M32 38 V54 M96 38 V54"/>'
    + f'<g transform="translate(64 54) rotate(180) scale(0.64) translate(-64 -68)">{sword()}</g>'
    + burst(64, 92, 8, 20) + '<path fill="none" stroke-width="5" d="M30 100 H50 M78 100 H98"/>')

ICONS["incantation"] = ("Incantations (holy cross)",
    '<circle cx="64" cy="62" r="40" fill="#D4E8FF" stroke="none"/>'
    + '<path fill="#FFFFFF" stroke-width="5" d="M55 18 H73 V42 H96 V60 H73 V108 H55 V60 H32 V42 H55Z"/>'
    + '<path fill="#9CCBFF" stroke-width="2.5" d="M100 22 L103 30 L111 33 L103 36 L100 44 L97 36 L89 33 L97 30Z"/>'
    + '<path fill="#9CCBFF" stroke-width="2.5" d="M26 78 L28 84 L34 86 L28 88 L26 94 L24 88 L18 86 L24 84Z"/>')

ICONS["fastspell"] = ("Faster spells (book + clock)",
    book(18, 30, 2.0) + clock(90, 39, 17))

ICONS["chargeskill"] = ("Charged skill/spell (sword + book + bar)",
    f'<g transform="translate(40 50) rotate(42) scale(0.48) translate(-64 -62)">{flaming_sword()}</g>'
    + book(66, 30, 1.1) + bar(90))

ICONS["dodge"] = ("Better dodging (running fast)",
    '<path fill="none" stroke-width="5" d="M12 50 H34 M8 64 H30 M14 78 H34"/>'
    + limb([(64, 50), (50, 56), (44, 46)], "#F6B37E")
    + limb([(58, 72), (46, 86), (32, 88)], "#5E626E", 10)
    + limb([(58, 72), (74, 82), (70, 100)], "#5E626E", 10)
    + limb([(70, 45), (58, 72)], "#2E7BE6", 14)
    + limb([(68, 50), (82, 60), (92, 50)], "#F6B37E")
    + '<circle cx="78" cy="31" r="11" fill="#F6B37E"/>')

RED = "#E8173A"
def skull(cx=64, cy=64, s=1.0):
    return f'''<g transform="translate({cx} {cy}) scale({s}) translate(-64 -66)">
<path fill="#F2F2F5" d="M34 56 A30 30 0 1 1 94 56 C94 66 90 72 82 76 L82 92 C82 96 79 98 76 98 L52 98 C49 98 46 96 46 92 L46 76 C38 72 34 66 34 56Z"/>
<circle cx="51" cy="58" r="8.5" fill="{D}"/><circle cx="77" cy="58" r="8.5" fill="{D}"/>
<path fill="{D}" stroke-width="2" d="M64 67 L59 76 L69 76Z"/>
<path fill="none" stroke-width="3.5" d="M56 86 V98 M64 86 V98 M72 86 V98"/></g>'''

def red_x(cx, cy, s):
    return (f'<g transform="translate({cx} {cy}) scale({s})"><path fill="{RED}" stroke-width="4" '
            'd="M-22 -14 L-14 -22 L0 -8 L14 -22 L22 -14 L8 0 L22 14 L14 22 L0 8 L-14 22 L-22 14 L-8 0Z"/></g>')

def two_swords():
    return f'<g transform="translate(0 -6)">{fan([-46, 46], 0.88)}</g>'

ICONS["flask"] = ("Better flask (red potion)", potion(18, 13, 2.3, RED))

ICONS["slowheal"] = ("HP slowly comes back (heart + clock)",
    heart(16, 24, 1.75) + clock(88, 86, 18))

ICONS["slowhurt"] = ("HP slowly goes away (heart + clock + X)",
    heart(16, 24, 1.75) + clock(88, 86, 18) + red_x(90, 34, 0.66))

ICONS["killhealth"] = ("Defeat enemy = HP (skull + red potion)",
    skull(52, 74, 0.8) + potion(70, 18, 1.0, RED))

ICONS["killmana"] = ("Defeat enemy = FP (skull + blue potion)",
    skull(52, 74, 0.8) + potion(70, 18, 1.0))

ICONS["combohealth"] = ("Combo heals HP (2 swords + red potion)",
    two_swords() + potion(36, 40, 1.4, RED))

ICONS["combomana"] = ("Combo gives FP (2 swords + blue potion)",
    two_swords() + potion(36, 40, 1.4))

ICONS["chest"] = ("Find more items (treasure chest)", '<g transform="translate(64 70) scale(0.86) translate(-64 -67)">' + '''
<path fill="#A0622D" d="M24 60 C24 38 42 32 64 32 C86 32 104 38 104 60Z"/>
<rect x="24" y="60" width="80" height="42" rx="4" fill="#8B5A2B"/>
<rect x="38" y="33" width="9" height="69" fill="#F2B51C"/>
<rect x="81" y="33" width="9" height="69" fill="#F2B51C"/>
<rect x="55" y="52" width="18" height="20" rx="3" fill="#FFD628"/>
<path fill="{D}" stroke="none" d="M64 57 A3.5 3.5 0 1 1 63.9 57Z M62.3 61 H65.7 L66.5 67 H61.5Z"/>
</g><path fill="#FFE135" stroke-width="2.5" transform="translate(-8 10)" d="M104 14 L107 22 L115 25 L107 28 L104 36 L101 28 L93 25 L101 22Z"/>
<path fill="#FFE135" stroke-width="2.5" transform="translate(6 8)" d="M22 18 L24 24 L30 26 L24 28 L22 34 L20 28 L14 26 L20 24Z"/>'''.replace("{D}", D))

def star4(cx, cy, r, col, sw=4.5):
    k = r*0.28
    return (f'<path fill="{col}" stroke-width="{sw}" d="M{cx} {cy-r} Q{cx+k} {cy-k} {cx+r} {cy} '
            f'Q{cx+k} {cy+k} {cx} {cy+r} Q{cx-k} {cy+k} {cx-r} {cy} Q{cx-k} {cy-k} {cx} {cy-r}Z"/>')

ICONS["hitheal"] = ("Heal after getting hit (boom + red potion)",
    burst(54, 72, 28, 46, 8, "#FFFFFF") + burst(54, 72, 13, 24, 8, "#6E6B7B")
    + potion(70, 14, 1.05, RED))

ICONS["ultimate"] = ("Ultimate art (golden crown)",
    '<circle cx="64" cy="66" r="44" fill="#E3D2FF" stroke="none"/>'
    + '<path fill="#FFD628" d="M24 92 L18 42 L44 62 L64 28 L84 62 L110 42 L104 92Z"/>'
    + '<rect x="22" y="88" width="84" height="14" rx="4" fill="#F2B51C"/>'
    + '<circle cx="64" cy="70" r="7" fill="#E8173A"/><circle cx="40" cy="76" r="5" fill="#2E7BE6"/><circle cx="88" cy="76" r="5" fill="#3CC23C"/>'
    + '<circle cx="18" cy="42" r="5" fill="#FFD628"/><circle cx="64" cy="26" r="5" fill="#FFD628"/><circle cx="110" cy="42" r="5" fill="#FFD628"/>')

def g(content, cx, cy, sc):
    return f'<g transform="translate({cx} {cy}) scale({sc}) translate(-64 -64)">{content}</g>'

def corner(content, sc=0.36):
    return '<circle cx="88" cy="40" r="22" fill="#FFFFFF"/>' + g(content, 88, 40, sc * 0.92)

def main(content):
    return g(content, 52, 74, 0.78)

def big_x():
    return red_x(88, 88, 0.95)

BOOM = burst(64, 64, 30, 50, 8, "#FFFFFF") + burst(64, 64, 14, 26, 8, "#6E6B7B")
CROWN = ('<path fill="#FFD628" d="M24 92 L18 42 L44 62 L64 28 L84 62 L110 42 L104 92Z"/>'
    + '<rect x="22" y="88" width="84" height="14" rx="4" fill="#F2B51C"/>'
    + '<circle cx="64" cy="70" r="7" fill="#E8173A"/><circle cx="40" cy="76" r="5" fill="#2E7BE6"/><circle cx="88" cy="76" r="5" fill="#3CC23C"/>'
    + '<circle cx="18" cy="42" r="5" fill="#FFD628"/><circle cx="64" cy="26" r="5" fill="#FFD628"/><circle cx="110" cy="42" r="5" fill="#FFD628"/>')
SWIRL_SWORD = orb(64, 64, 50) + f'<g transform="translate(64 64) rotate(38) scale(0.95) translate(-64 -66)">{sword()}</g>'
HELMET = '''<path fill="#C9CED8" d="M30 70 C30 40 44 24 64 24 C84 24 98 40 98 70 L98 96 C98 102 94 106 88 106 L40 106 C34 106 30 102 30 96Z"/>
<path fill="none" stroke-width="3.5" d="M64 25 V58"/>
<rect x="37" y="60" width="54" height="10" rx="5" fill="#1E1828"/>
<circle cx="52" cy="86" r="3.2" fill="#1E1828" stroke="none"/><circle cx="64" cy="86" r="3.2" fill="#1E1828" stroke="none"/><circle cx="76" cy="86" r="3.2" fill="#1E1828" stroke="none"/>
<path fill="#FFFFFF" fill-opacity="0.75" stroke="none" d="M40 56 C40 44 46 36 54 32 C48 40 46 48 46 56Z"/>'''
POISON = drop(23, 19, 2.05)
SKULL = skull(64, 64, 1.0)
MUSHROOM = '''<path fill="#F5E6CC" d="M52 70 L47 106 L81 106 L76 70Z"/>
<path fill="#E8173A" d="M22 72 C22 42 42 24 64 24 C86 24 106 42 106 72Z"/>
<circle cx="50" cy="44" r="7" fill="#FFFFFF" stroke="none"/><circle cx="78" cy="42" r="6" fill="#FFFFFF" stroke="none"/><circle cx="66" cy="60" r="6" fill="#FFFFFF" stroke="none"/>'''
def spiral():
    pts = []
    for i in range(0, 200):
        t = i * 0.09
        r = 3 + 2.0 * t
        if r > 34: break
        pts.append(f"{64 + r*math.cos(t):.1f} {64 + r*math.sin(t):.1f}")
    return ('<circle cx="64" cy="64" r="44" fill="#FF9800"/>'
            f'<path fill="none" stroke-width="7" d="M{" L".join(pts)}"/>')
MADNESS = spiral()
def snowflake():
    arms_o, arms_c = "", ""
    for a in range(0, 360, 60):
        tr = f'transform="rotate({a} 64 64)"'
        d = "M64 64 V22 M64 36 L54 26 M64 36 L74 26 M64 50 L56 44 M64 50 L72 44"
        arms_o += f'<path {tr} fill="none" stroke-width="14" d="{d}"/>'
        arms_c += f'<path {tr} fill="none" stroke="#2E9BE6" stroke-width="7" d="{d}"/>'
    return ('<circle cx="64" cy="64" r="48" fill="#D8EEFF" stroke="none"/>' + arms_o + arms_c
            + '<circle cx="64" cy="64" r="7" fill="#FFFFFF" stroke-width="3"/>')
FROST = snowflake()
def tree():
    trunk = [((64, 106), (62, 60))]
    br = [((62, 66), (44, 50), (36, 32)), ((63, 72), (84, 54), (94, 38)),
          ((62, 58), (66, 28)), ((44, 50), (28, 46)), ((84, 54), (100, 56))]
    def p(pts): return "M" + " L".join(f"{x} {y}" for x, y in pts)
    o = "".join(f'<path fill="none" stroke-width="22" d="{p(t)}"/>' for t in trunk)
    o += "".join(f'<path fill="none" stroke-width="14" d="{p(b)}"/>' for b in br)
    c = "".join(f'<path fill="none" stroke="#7A5232" stroke-width="15" d="{p(t)}"/>' for t in trunk)
    c += "".join(f'<path fill="none" stroke="#7A5232" stroke-width="7" d="{p(b)}"/>' for b in br)
    return ('<ellipse cx="64" cy="106" rx="40" ry="11" fill="#E8173A"/>' + o + c
            + '<circle cx="58" cy="84" r="5" fill="#E8173A" stroke-width="3"/>'
            + '<circle cx="70" cy="70" r="4" fill="#E8173A" stroke-width="3"/>'
            + '<circle cx="86" cy="104" r="4" fill="#FF9800" stroke="none"/><circle cx="40" cy="106" r="3.5" fill="#FF9800" stroke="none"/>')
RUNNER = ('<path fill="none" stroke-width="5" d="M12 50 H34 M8 64 H30 M14 78 H34"/>'
    + limb([(64, 50), (50, 56), (44, 46)], "#F6B37E")
    + limb([(58, 72), (46, 86), (32, 88)], "#5E626E", 10)
    + limb([(58, 72), (74, 82), (70, 100)], "#5E626E", 10)
    + limb([(70, 45), (58, 72)], "#2E7BE6", 14)
    + limb([(68, 50), (82, 60), (92, 50)], "#F6B37E")
    + '<circle cx="78" cy="31" r="11" fill="#F6B37E"/>')
BUBBLE = '<circle cx="58" cy="70" r="44" fill="#9CCBFF" fill-opacity="0.45" stroke="#2E7BE6" stroke-width="4"/>'

ICONS["damage"] = ("Damage (boom)", BOOM)
ICONS["helmet"] = ("Physical defense (helmet)", HELMET)
ICONS["healthydefense"] = ("Defense at full HP (helmet + bubble + heart)",
    BUBBLE + g(HELMET, 58, 72, 0.7) + heart(72, 17, 0.88))
ICONS["weakhelmet"] = ("Impaired physical defense (helmet + X)", HELMET + big_x())
ICONS["weakdefense"] = ("Impaired defense (boom + X)", BOOM + big_x())
ICONS["shieldultimate"] = ("Ultimate shield (shield + crown)", g(shield(), 50, 72, 1.0) + corner(CROWN))
ICONS["damagearm"] = ("Hit back harder (boom + arm)",
    main(BOOM) + corner(f'<g transform="translate(66 68) scale(0.86) translate(-64 -60)">{arm()}</g>', 0.4))
ICONS["jar"] = ("Jar", '''
<path fill="#C8693A" d="M46 42 L82 42 C82 47 80 49 79 51 C97 58 104 74 100 88 C96 102 82 108 64 108 C46 108 32 102 28 88 C24 74 31 58 49 51 C48 49 46 47 46 42Z"/>
<rect x="40" y="30" width="48" height="13" rx="5" fill="#A8552C"/>
<path fill="none" stroke-width="3.5" d="M32 76 C52 83 76 83 96 76"/>
<path fill="none" stroke-width="3" d="M36 88 L44 82 L52 88 L60 82 L68 88 L76 82 L84 88 L92 82"/>
<path fill="#FFFFFF" fill-opacity="0.6" stroke="none" d="M38 72 C40 64 46 58 54 56 C48 62 44 68 43 76Z"/>''')
ICONS["killultimate"] = ("Defeat enemy = ultimate (skull + crown)", main(SKULL) + corner(CROWN))
ICONS["poisonswirl"] = ("Poison + swirl sword", main(POISON) + corner(SWIRL_SWORD, 0.4))
ICONS["frostswirl"] = ("Frost + swirl sword", main(FROST) + corner(SWIRL_SWORD, 0.4))
ICONS["weakresist"] = ("All resistances down (4 + X)",
    g(POISON, 42, 42, 0.42) + g(MUSHROOM, 86, 42, 0.42) + g(MADNESS, 42, 86, 0.42) + g(SKULL, 86, 86, 0.42)
    + red_x(64, 64, 0.8))
ICONS["weakflask"] = ("Worse flask (red potion + X)", potion(18, 13, 2.3, RED) + big_x())
ICONS["weakdodge"] = ("Worse dodging (runner + X)", RUNNER + big_x())
ICONS["weakrunners"] = ("3 runners + X", g(RUNNER, 42, 44, 0.44) + g(RUNNER, 86, 44, 0.44) + g(RUNNER, 64, 88, 0.44)
    + red_x(64, 66, 0.8))
ICONS["sorcery"] = ("Better sorceries (spell book)", book(18, 9, 2.3))

SHIELD_PATH = "M64 30 L92 40 C92 66 82 84 64 96 C46 84 36 66 36 40Z"
ICONS["magicshield"] = ("Magic defense (shield + swirl)", g(
    f'<defs><clipPath id="sh"><path d="{SHIELD_PATH}"/></clipPath></defs>'
    + f'<path fill="#FFFFFF" d="{SHIELD_PATH}"/>'
    + f'<g clip-path="url(#sh)" stroke-width="3.5">{orb(64, 62, 32)}</g>'
    + f'<path fill="none" stroke-width="4" d="{SHIELD_PATH}"/>', 64, 66, 1.45))

ICONS["weakmagicshield"] = ("Impaired magic defense (shield swirl + X)",
    ICONS["magicshield"][1] + big_x())

DAGGER = '''<path fill="#D7DCE4" d="M57.5 82 L57.5 52 L64 36 L70.5 52 L70.5 82Z"/>
<path fill="none" stroke="#FFFFFF" stroke-width="2.5" d="M61 54 L61 78"/>
<rect x="46" y="81" width="36" height="9" rx="4" fill="#F2B51C"/>
<rect x="59.5" y="90" width="9" height="16" rx="2" fill="#8B5A2B"/>
<circle cx="64" cy="110" r="5" fill="#F2B51C"/>'''
DAGGER_HIT = (burst(68, 92, 12, 28, 8, "#FFD628")
    + '<path fill="none" stroke-width="5" d="M34 92 L22 96 M102 92 L114 96 M40 76 L28 72 M98 74 L108 66"/>'
    + f'<g transform="translate(58 52) rotate(160) scale(1.0) translate(-64 -66)">{DAGGER}</g>')
BLOOD = drop(23, 19, 2.05, "#D0021B")

ICONS["strongresist"] = ("All resistances up (4 together)",
    g(POISON, 42, 42, 0.44) + g(MUSHROOM, 86, 42, 0.44) + g(MADNESS, 42, 86, 0.44) + g(SKULL, 86, 86, 0.44))
ICONS["critical"] = ("Critical hit (dagger hitting)", g(DAGGER_HIT, 64, 62, 0.84))
ICONS["criticalblood"] = ("Critical hit + blood (dagger + blood)",
    g(DAGGER_HIT, 54, 64, 0.74) + corner(BLOOD, 0.42))
ICONS["holyground"] = ("Holy ground (glowing circle)",
    '<rect x="30" y="34" width="12" height="56" rx="6" fill="#FFE135" fill-opacity="0.55" stroke="none"/>'
    + '<rect x="58" y="22" width="12" height="68" rx="6" fill="#FFE135" fill-opacity="0.55" stroke="none"/>'
    + '<rect x="86" y="34" width="12" height="56" rx="6" fill="#FFE135" fill-opacity="0.55" stroke="none"/>'
    + '<ellipse cx="64" cy="90" rx="48" ry="17" fill="#FFD628"/>'
    + '<ellipse cx="64" cy="90" rx="30" ry="9" fill="#FFF7B0" stroke-width="3"/>'
    + star4(46, 30, 9, "#FFE135", 3) + star4(84, 18, 8, "#FFE135", 3) + star4(100, 48, 7, "#FFE135", 3))
ICONS["damageblood"] = ("Blood + damage (drop + boom)", main(BLOOD) + corner(BOOM, 0.42))

BOLT = bolt(12, 12, 2.6)
CLOCK = clock(64, 64, 46)
def glint_sword():
    return '''<path fill="#BFE0FF" fill-opacity="0.6" stroke="none" d="M64 6 L80 30 L80 96 L48 96 L48 30Z"/>
<path fill="#7DB8FF" d="M57.5 92 L57.5 30 L64 17 L70.5 30 L70.5 92Z"/>
<path fill="none" stroke="#FFFFFF" stroke-width="3" d="M61 34 L61 86"/>
<rect x="45" y="91" width="38" height="9" rx="4" fill="#2E6BE6"/>
<rect x="59.5" y="100" width="9" height="15" rx="2" fill="#2E6BE6"/>
<circle cx="64" cy="119" r="5" fill="#7DB8FF"/>'''

ICONS["dodgelightning"] = ("Dodge + lightning", g(RUNNER, 48, 76, 0.7) + corner(BOLT, 0.42))
ICONS["slowflask"] = ("Slow flask heal (red potion + clock)", main(potion(18, 13, 2.3, RED)) + corner(CLOCK, 0.42))
ICONS["dodgefrost"] = ("Dodge + frost", g(RUNNER, 48, 76, 0.7) + corner(FROST, 0.42))
ICONS["giantblade"] = ("Giant glintblade (big blue blade)",
    f'<g transform="translate(64 64) rotate(45) scale(0.92) translate(-64 -66)">{glint_sword()}</g>'
    + star4(30, 36, 9, "#BFE0FF", 3) + star4(98, 92, 8, "#BFE0FF", 3))
ICONS["glintblades"] = ("Glintblades (3 small blue blades)", "".join(
    f'<g transform="translate({x} {y}) rotate(45) scale(0.58) translate(-64 -66)">{glint_sword()}</g>'
    for x, y in ((40, 46), (84, 44), (62, 86))))

GHOST = """<circle cx="64" cy="64" r="52" fill="#E1EBFF" stroke="none"/>
<path fill="#FFFFFF" d="M34 112 L34 56 C34 32 48 20 64 20 C80 20 94 32 94 56 L94 112 L86 102 L78 112 L70 102 L62 112 L54 102 L46 112 L38 102Z"/>
<circle cx="54" cy="56" r="6" fill="#1E1828" stroke="none"/><circle cx="74" cy="56" r="6" fill="#1E1828" stroke="none"/>
<circle cx="64" cy="73" r="5" fill="#1E1828" stroke="none"/>"""
# tip up-left, so the picture in the top-right corner does not hide it
CHARGE_LEFT = (f'<g transform="translate(58 50) rotate(-45) scale(0.80) translate(-64 -68)">{sword()}</g>' + bar())
HEART_BIG = heart(18, 22, 2.3)


def mist_band(y, x0, x1, col, w=11):
    d = f"M{x0} {y}"
    n = 4
    step = (x1 - x0) / n
    for i in range(n):
        xa = x0 + step * i
        dy = -9 if i % 2 == 0 else 9
        d += f" C{xa + step * 0.3:.1f} {y + dy} {xa + step * 0.7:.1f} {y + dy} {xa + step:.1f} {y}"
    return (f'<path fill="none" stroke-width="{w + 6}" d="{d}"/>'
            f'<path fill="none" stroke="{col}" stroke-width="{w}" d="{d}"/>')


def cloud(cx, cy, sc, col, light):
    blobs = [(-26, 6, 18), (-8, -8, 22), (16, -4, 20), (32, 8, 14), (0, 10, 18)]
    o = "".join(f'<circle cx="{cx + x*sc:.1f}" cy="{cy + y*sc:.1f}" r="{r*sc:.1f}" fill="{D}" stroke="{D}" stroke-width="9"/>'
                for x, y, r in blobs)
    c = "".join(f'<circle cx="{cx + x*sc:.1f}" cy="{cy + y*sc:.1f}" r="{r*sc:.1f}" fill="{col}" stroke="none"/>'
                for x, y, r in blobs)
    hl = f'<circle cx="{cx - 12*sc:.1f}" cy="{cy - 12*sc:.1f}" r="{7*sc:.1f}" fill="{light}" stroke="none"/>'
    return o + c + hl


DARK_MIST = ('<circle cx="64" cy="64" r="56" fill="#E6DDF5" stroke="none"/>'
    + '<path fill="#FFE135" d="M92 16 A17 17 0 1 0 110 40 A13 13 0 1 1 92 16Z"/>'
    + cloud(56, 60, 1.0, "#6B45AE", "#9C7BD6")
    + cloud(74, 90, 0.95, "#3D2470", "#5F43A0")
    + '<path fill="none" stroke="#9C7BD6" stroke-width="5" d="M20 108 C34 102 44 112 58 106"/>'
    + '<path fill="none" stroke="#9C7BD6" stroke-width="5" d="M84 112 C94 106 102 112 110 104"/>')

DRAGON = """<path fill="#B8BDC7" d="M44 40 C36 28 30 20 20 14 C26 28 30 40 36 50Z"/>
<path fill="#B8BDC7" d="M84 40 C92 28 98 20 108 14 C102 28 98 40 92 50Z"/>
<path fill="#2E8B3E" d="M24 56 L36 48 L32 62Z M20 72 L34 64 L32 78Z"/>
<path fill="#2E8B3E" d="M104 56 L92 48 L96 62Z M108 72 L94 64 L96 78Z"/>
<path fill="#3CB44B" d="M64 28 C84 28 96 40 96 56 C96 68 90 76 84 84 L80 104 C78 110 72 114 64 114 C56 114 50 110 48 104 L44 84 C38 76 32 68 32 56 C32 40 44 28 64 28Z"/>
<path fill="#7FD48A" stroke="none" d="M50 80 C52 74 58 72 64 72 C70 72 76 74 78 80 L76 102 C74 108 70 110 64 110 C58 110 54 108 52 102Z"/>
<path fill="none" stroke-width="3" d="M54 86 H74 M55 94 H73"/>
<ellipse cx="57" cy="78" rx="3" ry="4.5" fill="#1E1828" stroke="none"/><ellipse cx="71" cy="78" rx="3" ry="4.5" fill="#1E1828" stroke="none"/>
<path fill="#FFE135" d="M38 56 C44 48 54 48 58 56 C54 62 44 62 38 56Z"/>
<path fill="#FFE135" d="M90 56 C84 48 74 48 70 56 C74 62 84 62 90 56Z"/>
<path fill="#1E1828" stroke="none" d="M47 50 L50 50 L49.5 62 L47.5 62Z"/><path fill="#1E1828" stroke="none" d="M78 50 L81 50 L80.5 62 L78.5 62Z"/>
<path fill="none" stroke-width="4.5" d="M36 46 L56 50 M92 46 L72 50"/>
<path fill="#2E8B3E" d="M58 30 L64 18 L70 30Z"/>
<path fill="#FFFFFF" d="M50 104 L53 96 L57 105Z"/><path fill="#FFFFFF" d="M78 104 L75 96 L71 105Z"/>"""

ICONS["chargeguard"] = ("Charge attack takes less damage", g(CHARGE_LEFT, 56, 72, 0.8) + corner(BOOM, 0.42))
ICONS["spellguard"] = ("Less damage while casting", main(book(18, 9, 2.3)) + corner(BOOM, 0.42))
ICONS["darkmist"] = ("Night tide (dark mist)", DARK_MIST)
ICONS["allattack"] = ("All attacks (sword in swirl)", SWIRL_SWORD)
ICONS["ghostultimate"] = ("Near death: ultimate gauge", g(GHOST, 54, 72, 0.86) + corner(CROWN))
ICONS["ghostheart"] = ("Near death: max HP", g(GHOST, 54, 72, 0.86) + corner(HEART_BIG, 0.42))
ICONS["dragon"] = ("Dragons", DRAGON)

# short labels for the printable legend (keep them under ~20 characters)
LEGEND = {
    "affinity": "All magic attacks", "strongarm": "Strong hits", "tank": "Hard to knock over",
    "flamesword": "Stronger skill", "cheapskill": "Cheaper skill",
    "comboattack": "Combo attacks", "combodefense": "Combo defense",
    "cheapspell": "Cheaper spells", "healthyattack": "Strong at full HP",
    "arrowdrop": "Arrow distance", "chargeattack": "Charged attacks",
    "poisonheal": "Poison heals you", "jumpattack": "Jump attacks",
    "incantation": "Holy spells", "fastspell": "Faster spells",
    "chargeskill": "Charged skills", "dodge": "Better dodging",
    "flask": "Better flask", "slowheal": "Slowly heals", "slowhurt": "Slowly hurts",
    "killhealth": "Kill = health", "killmana": "Kill = magic juice",
    "combohealth": "Combo = health", "combomana": "Combo = magic juice",
    "chest": "Find more items", "hitheal": "Hit back to heal",
    "ultimate": "Ultimate art", "damage": "Damage", "helmet": "Body defense",
    "healthydefense": "Safe at full HP", "weakhelmet": "Weak body defense",
    "weakdefense": "Weaker defense", "shieldultimate": "Guard = ultimate",
    "damagearm": "Hurt = stronger", "jar": "Jars", "killultimate": "Kill = ultimate",
    "poisonswirl": "Poison + attack", "frostswirl": "Frost + attack",
    "weakresist": "Weak to ailments", "weakflask": "Worse flask",
    "weakdodge": "Worse dodging", "weakrunners": "Worse team dodge",
    "sorcery": "Better sorceries", "magicshield": "Magic defense",
    "weakmagicshield": "Weak magic defense", "strongresist": "Resist ailments",
    "critical": "Critical hits", "criticalblood": "Crit + bleeding",
    "holyground": "Holy ground", "damageblood": "Bleed damage",
    "dodgelightning": "Dodge + lightning", "slowflask": "Slow flask heal",
    "dodgefrost": "Dodge + frost", "giantblade": "Giant glintblade",
    "glintblades": "Glintblades",
    "chargeguard": "Charge = less hurt", "spellguard": "Safer while casting",
    "darkmist": "Night tide", "allattack": "All attacks",
    "ghostultimate": "Near death = ultimate", "ghostheart": "Near death: less HP",
    "dragon": "Dragons",
}


def render():
    os.makedirs(OUT, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for name, (_, body) in ICONS.items():
            p_svg = os.path.join(tmp, name + ".svg")
            p_big = os.path.join(tmp, name + ".png")
            with open(p_svg, "w") as f:
                f.write(svg(body))
            subprocess.run(["rsvg-convert", "-w", "512", "-h", "512", p_svg, "-o", p_big], check=True)
            Image.open(p_big).convert("RGBA").resize((128, 128), Image.LANCZOS).save(
                os.path.join(OUT, name + ".png"))
    with open(os.path.join(HERE, "extra_icons.txt"), "w", newline="\n") as f:
        f.write("# name<TAB>legend label, in legend order. Written by make_extra_icons.py\n")
        for name in ICONS:
            f.write(f"{name}\t{LEGEND[name]}\n")


if __name__ == "__main__":
    missing = [n for n in ICONS if n not in LEGEND]
    if missing:
        sys.exit("no legend label for: " + ", ".join(missing))
    render()
    print(f"{len(ICONS)} extra icons -> mod/my-icons, icons/extra_icons.txt", file=sys.stderr)
