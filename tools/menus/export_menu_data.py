#!/usr/bin/env python3
"""Export the pause-submenu data the deck viewer's retail screens read (private/menu/*.txt; game-derived, git-ignored).

Sources (read-only):
  - private/mission-data/mission-data.sqlite: the decoded skatercollections (tools/mission_data/export.py over db.big):
    trick guide (scoring_trickcategory / scoring_tricksubcategory / scoring_trick), progression_summary_group,
    aud_playlists (the music player song ids).
  - the raw game data folder's miscload.big: data/credits/credits.txt (read with the recomp reference's BIG reader).

Outputs (one record per line, fields separated by TABs):
  trickguide.txt  cat <title> <desc> | sub <title> <desc> <hasTricks 0/1> <12 slot ints> | trick <title> <desc> <12 slot ints>
                  in menu order (category order gFETrickGuideCategories 0x830274B0; tricks sorted by Hash_F9E5D2F69066E925).
  progression.txt career <title> <icon> | challenges <title> <icon> <total> | milestone <title> <icon> <skater> <park> <challenge>
                  | group <name> <title> <icon> <total challenges> (progression_summary_group leaves, by sort order)
  parks.txt       lot <name> <title> <world stream> | template <lot> <name> <title> <thumbnail> <park file> | tutorial <world> <x,y,z>
  teamlogos.txt   logo <collection> <asset id> <rx2 file> (+ the rx2 files in teamlogos/, from big/fedynamic.big)
  partyplay.txt   skater <marquee> <name id> <needs unlock 0/1> | location <event 0..3> <challenge> <title id> <world stream> <start x,y,z>
  music.txt       song <id hex> (aud_playlists ipod_playlist entries 1..N; GetMusicPlayerSongIDFromIndex reads element i + 1)
  credits.txt     the retail credits.txt, unchanged
Evidence: research/PAUSE_SUBMENUS.md.
"""
import argparse
import json
import sqlite3
import sys
from pathlib import Path

CATEGORY_ORDER = ['flip_tricks', 'air_tricks', 'grinds', 'manuals', 'hall_of_meat', 'other_tricks', 'actions', 'terminology']
TITLE, DESC, SUBS = 'Hash_7296FFD6010D73EF', 'Hash_273DF7D4EE7A4C1C', 'Hash_57035D975F71D506'
HAS_TRICKS, SLOTS = 'Hash_A990472B974734C3', 'Hash_03ACC9F200807B87'
TRICK_TITLE, TRICK_DESC, TRICK_SORT = 'Hash_843613E915014627', 'Hash_4663ADFED2CD5EF7', 'Hash_F9E5D2F69066E925'


class Collections:
    def __init__(self, db):
        self.rows = {}
        for cls, name, key, parent, raw in db.execute('select class, name, json_extract(json, "$.key"), parent_key, json from collections'):
            self.rows[(cls, key)] = (name, parent, json.loads(raw)['fields'])
        self.by_class = {}
        for (cls, key), (name, parent, fields) in self.rows.items():
            self.by_class.setdefault(cls, []).append((key, name))

    def field(self, cls, key, name):
        seen = 0
        while key and seen < 16:  # unset fields inherit from parent_key
            row = self.rows.get((cls, key))
            if not row:
                return None
            if name in row[2]:
                return row[2][name].get('value')
            key, seen = row[1], seen + 1
        return None

    def key_of(self, cls, name):
        for key, n in self.by_class.get(cls, []):
            if n == name:
                return key
        return None


def slots(value):
    out = []
    for entry in (value or [])[:4]:
        out.extend(entry.get('u32_words', [0, 0, 0])[:3])
    return (out + [0] * 12)[:12]


def text(value):
    return '' if value is None or value == '#ATTRIB_MISSING_STRING' else str(value)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--repo', type=Path, default=Path(__file__).resolve().parents[2])
    ap.add_argument('--game-data', type=Path, default=None, help='raw Skate 3 data folder (with big/miscload.big)')
    ap.add_argument('--reference-root', type=Path, default=None, help='skate 3 recomp checkout (tools/owned_game/big.py)')
    a = ap.parse_args()
    out = a.repo / 'private/menu'
    out.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(a.repo / 'private/mission-data/mission-data.sqlite')
    c = Collections(db)

    lines = []
    for cat_name in CATEGORY_ORDER:
        ck = c.key_of('scoring_trickcategory', cat_name)
        lines.append('\t'.join(['cat', text(c.field('scoring_trickcategory', ck, TITLE)), text(c.field('scoring_trickcategory', ck, DESC))]))
        for ref in c.field('scoring_trickcategory', ck, SUBS) or []:
            sk = ref['key']
            has = bool(c.field('scoring_tricksubcategory', sk, HAS_TRICKS))
            lines.append('\t'.join(['sub', text(c.field('scoring_tricksubcategory', sk, TITLE)), text(c.field('scoring_tricksubcategory', sk, DESC)),
                                    '1' if has else '0'] + [str(v) for v in slots(c.field('scoring_tricksubcategory', sk, SLOTS))]))
            if not has:
                continue
            tricks = []
            for tk, tname in c.by_class.get('scoring_trick', []):
                ref2 = c.field('scoring_trick', tk, 'MenuCategory')
                if isinstance(ref2, dict) and ref2.get('key') == sk:
                    tricks.append((int(c.field('scoring_trick', tk, TRICK_SORT) or 0), tk))
            for _, tk in sorted(tricks):
                lines.append('\t'.join(['trick', text(c.field('scoring_trick', tk, TRICK_TITLE)), text(c.field('scoring_trick', tk, TRICK_DESC))]
                                       + [str(v) for v in slots(c.field('scoring_trick', tk, SLOTS))]))
    (out / 'trickguide.txt').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print('trickguide.txt', sum(1 for l in lines if l.startswith('trick\t')), 'tricks')

    # Trick Analyzer: every scoring_trick's first input (TrickButtonInputs[0], the gFETrickGuideGestures index; 58/59 -> 0),
    # keyed by the collection name (= the VLT trick identifier the trick display publishes).
    analyzer = []
    for tk, tname in sorted(c.by_class.get('scoring_trick', []), key=lambda t: t[1]):
        first = slots(c.field('scoring_trick', tk, SLOTS))[0]
        analyzer.append(f'trick\t{tname}\t{0 if first in (58, 59) else first}')
    (out / 'analyzer.txt').write_text('\n'.join(analyzer) + '\n', encoding='utf-8')
    print('analyzer.txt', len(analyzer), 'tricks')

    # Profile: Career progression rows (Progression.GetSummaryGroupData 0x825B0AC0 / GetOverall*Data 0x825B0F20 / 0x825B0F38):
    # progression_summary_group leaves; a challenge group's total = the challenges of its progression_group refs.
    def ref_name(value):
        return value.get('name', '') if isinstance(value, dict) else ''

    def total_challenges(group_key):
        seen = set()
        for ref in c.field('progression_summary_group', group_key, 'Hash_4ACBEE23F4D5A7B5') or []:
            for ch in c.field('progression_group', ref['key'], 'Hash_EC1C213BBDBF1A68') or []:
                seen.add(ch['key'])
        return len(seen)

    def sort_of(key):
        v = c.field('progression_summary_group', key, 'Hash_692F97FF95563BB4')
        return int(v) if isinstance(v, (int, float)) else 999
    rows = []
    for key, name in c.by_class.get('progression_summary_group', []):
        title = text(c.field('progression_summary_group', key, 'Title'))
        icon = ref_name(c.field('progression_summary_group', key, 'Icon'))
        parent = c.rows[('progression_summary_group', key)][1]
        parent_name = c.rows.get(('progression_summary_group', parent), ('',))[0]
        flags = ['1' if c.field('progression_summary_group', key, h) else '0'
                 for h in ('Hash_5170A82CAB5EC30E', 'Hash_F0657539821075ED', 'Hash_98BEF8D8CA30738D')]  # skater / park / challenge icons
        if name == 'allmilestones':
            rows.append((0, '\t'.join(['career', title, icon])))
        elif name == 'allchallenges':
            rows.append((0, '\t'.join(['challenges', title, icon, str(total_challenges(key))])))
        elif parent_name == 'allmilestones':
            rows.append((1000 + sort_of(key), '\t'.join(['milestone', title, icon] + flags)))
        elif title and c.field('progression_summary_group', key, 'Hash_4ACBEE23F4D5A7B5'):
            rows.append((2000 + sort_of(key), '\t'.join(['group', name, title, icon, str(total_challenges(key))])))
    (out / 'progression.txt').write_text(''.join(r + '\n' for _, r in sorted(rows)), encoding='utf-8')
    print('progression.txt', sum(r.startswith('group') for _, r in rows), 'groups,', sum(r.startswith('milestone') for _, r in rows), 'milestones')

    # skate.Park > New Park, ParkSetup (state 58 OnEnter 0x825D1BF8): lots = `world` children of default_skateparks with
    # Hash_0C54AD24155E3220 set, templates = each lot's `world` children with Hash_FC96AC5110FA08F6 set, both sorted by
    # Hash_E69A80EE0520102D. Names: the title (Hash_095E1D9778F0C6F4, 0x825C5808); thumbnails: Hash_6327D79EE89200D8 (0x825D2CC0).
    park_root = c.key_of('world', 'default_skateparks')

    def world_children(parent, flag):
        out = []
        for key, name in c.by_class.get('world', []):
            if c.rows[('world', key)][1] == parent and c.field('world', key, flag):
                sort = c.field('world', key, 'Hash_E69A80EE0520102D')
                out.append((int(sort) if isinstance(sort, (int, float)) else 0, key, name))
        return sorted(out)
    parks = []
    for _, lot_key, lot in world_children(park_root, 'Hash_0C54AD24155E3220'):
        parks.append('\t'.join(['lot', lot, text(c.field('world', lot_key, 'Hash_095E1D9778F0C6F4')), text(c.field('world', lot_key, 'WorldStream'))]))
        for _, key, name in world_children(lot_key, 'Hash_FC96AC5110FA08F6'):
            parks.append('\t'.join(['template', lot, name, text(c.field('world', key, 'Hash_095E1D9778F0C6F4')),
                                    text(c.field('world', key, 'Hash_6327D79EE89200D8')), text(c.field('world', key, 'Hash_79B248E8469DC5DA'))]))
    # skate.Park > Tutorial (0x8261E68C): teleports to locator tut_park_01_challengelocator_01 of dist_startpark_tutorialsignup (the
    # tut_skpk_01 "Fun-in-a-box" sign-up in DIST_StartPark), then closes the pause menu.
    locators = json.loads((a.repo / 'private/mission-data/locators.json').read_text(encoding='utf-8'))
    for loc in locators:
        if loc['locator'].lower() == 'tut_park_01_challengelocator_01' and loc.get('district') == 'DIST_StartPark':
            parks.append('\t'.join(['tutorial', 'DIST_StartPark', ','.join(f'{v:.3f}' for v in loc['position'])]))
            break
    (out / 'parks.txt').write_text('\n'.join(parks) + '\n', encoding='utf-8')
    print('parks.txt', sum(p.startswith('lot') for p in parks), 'lots,', sum(p.startswith('template') for p in parks), 'templates')

    # Party Play (FE state 31). Characters: the marquee list 0x830C1220 = every leaf characters_marquee (0x82C2BCB8), offered
    # when Hash_95E4332C22316FF9 (layout +8, 0x8260FA08) and Hash_9A19F602E62EC9E0 (+9, 0x82461550) are set; the name is
    # Hash_174B301910A902C9 (+4, 0x8260FCE0). Hash_46437782A3CDBAEA asks for a profile unlock (written as the last field).
    # Locations: ChallengeAIManager's lists (0x82518E50): event 0 Spot Battle = challenge type 53, 1 S.K.A.T.E. = 4, 2 Hall of
    # Meat = 33, 3 1-Up = 32 (0x82565B28); 0x82565CF8 skips ots_ind_01_ol, key C9AC65847AD93360 and 1up_bbpk_01 (Black Box 1-Up,
    # added only once the Black Box is unlocked). INFERRED: the list holds placed challenges (templates have no world) in bank order.
    marquee = c.by_class.get('characters_marquee', [])
    marquee_parents = {c.rows[('characters_marquee', key)][1] for key, _ in marquee}
    party = []
    for key, name in marquee:
        if key in marquee_parents or not (c.field('characters_marquee', key, 'Hash_95E4332C22316FF9') and c.field('characters_marquee', key, 'Hash_9A19F602E62EC9E0')):
            continue
        party.append('\t'.join(['skater', name, text(c.field('characters_marquee', key, 'Hash_174B301910A902C9')),
                                '1' if c.field('characters_marquee', key, 'Hash_46437782A3CDBAEA') else '0']))
    skipped = {0xBCD6C7518FC76F57, 0xC9AC65847AD93360, 0xEB6B03C256ACDD4B}
    challenge_types = {}
    for mission_id, raw in db.execute('select id, json from missions'):
        record = json.loads(raw)
        detail = a.repo / 'private/mission-data' / record['detail']
        if int(record['key'], 16) in skipped or not record.get('world_stream') or not detail.exists():
            continue
        fields = (json.loads(detail.read_text(encoding='utf-8')).get('global_data') or {}).get('fields', {})
        kind = fields.get('ChallengeType', {}).get('value', {}).get('u32_words', [None])[0]
        # The start locator the Challenge Map's mission bundle uses (tools/mission_data/prepare_district.py): the one match in its district.
        starts = [m['position'] for m in record.get('location_matches', []) if m.get('district') == record['world_stream']]
        start = ','.join(f'{v:.3f}' for v in starts[0]) if len(starts) == 1 else ''
        challenge_types.setdefault(kind, []).append((mission_id, record.get('title_id') or record.get('title', ''), record['world_stream'], start))
    for event, kind in enumerate((53, 4, 33, 32)):
        for mission_id, title_id, world, start in challenge_types.get(kind, []):
            party.append('\t'.join(['location', str(event), mission_id, title_id, world, start]))
    (out / 'partyplay.txt').write_text('\n'.join(party) + '\n', encoding='utf-8')
    print('partyplay.txt', sum(p.startswith('skater') for p in party), 'skaters,', sum(p.startswith('location') for p in party), 'locations')

    songs = []
    pk = c.key_of('aud_playlists', 'ipod_playlist')
    for name, value in (c.rows.get(('aud_playlists', pk), (None, None, {}))[2]).items():
        v = value.get('value')
        if isinstance(v, list) and v and isinstance(v[0], dict) and 'u32_words' in v[0]:
            songs = [f'{e["u32_words"][0]:08X}' for e in v[1:]]
            break
    (out / 'music.txt').write_text(''.join(f'song\t{s}\n' for s in songs), encoding='utf-8')
    print('music.txt', len(songs), 'songs')

    # Profile: Career stat rows (12-byte {enabled in the high byte of word 0, title id pointer, pad} at 0x83043AE8, 66
    # records, StatsBackEnd) and personal bests (16-byte {f32, f32, title id pointer, flag} at 0x830438B8, 35 records).
    image_path = a.repo / 'private/menu/tu3-mapped.bin'
    if image_path.exists():
        image, base = image_path.read_bytes(), 0x82000000

        def word(address):
            o = address - base
            return int.from_bytes(image[o:o + 4], 'big')

        def cstring(address):
            o = address - base
            return image[o:image.index(b'\0', o)].decode('latin1')
        rows = []
        for i in range(66):
            record = 0x83043AE8 + 12 * i
            if word(record) >> 24:
                rows.append('stat\t' + cstring(word(record + 4)))
        for i in range(35):
            rows.append('best\t' + cstring(word(0x830438B8 + 16 * i + 8)))
        (out / 'profile.txt').write_text('\n'.join(rows) + '\n', encoding='utf-8')
        print('profile.txt', sum(r.startswith('stat') for r in rows), 'stats,', sum(r.startswith('best') for r in rows), 'bests')

    game = a.game_data or (a.repo.parent / 'skate 3 data/game/data')
    ref = a.reference_root or (a.repo.parent / 'skate 3 recomp')
    sys.path.insert(0, str(ref))

    # skate.Park object dropper catalogue: super categories = fe_park_categories with Hash_24F106C93466A143 set, sub categories
    # = their children, both by Hash_EBF090FD5D04A1C6; items = the park recipes' <comp n=Category><mod n=name> with the LOD 0
    # arena id (= the model file in content/parkassets.big, converted by tools/park/convert_park_objects.py).
    try:
        import re
        from tools.owned_game.big import BigArchive
        park = BigArchive(str(game / 'content/parkassets.big'))
        park_entries = {e.path: e for e in park.entries}
        converted = set()
        index_path = a.repo / 'private/parks/objects/index.txt'
        if index_path.exists():
            converted = {line.split()[0] for line in index_path.read_text().splitlines() if line.strip()}
        cats = []
        for key, name in c.by_class.get('fe_park_categories', []):
            parent = c.rows[('fe_park_categories', key)][1]
            sort = c.field('fe_park_categories', key, 'Hash_EBF090FD5D04A1C6')
            cats.append((name, parent, key, text(c.field('fe_park_categories', key, 'Hash_551FA5F0841F22A9')), text(c.field('fe_park_categories', key, 'icon')),
                         bool(c.field('fe_park_categories', key, 'Hash_24F106C93466A143')), int(sort) if isinstance(sort, (int, float)) else 0))
        lines = []
        for sname, _, skey, slabel, sicon, sup, ssort in sorted((x for x in cats if x[5]), key=lambda x: x[6]):
            lines.append('\t'.join(['super', sname, slabel, sicon]))
            for name, parent, _, label, icon, _, _ in sorted((x for x in cats if x[1] == skey), key=lambda x: x[6]):
                lines.append('\t'.join(['sub', sname, name, label, icon]))
        items = 0
        for path in ('data/content/recipe/static/static_db_xbfdba595_000.xml', 'data/content/recipe/dynamic/dynamic_db_x946ad45d_000.xml'):
            xml = park.read(park_entries[path]).decode('latin1')
            for comp in re.finditer(r'<comp n="([^"]+)">(.*?)</comp>', xml, re.S):
                for mod in re.finditer(r'<mod id="[^"]+" n="([^"]+)">(.*?)</mod>', comp.group(2), re.S):
                    body = mod.group(2)
                    arena = re.search(r'<lod idx="0" id="[^"]+" arenaid="(0x[0-9a-fA-F]+)"', body)
                    hidden = re.search(r'<cap.IsHidden value="([^"]*)"', body)
                    unlock = re.search(r'<cap.Unlock value="([^"]*)"', body)
                    if not arena or (converted and arena.group(1).lower() not in converted):
                        continue
                    if hidden and hidden.group(1).strip().lower() in ('1', 'true'):
                        continue
                    lines.append('\t'.join(['item', comp.group(1).lower(), mod.group(1), arena.group(1).lower(), unlock.group(1) if unlock else '']))
                    items += 1
        (out / 'park_catalog.txt').write_text('\n'.join(lines) + '\n', encoding='utf-8')
        print('park_catalog.txt', items, 'items')
    except Exception as exc:
        print('park_catalog.txt not exported:', exc)
    # Edit Skaters > team logos (TeamManagement state 63, list 0x82640BB8): every leaf challenge_team_logos whose user-generated
    # flag Hash_261A8CE4321B29A6 is off; the art is fedynamic.big data/fe/cas/logos/logo_object_team_[brand_]logo_<name>_mat.rx2
    # (INFERRED by name; the "current_*" / online entries and regular / goofy have no art and are left out).
    try:
        from tools.owned_game.big import BigArchive
        fe = BigArchive(str(game / 'big/fedynamic.big'))
        art = {e.path.split('/')[-1].lower(): e for e in fe.entries if '/cas/logos/' in e.path.lower()}
        logo_rows = c.by_class.get('challenge_team_logos', [])
        logo_parents = {c.rows[('challenge_team_logos', key)][1] for key, _ in logo_rows}
        logo_dir = out / 'teamlogos'
        logo_dir.mkdir(exist_ok=True)
        logos = []
        for key, name in logo_rows:
            if key in logo_parents or c.field('challenge_team_logos', key, 'Hash_261A8CE4321B29A6') or not name.startswith('logo_'):
                continue
            asset = text(c.field('challenge_team_logos', key, 'Hash_C25F26D48CEABD7C'))
            entry = art.get(f'logo_object_team_logo_{name[5:]}_mat.rx2') or art.get(f'logo_object_team_brand_logo_{name[5:]}_mat.rx2')
            if not asset or entry is None:
                continue
            file = entry.path.split('/')[-1].lower()
            (logo_dir / file).write_bytes(fe.read(entry))
            logos.append('\t'.join(['logo', name, asset.lower(), file]))
        (out / 'teamlogos.txt').write_text('\n'.join(logos) + '\n', encoding='utf-8')
        print('teamlogos.txt', len(logos), 'logos')
    except Exception as exc:
        print('teamlogos.txt not exported:', exc)
    try:
        from tools.owned_game.big import BigArchive
        archive = BigArchive(str(game / 'big/miscload.big'))
        entry = next(e for e in archive.entries if e.path == 'data/credits/credits.txt')
        (out / 'credits.txt').write_bytes(archive.read(entry))
        print('credits.txt', len(archive.read(entry)), 'bytes')
    except Exception as exc:
        print('credits.txt not exported:', exc)


if __name__ == '__main__':
    main()
