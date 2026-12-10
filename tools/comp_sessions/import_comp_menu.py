#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Smokey's comp menu sessions -> a Custom Challenges pack (research/modding/CUSTOM_CHALLENGES.md).

The comp menu (S3Native, by Smokey and Wispp) ran custom 1-Ups on retail Skate 3 by writing over Joey Brezinski's 1-Up in Party Play:
a district (0x340DB75D0), a turn time (0x33098B858), a start-locator record (0x3018DE570: two hashes and the locator's name) and three
spawns (28 bytes each: the locator's forward row (x, y, z, 0) then its position) at the 1-Up's attempt spot and its two waiting spots
(the third always equals the second). This reads its source (Program.cs: the 1-Up Replacer's and Round Loader's cases; Values.cs:
the menu's lists and their order) and writes the sessions as a challenges.json the game reads: each a 1-Up with its world, turn time,
start and waiting spot (position, heading = atan2 of the forward row's x and z, degrees).

    python tools/comp_sessions/import_comp_menu.py <S3Native folder> assets/mods/smokeys-challenges/mod/challenges.json
"""
import json
import math
import re
import struct
import sys
from pathlib import Path

# The menu's pages in its order (Program.cs "1-Up Replacer" default page, then the Round Loader's), the Values.OneUpCategories key of each.
REPLACER = [
    ("Skate 2 Official 1-Ups", "SkateTwo", "s2"), ("Skate 2 Official Vert 1-Ups", "SkateTwoVert", "s2v"),
    ("Skate It Official 1-Ups", "SkateIt", "si"), ("Skate It Official Vert 1-Ups", "SkateItVert", "siv"),
    ("Skate 2 Custom 1-Ups", "SkateTwoCustom", "s2c"), ("Skate It Custom 1-Ups", "SkateItCustom", "sic"),
    ("Skate 3 Custom 1-Ups", "SkateThree", "s3c"), ("Skate 2 Custom Vert 1-Ups", "SkateTwoCustomVert", "s2cv"),
    ("Skate It Custom Vert 1-Ups", "SkateItCustomVert", "sicv"), ("Skate 3 Custom Vert 1-Ups", "SkateThreeVert", "s3cv"),
]
ROUND_LOADER = [  # (the retail 1-Up, its category) in the menu's order
    ("Aletown 1-Up", "Ale"), ("Art it Up", "Art"), ("Battle of Haystings", "Battle"), ("Benny Fairfax - 1-Up", "Benny"),
    ("Black Box 1-Up", "Black"), ("Chan Center 1-Up", "ChanCenter"), ("Chris Cole - 1-Up", "Cole"), ("Hawaii Five Up", "Hawaii"),
    ("Joey Brezinski - 1-Up", "Joey"), ("John Cardiel - 1-Up", "John"), ("Library 1-Up", "Library"), ("Maloof NY 1UP", "Maloof"),
    ("Observe This!", "Observe"), ("Park 'N Play 1-Up", "Park"), ("Quarry Cacciatore", "Quarry"), ("Sanatori-Up", "Sanatori"),
    ("Spillage 1-Up", "Spillage"), ("To The Streets", "Street"), ("Tresoutta 1-Up", "Tresoutta"),
]
# The comp menu's districts as the game's worlds: Skate 2's San Vanelona and its DLC packs' streams (assets/skate2_world.hpp).
DISTRICTS = {"DIST_NewSanVan": "SanVanelona", "DIST_Center": "DLC_Community_Center", "DIST_School": "DLC_School",
             "DIST_Parkade": "DLC_Parkade", "DIST_Factory": "DLC_Rob_Fantasy_Plaza", "DIST_Maloof": "DLC_MaloofMoneyCup"}
# On DIST_University the start-locator record chose the Skate 3 world: each locator's world stream (the global_locators folder that
# holds it, or the retail 1-Ups' worlds: challenge_lab --challenges, whose world records name these streams; the streams are what the
# retail Party Play rows and the comp menu's Map Loader use: DIST_AGPark is dist_artgallerydlc, DLC_DW_MegaCompund dlc_dw_megacompound).
LOCATOR_WORLDS = {"Z_UN_CampusStart": "DIST_University", "Z_DT_Mall": "DIST_DownTown", "Z_Ind_dryDocks": "DIST_Industrial",
                  "freeskate_artgallery_locator": "DIST_AGPark", "Z_DWMegaCompound_Start": "DLC_DW_MegaCompund",
                  "A_BlackBoxPark": "DIST_BlackBoxPark", "tele_world_to_school_dest_locator": "DIST_SkateSchool",
                  "Z_Sanitarium_Start": "DIST_SanitariumDLC", "Z_MaloofMCNYC_Start": "DIST_MaloofMoneyCupDLC",
                  "A_Maloof_Ramp": "DIST_MaloofMoneyCup", "": "DIST_University"}


def slug(text: str) -> str:
    return re.sub(r"_+", "_", re.sub(r"[^a-z0-9]+", "_", text.lower())).strip("_")


def read_lists(values: str) -> dict[str, list[str]]:
    out = {}
    for m in re.finditer(r'\{\s*"(\w+)",\s*new OneUpCategory\(new List<string>\s*\{(.*?)\}\)\}', values, re.S):
        out[m.group(1)] = [s for s in re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(2)) if s and s != "--------"]
    return out


def read_cases(program: str) -> dict[str, dict[str, dict]]:
    lines = program.splitlines()
    start = next(i for i, l in enumerate(lines) if 'ActiveOneUpCategory == "SkateTwo"' in l)
    cases: dict[str, dict[str, dict]] = {}
    category, case = None, None
    for line in lines[start:]:
        if "mem.WriteBytesStr(0x3018DE570, LoadedMap)" in line:
            break
        if m := re.search(r'if \(Values\.ActiveOneUpCategory == "(\w+)"\)', line):
            category, case = m.group(1), None
            cases.setdefault(category, {})
            continue
        if (m := re.match(r'^\s*case "(.*)":\s*$', line)) and category:
            case = {"time": 20.0, "district": "DIST_University", "spawns": [None] * 3, "locator": ""}
            cases[category][m.group(1).replace('\\"', '"')] = case
            continue
        if not case:
            continue
        if m := re.search(r"WriteFloat\(0x33098B858, ([0-9.]+)f\)", line):
            case["time"] = float(m.group(1))
        if m := re.search(r'WriteString\(0x340DB75D0, "(\w+)"\)', line):
            case["district"] = m.group(1)
        if m := re.search(r'SpawnCoords\[(\d)\] = "([0-9A-F ]+)"', line):
            raw = bytes(int(x, 16) for x in m.group(2).split())
            case["spawns"][int(m.group(1))] = struct.unpack(">7f", raw)
        if m := re.search(r'LoadedMap = "([0-9A-F ]+)"', line):
            raw = bytes(int(x, 16) for x in m.group(1).split())
            case["locator"] = raw[40:].split(b"\0")[0].decode("latin-1")
    return cases


def heading(spawn, fallback: float | None) -> float | None:
    """The forward row's heading in degrees; `fallback` when the row is zero or not a direction (a few of the menu's rows are
    garbage, e.g. 1.2e26)."""
    x, _, z = spawn[0], spawn[1], spawn[2]
    if not all(math.isfinite(v) and abs(v) < 1e3 for v in spawn[:3]) or (x == 0 and z == 0):
        return fallback
    return round(math.degrees(math.atan2(x, z)), 2)


def challenge(id_: str, title: str, case: dict) -> dict:
    world = DISTRICTS.get(case["district"]) or LOCATOR_WORLDS.get(case["locator"])
    if world is None:
        raise ValueError(f"{title}: no world for {case['district']} / {case['locator']}")
    start, wait = case["spawns"][0], case["spawns"][1] or case["spawns"][0]
    start_heading = heading(start, 0.0)
    return {"id": id_, "title": title, "type": "1up", "world": world, "time_limit": case["time"],
            "start": {"position": [round(v, 3) for v in start[4:7]], "heading": start_heading},
            "wait": {"position": [round(v, 3) for v in wait[4:7]], "heading": heading(wait, start_heading)}}


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    lists = read_lists((src / "Values.cs").read_text(encoding="utf-8-sig"))
    cases = read_cases((src / "Program.cs").read_text(encoding="utf-8-sig"))
    find = lambda category, name: cases.get(category, {}).get(name) or next((c[name] for c in cases.values() if name in c), None)
    groups, ids, skipped = [], set(), []
    for title, key, short in REPLACER:
        items = []
        for name in lists.get(key, []):
            case = find(key, name)
            if case is None:
                skipped.append(f"{title}: {name}")
                continue
            id_ = f"{short}_{slug(name)}"
            assert id_ not in ids, id_
            ids.add(id_)
            items.append(challenge(id_, name, case))
        if items:
            groups.append({"title": title, "challenges": items})
    rounds = []
    for one_up, key in ROUND_LOADER:
        for name in lists.get(key, []):
            case = find(key, name)
            if case is None:
                skipped.append(f"Round Loader: {name}")
                continue
            id_ = f"round_{slug(name)}"
            assert id_ not in ids, id_
            ids.add(id_)
            rounds.append(challenge(id_, name, case))
    groups.append({"title": "Round Loader", "challenges": rounds})
    doc = {"format": 1,
           "about": "The comp menu's 1-Up sessions (S3Native by Smokey and Wispp; sessions by the Skate 3 comp community), "
                    "imported by tools/comp_sessions/import_comp_menu.py.",
           "groups": groups}
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(doc, indent=1, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    total = sum(len(g["challenges"]) for g in groups)
    print(f"{out}: {total} sessions in {len(groups)} groups" + (f"; not in the source: {', '.join(skipped)}" if skipped else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
