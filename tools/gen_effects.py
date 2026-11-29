#!/usr/bin/env python3
"""Generate data/effects.csv: which icon each Nightreign effect text gets.

Weapon passives and relic effects share one text table in the game
(AttachEffectName, plus AttachEffectName_dlc01), so every entry is classified.

Inputs (extracted game data, not stored in this repo):
  --names   AttachEffectName.fmg.xml        (WitchyBND / Smithbox export)
  --names   AttachEffectName_dlc01.fmg.xml  (optional, repeatable)
  --params  AttachEffectParam.csv           (optional: marks debuffs as "bad")
  --tables  AttachEffectTableParam.csv      (optional, with --antique: marks deep relic texts)
  --antique EquipParamAntique.csv           (optional, with --tables)

The output CSV is the file the mod actually reads, and it is meant to be
edited by hand: change the icon of a row, or set great=1 for a gold star.

Columns: text_id,icon,great,relic,name
  icon   one of the icon names in icons/make_icons.py (or "none")
  great  1 = add a gold star (a "good one" for the kids), 0 = no star
  relic  1 = shown on deep relics (two lines in a small box): uses relic_size
"""
import argparse
import csv
import html
import re
import sys

# --- classification rules ---------------------------------------------------
# First matching rule wins. Patterns are case-insensitive regexes on the name.

BAD_PATTERNS = [
    r"^reduced (vigor|endurance|maximum|flask|rune|strength|faith|dexterity|intelligence|damage negation)",
    r"^impaired", r"^lower ", r"increased drain", r"continuous hp loss",
    r"^near death", r"max hp reduces", r"max hp slows", r"taking damage causes",
    r"buildup when below", r"buildup for flask", r"all resistances down",
    r"repeated evasions lower", r"attacks impaired", r"charging impaired",
    r"slower art gauge", r"drains more stamina", r"reduced damage negation",
    r"lower stamina impairs", r"night's tide damage increased",
    r"damage increased by night", r"ailments cause increased damage",
]

# (icon, pattern)
ICON_RULES = [
    # items you start the expedition with -> a present
    ("gift", r"in possession at start|treasure marked"),
    # "helps discover <weapon type>" is about finding loot
    ("coin", r"helps discover"),
    ("hide", r"less likely to be targeted"),
    # character "Grief" / big story powers -> crown-ish sparkle
    ("sparkle", r"'s grief$|^power of "),
    # specific elements first, so "Fire Attack Power Up" is fire, not sword
    ("fire", r"\bfire\b|flame|flaming|magma|lava|heat|black flames|burn|eruption"),
    ("lightning", r"lightning|thunder"),
    ("frost", r"frost|ice storm|\bice\b|icecrag|chilling"),
    ("holy", r"\bholy\b|golden|light pillar|ring of light|sacred|indomitable"),
    ("magic", r"\bmagic\b|glint|crystal shard|glintstone|gravity|carian|night shard|night sorcery"),
    ("poison", r"poison"),
    ("rot", r"\brot\b|scarlet|pest thread"),
    ("blood", r"blood|bloodflies|thorns of punishment"),
    ("sleep", r"sleep"),
    ("madness", r"madness|frenz"),
    ("death", r"death|sudden enemy death"),
    ("ghost", r"wraith|spirit|phantom|summon|vengeful"),
    # FP before HP, so "FP Restoration upon ..." gets the FP icon
    ("fp", r"\bfp\b|^mind\b"),
    ("heart", r"\bhp\b|heal|vigor|flask|bolus|restoration upon|health"),
    ("stamina", r"stamina|endurance|evasion|dodg|sprint|rolling"),
    # skills / ultimate art
    ("sparkle", r"art gauge|ultimate art|character skill|skill cooldown|\[\w+\]|art is active"),
    # spells
    ("wand", r"sorcer|incantation|spell|casting|intelligence|faith\b|staves|sacred seal|perfum"),
    # ranged
    ("bow", r"\bbow|crossbow|ballista|ranged|projectile|precision aiming|head shot|throwing|arrow"),
    # sneaky
    ("hide", r"targeted|conceal|difficult to spot|invisib|darkness"),
    # money / loot
    ("coin", r"rune|item discovery|discover|shop|discount"),
    ("sword", r"guard breaking|stance-breaking"),
    # defense
    ("shield", r"damage negation|dmg negation|guard|shield|poise|resistance|endure|nullify|parr|harden"),
    # strength-type stats
    ("muscle", r"^(strength|dexterity|arcane)( \+\d)?$|strength|dexterity|arcane"),
    # everything about hitting harder
    ("sword", r"attack|stance|critical|charge|damage|armament|weapon|affinity|skill"),
]

# Flagged isDebuff in the params, but good for the player.
NOT_BAD = {"less likely to be targeted"}

# "Great" effects get a gold star. This is a starting point; edit the CSV.
GREAT_PATTERNS = [
    r"^improved (physical|fire|lightning|holy|magic|affinity) attack power",
    r"^(physical|fire|lightning|holy|magic) attack (power )?up",
    r"^improved attack power (when two-handing|at full hp)",
    r"^attack up when wielding two armaments",
    r"^improved (\w+ ){1,2}attack power$",          # weapon-type attack power
    r"^improved melee attack power",
    r"^increased maximum hp",
    r"^improved flask hp restoration",
    r"^gradual restoration by flask",
    r"^continuous hp recovery",
    r"^hp restoration upon (successive )?attacks",
    r"^hp restoration upon .* attacks$",
    r"^successive attack hp restoration",
    r"^defeating enemies restores hp",
    r"^critical hit hp restoration",
    r"^character skill cooldown reduction",
    r"^ultimate art auto charge",
    r"^ultimate art gauge charge speed up",
    r"^faster art gauge buildup",
    r"^improved (sorceries|incantations)",
    r"^improved sorceries & incantations",
    r"^improved charge attacks",
    r"^improved critical hits",
    r"^successive attacks boost attack power",
    r"^taking attacks improves attack power",
    r"^vigor \+",
]


def clean(name: str) -> str:
    return re.sub(r"\s+", " ", name).strip()


def classify(name: str, is_debuff: bool):
    n = clean(name)
    low = n.lower()
    bad = (is_debuff and low not in NOT_BAD) or any(re.search(p, low) for p in BAD_PATTERNS)
    if bad:
        return "bad", 0
    icon = "none"
    for ic, pat in ICON_RULES:
        if re.search(pat, low):
            icon = ic
            break
    if icon == "none":
        icon = "sparkle"
    great = 1 if any(re.search(p, low) for p in GREAT_PATTERNS) else 0
    return icon, great


def read_fmg_xml(path):
    text = open(path, encoding="utf-8-sig").read()
    out = {}
    for m in re.finditer(r'<text id="(-?\d+)">(.*?)</text>', text, re.S):
        val = html.unescape(m.group(2))
        if val and val != "%null%":
            out[int(m.group(1))] = val
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--names", action="append", required=True)
    ap.add_argument("--params")
    ap.add_argument("--tables")
    ap.add_argument("--antique")
    ap.add_argument("--out", default="data/effects.csv")
    a = ap.parse_args(argv)

    names = {}
    for p in a.names:
        names.update(read_fmg_xml(p))

    debuff_text_ids = set()
    if a.params:
        with open(a.params, encoding="utf-8-sig", newline="") as f:
            for row in csv.DictReader(f):
                if row.get("isDebuff") == "1":
                    try:
                        debuff_text_ids.add(int(row["attachTextId"]))
                    except (KeyError, ValueError):
                        pass

    relic_text_ids = set()
    if a.tables and a.antique and a.params:
        text_of = {}
        with open(a.params, encoding="utf-8-sig", newline="") as f:
            for row in csv.DictReader(f):
                text_of[row["ID"]] = row["attachTextId"]
        tables = {}
        with open(a.tables, encoding="utf-8-sig", newline="") as f:
            for row in csv.DictReader(f):
                tables.setdefault(row["ID"], set()).add(row["attachEffectId"])
        with open(a.antique, encoding="utf-8-sig", newline="") as f:
            for row in csv.DictReader(f):
                cols = ["attachEffectTableId_%d" % i for i in (1, 2, 3)]
                curse = ["attachEffectTableId_curse%d" % i for i in (1, 2, 3)]
                cur = [row.get(k) for k in curse if row.get(k) not in (None, "", "0", "-1")]
                if not cur:
                    continue  # only deep relics (with curse slots) have the cramped two-line box
                for t in cur + [row.get(k) for k in cols if row.get(k) not in (None, "", "0", "-1")]:
                    for e in tables.get(t, ()):
                        if e in text_of:
                            try:
                                relic_text_ids.add(int(text_of[e]))
                            except ValueError:
                                pass

    rows = []
    for tid in sorted(names):
        icon, great = classify(names[tid], tid in debuff_text_ids)
        rows.append((tid, icon, great, 1 if tid in relic_text_ids else 0, clean(names[tid])))

    with open(a.out, "w", encoding="utf-8", newline="") as f:
        f.write("# Nightreign Spectacles: icon for each effect text id. Edit freely.\n")
        f.write("# icon: fire lightning frost holy magic poison rot blood sleep madness death ghost heart fp\n")
        f.write("#       stamina sparkle wand bow hide coin shield muscle sword gift bad none\n")
        f.write("# great: 1 adds a gold star next to the icon\n")
        f.write("# relic: 1 = shown on deep relics, where the box is small: uses relic_size from spectacles.ini\n")
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["text_id", "icon", "great", "relic", "name"])
        w.writerows(rows)

    from collections import Counter
    c = Counter(r[1] for r in rows)
    print(f"{len(rows)} effects -> {a.out}", file=sys.stderr)
    print(", ".join(f"{k}:{v}" for k, v in c.most_common()), file=sys.stderr)
    print(f"great: {sum(r[2] for r in rows)}, relic: {sum(r[3] for r in rows)}", file=sys.stderr)


if __name__ == "__main__":
    main()
