#!/usr/bin/env python3
"""Generate data/powers.csv: icons for Dormant Powers (the boss-globe rewards).

Dormant Powers are goods (items) with ids 8000000-8799999; their names live in
the game's item-name table, not the effect table, so they get their own list.
Same rules as effects.csv (tools/gen_effects.py decides the icon).

Input: Paramdex NR/Names/EquipParamGoods.txt ("8200000 Power: Improved
Physical Damage Negation: 1").
  python3 tools/gen_powers.py --goods-names EquipParamGoods.txt
"""
import argparse
import csv
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_effects import classify  # noqa: E402

# Powers worth a gold star on top of the general "great" rules.
EXTRA_GREAT = [r"^improved physical damage negation", r"^increased maximum hp", r"^improved physical attack power"]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--goods-names", required=True)
    ap.add_argument("--out", default="data/powers.csv")
    a = ap.parse_args(argv)
    rows = []
    for line in open(a.goods_names, encoding="utf-8-sig"):
        m = re.match(r"^(\d+)\s+Power:\s*(.*?)(?::\s*\d+)?\s*$", line)
        if not m:
            continue
        tid, name = int(m.group(1)), m.group(2)
        if not 8000000 <= tid <= 8799999:
            continue
        icon, great = classify(name, False)
        if any(re.search(p, name.lower()) for p in EXTRA_GREAT):
            great = 1
        rows.append((tid, icon, great, "none", name))
    rows.sort()
    with open(a.out, "w", encoding="utf-8", newline="") as f:
        f.write("# Nightreign Spectacles: icons for Dormant Powers (boss globe rewards). Edit freely.\n")
        f.write("# Same columns and icon names as effects.csv. Names are for you; the game's own text is used.\n")
        f.write("# great: 3 = three gold stars, 1 = gold star, 0 = nothing, -1 = red X (a bad one), -3 = three red X\n")
        f.write("# text_color: #RRGGBB colours this name (overrides color.<icon> in spectacles.ini),\n")
        f.write("#             none = use the colour from spectacles.ini\n")
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["text_id", "icon", "great", "text_color", "name"])
        w.writerows(rows)
    print(f"{len(rows)} powers -> {a.out} (great: {sum(r[2] for r in rows)})", file=sys.stderr)


if __name__ == "__main__":
    main()
