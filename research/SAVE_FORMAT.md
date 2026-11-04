# Skate 3 save files

Date: 2026-11-01. Labels: **R** recovered (read in TU3 code / data or measured on real saves), **I** inferred, **NF** not found.
The goal (user): reverse engineer every save file, make the port save the skater and everything else in the real format, and
leave documented hook functions for the systems the port does not run yet. This file is the overview and the map of the port's
code; the per-area specs (field tables, TU3 addresses, sample statistics) are:

| Area | File | Components |
|---|---|---|
| Container, profile, settings | `research/SAVE_PROFILE_AND_CONTAINER.md` | MC02 wrapper, MEMCARD_ROOT, registry order, version group, `e9f3bbb9`, `bdf5eea4` |
| Skater, stats, world, challenge system | `research/SAVE_SKATER_TEAM_GRAPHICS.md` | `00009946` (CAC), `f20e404a`, `1cf68bae`, `34dd3dfd` |
| Career | `research/SAVE_CAREER.md` | `710a6b95` (all nine leaves) |
| Photos, replays, parks | `research/SAVE_PHOTOS_REPLAYS_PARKS.md` | PHOTO / CFOTO / REPLY / SPARK containers, RMCDEL, LDATA |
| Recipe regeneration | `research/SAVE_RECIPE_REGEN.md` | how the CAC recipe is rebuilt from parts (ported: `save_cac_recipe.hpp`) |

## Which files a Skate 3 save is (R, real saves)

| Save | Xbox 360 (STFS "CON" package, console signed) | PS3 (savedata folder, title BLUS30464) | Contents |
|---|---|---|---|
| Profile | `ALIAS_SKATER` holding `SKATER.P` (+ `RMCDEL`) | `BLUS30464-ALIAS_SKATER\SKATER.P` | everything in MEMCARD_ROOT (below) |
| skate.Parks | `SPARK_SKATER`: `INDEX`, `DDATA`, `RMCDEL`, `N.H` + `N.B` per park | `BLUS30464-SPARK_SKATER\` | park layouts + screenshots |
| Photos | `PHOTO_SKATER` (replay-editor photos), `CFOTO_SKATER` (career photos) | `BLUS30464-CFOTO_SKATER\` | JPEG (+ DXT1 texture for CFOTO) |
| Replays / videos | `REPLY_SKATER` | `BLUS30464-REPLY_SKATER\` (`N.B` 15 MB) | replay preamble + DataMan frame stream |

Every file inside an Xbox package carries the same 0x1C-byte MC02 wrapper; the PS3 files are the bare payloads. Every payload starts
with its CRC word. Skate 2's saves (BLUS30253) use a larger payload and are not Skate 3's.

**RMCDEL** (the user's question; R, `SAVE_PHOTOS_REPLAYS_PARKS.md` 1.4): a 32-byte file of EA's RealMC save library ("rmcsave"),
u32 at +0 = the number of deleted `.H` / `.B` pairs whose space inside the STFS package the next save may reuse (STFS keeps a deleted
file's blocks allocated). `DeleteTask` 0x82EBB2D0 adds to it, `SaveMultiFileTask` 0x82EBCE28 / `VerifyFreeSpace` 0x82EBDDA0 read and
lower it, the directory listing hides it, and **no load path reads it**. All zero in every sample; a missing one is not an error.
The port ignores it. (`LDATA` is a third reserved metadata name with no producer in Skate 3.)

## SKATER.P (R)

```
Xbox wrapper (0x1C bytes, PS3 has none)
  +0x00 'MC02'
  +0x04 u32 file size        0x00280020
  +0x08 u32 0
  +0x0C u32 payload size     0x00280004
  +0x10 u32 0                                  (Crc32 of an empty header buffer)
  +0x14 u32 Crc32(payload)                     (over all 0x280004 payload bytes)
  +0x18 u32 Crc32(wrapper[0x00 .. 0x18))       (computed last: it covers +0x14)
Payload (0x280004 bytes)
  +0x00 u32 GetCRC(payload[4 ..])
  +0x04 16 bytes (zero)
  +0x14 MEMCARD_ROOT chunk header: tag 0x59F2D89B, version 0, length, flags (group)
  +0x24 the root's children (the component groups), then unused zero bytes to the end
```

`Crc32` (82EA9678) = CRC-32 polynomial 0x04C11DB7, MSB first, the register seeded with the complement of the span's first big-endian
word and run over the rest, the result complemented (`ea_memcard_crc`). `GetCRC` (8296E898, payload word 0 only) is the same with a
0 result stored as 0xFFFFFFFF (`ea_memcard_payload_crc`). Checked and re-created byte for byte on all 345 sample profiles
(`assets/tests/memcard_save_tests.cpp`, ctest `memcard_save_tests`).

### Chunks
Every chunk starts with 16 bytes: `tag`, `version`, `length` (u32 BE each), then a flag byte (1 = group) and 3 zero bytes. A group's
children fill `length` bytes after the header. A leaf's `length` counts its own header, its tuples and the 5-byte terminator. A reader
moves on by `16 + align4(length)` either way, so a leaf is followed by 16 bytes (plus alignment) of zero slack. Tags are
`hash33(name)` (init 0xFFFFFFFF, `h = h * 33 + c`): MEMCARD_ROOT, UNLOCKABLES, CAC, SKATER_PROFILE, online, STATISTICS, DYNAMICOBJECTS,
Sk8ChallengeSystem, ProgressionManager, and leaf names such as "ProfileBackEnd::Settings".

### Leaf bodies: tuple streams
A leaf body is a sequence of fields, each a big-endian u32 width then that many bytes (integers and floats big-endian, 1-byte
flags, fixed-width text, raw blobs), ending with a width-0 field and one zero byte. The game's reader copies the file's width with no
type check and keeps the default of any field missing at the end, so a writer must use the exact widths.

### The component tree and the loader's rules

```
MEMCARD_ROOT 59F2D89B
  a87dcaf2  { 2f201190 v1 = 0x401 }             the version group (tagged with registry[0]'s hash); 0x401 or every savable defaults
  a87dcaf2  { dc90b828 v1 }                     0 UnlockablesBackEnd                         (native_unlock_save.hpp)
  00009946  { 631bf1bc v8 }                     1 CACBackEnd: 5 skaters + 4 online graphics  (save_cac.hpp)
  e9f3bbb9  { b769659d v13, 900625f7 v5, 942814da v3, b3332152 v2 }   2 ProfileBackEnd: settings, profile name, music, god hand
  bdf5eea4  { bdf5eea4 v1 }                     3 online flag word
  f20e404a  { 128302a4 v21 }                    4 StatsBackEnd
  1cf68bae  { 42159ea4 v4 }                     5 DynamicObjectsBackEnd (moved world objects)
  34dd3dfd  { ad4fab48 v3, 5f4cad58 v1 }        6 Sk8ChallengeSystem: hull states, discovery
  710a6b95  { 3ebbfceb v0, cf5ea754 v3, cfa69f92 v1, 51b2ebb6 v1, a3bdd9cf v8, 8862c6f1 v0, 7d79549f v0, 039f1665 v1, 40dd4ce8 v2 }
                                                7 ProgressionManager: actions, challenges, rewards, Lua vars, team, brand, ...
```

`MemcardProfile::LoadData` 8251A940 matches top-level chunk i + 1 to registry entry i **in lock step** (a missing or reordered group
shifts every later one onto the wrong chunk), and each savable scans forward only for its leaves, so a writer keeps every group in
this order and the leaves in loader order. An empty group is fine (that savable keeps its defaults).
Variants seen: four saves from modded PS3 EBOOTs have a Settings leaf with one more 1-byte field (31 tuples) and 45056-byte cached
graphics; the port keeps those leaves raw.

## Xbox STFS packages (R for what the reader uses)
Header size at 0x340 gives the first hash table (aligned to 0x1000). The STFS volume descriptor sits at 0x379. Data block `n`
is at `first + (backing(n) << 12)`, where backing() steps over the hash tables, which take one or two blocks each depending on
the separation byte. File-table entries are 0x40 bytes. `StfsPackage` reads the file table and any file, contiguous or
chained through the level-0 hash entries' next-block links. It never writes: the packages are console-signed.

## The port (code map, status, how to continue)

### Files

| Code | What |
|---|---|
| `assets/include/skate3/assets/memcard_save.hpp` | the container: `decode_memcard_save` / `encode_memcard_save` (lossless: every byte outside what a codec rewrites stays), `MemcardChunk`, `TupleReader` / `TupleWriter`, both CRCs |
| `stfs_package.hpp` | Xbox package reader, `unwrap_xbox_save` |
| `profile_save.hpp` | `ProfileSave`: the player's SKATER.P (open from `SKATER.P` or an Xbox `ALIAS_SKATER` package, write atomically as an Xbox-layout SKATER.P), `make_profile_skeleton` (the layout the game's loader needs), `ensure_component` (inserts groups / leaves at their registry / loader position), typed accessors for unlocks, challenge status and skaters |
| `save_components.hpp` | the table of all 21 leaves (`save_component_table`: name, spec file, status) and the typed codecs: Settings, ProfileData, MusicPlayer, GodHand, online, Stats, DynamicObjects, challenge hulls, challenge discovery, ObservatoryActions, RewardData, SharedVars (Lua table reader/editor), TeamData, TeamBrand, RewardTracker, PlayerTime, ProgressionLocation |
| `save_cac.hpp` | the skaters: `CacBackEndData` (5 `CacRecordData` + 4 `CacUserGraphic`), record / Customizations codec; `cac::record_from_save` / `record_to_save` (create_skater.hpp) map slot 0 onto the editor's `cac::Record` |
| `save_cac_recipe.hpp` | `build_cac_recipe` (the game's recipe from a record's parts + Customizations + `CasDb`), `cac_recipe_hints` (what carries over from the old recipe); `CasDb` (cas_parts.hpp) now keeps every LOD, matvar names and the `<ud n="cas">` attributes |
| `content_save.hpp` | parks / replays / photos, read only: `ContentContainer` (folder or Xbox package), park info + body (`parse_saved_park`, `park_block_hash`), replay info + preamble, photo bodies, thumbnails |
| `save_hooks.hpp` | one documented `on_*` hook per component and content type (`apply_profile_save`, `apply_content_saves`), plus the write direction (`collect_settings`, `collect_team`, `read_team`) |
| `assets/tests/memcard_save_tests.cpp` | ctest `memcard_save_tests` over the user's sample folders (below) |

Every typed codec is lossless: decode then encode gives the leaf's exact tuples (fields are read into a struct by one visitor
per layout; a struct remembers how many tuples the leaf had and keeps any extra ones). Hand-edited oddities are kept raw (a stamp's
user-generated flag is the raw byte; a record that does not parse is kept whole as `CacRecordData::unparsed`).

### What the port does with each component

| Component | Status | Where it goes |
|---|---|---|
| unlocks `dc90b828` | applied + written | `main.cpp` (`session.saved_unlocks` -> Free Play roster); earned unlocks written back |
| skaters `631bf1bc` slot 0 | applied + written | Edit Skater (`CasSession::ensure_loaded` reads slot 0, Finish -> `save_record` writes it); at launch the saved skater is built and played (`main.cpp launch_player_skater`; `--hidden` scripted runs keep the default skater unless `--saved-skater`, `--default-skater` opts out) |
| skaters slots 1..4, cached online graphics | kept | `on_skaters` (no team-member or online-graphic system) |
| Settings `b769659d`, MusicPlayer mode `942814da` | applied + written | the pause menu's settings block (`on_settings`, `on_music_player`; `collect_settings` once the pause menu closes after a change); difficulty = the physics mode in use |
| ProfileData name `900625f7`, TeamData name / logo `a3bdd9cf` | applied + written | the Edit Skaters team screen (`TeamManagementScreen::profile`, `read_team` / `collect_team`) |
| challenge status `cf5ea754`, progression actions `3ebbfceb` | applied + written | the port's career (`viewer/examples/career_save.hpp`: `career_from_save` at profile open when the session has none, `career_to_save` whenever `missions::CareerProgression` changes; ids = `attrib_hash64` of the missions.csv / progression.json names; merge: unknown (DLC) ids stay, completions go to tier 0 and are never undone; scores / online-bonus / NEW lists kept) |
| startup answers (Settings difficulty / camera height, ProfileData name / new-profile flag, TeamData name / logo) | API ready | `save_hooks::read_startup_profile` / `write_startup_profile` for the first-run flow (`welcome_setup.hpp`, team screens) |
| everything else | kept | its `on_*` hook logs it (`SAVE_HOOK ...` lines); empty body |
| parks / replays / photos | read only | `apply_content_saves` -> `on_saved_parks` / `on_saved_replays` / `on_saved_photos` (empty) |

Every profile write shows the game's save icon (the orange disc with the lightning bolt: the save tag of `controls/autosave.apt`,
`save_indicator.hpp`) for at least 2 s, as TU3's autosave flow does, e.g. when leaving Edit Skater; it stays up across the reload.
The `PROFILE_SAVE`, `CAS_SAVE`, `SAVE_ICON` and `SAVE_HOOK` console lines show every step at run time.

### Where the files live
`<profile dir>` = `--profile-dir` (default `private/profile`, through `resolve_demo_asset`): `SKATER.P` (or an Xbox `ALIAS_SKATER`
package dropped in as is; the port then writes `SKATER.P` beside it) and the content containers (`SPARK_SKATER` package, or PS3
`BLUS30464-*_SKATER` folders). A save the port cannot decode is never overwritten: writes go to `SKATER.P.port-new`.
`private/cas/record.txt` stays a readable mirror of the skater; `private/cas/custom.s3skater` is the built skater and
`private/cas/profile.txt` the profile text it was built from (a launch rebuilds when they differ).

### Known limits
- **Recipe.** A CAC record stores its parts twice: the editor fields (what the port reads and writes) and the recipe
  (`CharacterEntity::Pack` output, what the game itself renders, regenerated by its CAS on exit). Edit Skater's Finish rebuilds it
  (`save_cac_recipe.hpp`, rules in `research/SAVE_RECIPE_REGEN.md`; byte-identical to the game's on all 732 PS3 sample records) from
  the cas_db the live skater reads, so the game shows what the port saved, and a skater made in the port is a valid game skater.
  Limits: a part that is in no cas_db the port has keeps the old recipe. Since 2026-11-03 the port reads the cas_db TU3 picks with
  the installed DLC packs (`assets/cas_sources.hpp`: the newest of base `_000` / Danny Way `_010` / After Dark `_012` / Skate.Create
  `_015`), so DLC parts rebuild too when the packs are found (`--dlc-dir`, `SKATE3_DLC_DIR`, `game_data/dlc`, the Xenia folder);
  without them DLC parts keep the old recipe as before. Which blank placeholder an online graphic uses is carried over from the old
  recipe (new ones count up from the pool start).
- Parts missing from the port's part database and online-graphic stamps are kept in the save but not shown in the port: with the
  base database 72 of 20751 installed parts in the samples, with the DLC `_015` database 38 (the rest are edited / unknown ids).
- The Xbox package itself (`ALIAS_SKATER`) is not written (console signed): copy the port's `SKATER.P` into a package with a save tool
  (or onto PS3 as `BLUS30464-ALIAS_SKATER\SKATER.P`, the payload without the 0x1C wrapper).

### Tests (`ctest -R memcard_save_tests`)
Over the user's sample folders (`logos/THE NEW WEBSITE/saves`, `xbox modding`, `ps3 modding`): 345 profiles (73 from Xbox packages)
decode and re-encode byte for byte; every typed codec re-encodes its leaf exactly; 1705 skater records parse, map to `cac::Record` and
back unchanged, and an edit lands; the Lua SharedVars table reads 5506 flags and edits in place; the profile skeleton and the
loader-order insertion and the repair of a partial save; Edit Skater's Finish into a new profile and into a real one, read back, with
the recipe rebuilt; the recipe rebuild over every record (`--cas-db`: 732 of 732 PS3 profile records byte-identical, 1664 of 1705 over
all samples, the rest are hand-edited saves or parts in no cas_db); 16 parks (block hash = DDATA), 6 replay preambles, 3 photos. The
four modded-EBOOT Settings leaves are reported as variants.

ctest `career_save_tests` (tools/deck_viewer/career_save_tests.cpp): a new career written and read back, a completion persisting
into tier 0, DLC ids kept through a merge, and the user's avcid save loading its career and staying unchanged on write.

### How to continue (for the next person)
1. Pick the component's `on_*` hook in `save_hooks.hpp`, read its comment and its section in the spec file.
2. Apply the parsed struct to the port's system in the hook (or from the system itself, as Edit Skater does through `ProfileSave`).
3. Add the write direction: a `collect_*` that rebuilds the struct from the system's state, decodes the existing leaf first so the
   fields the system does not own stay (`collect_settings` is the pattern), encodes it, `mark_dirty`, `write()`.
4. Change the component's status in `save_component_table()` and extend `memcard_save_tests`.
