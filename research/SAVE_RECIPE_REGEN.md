# Regenerating the CAC recipe blob from the part database

Goal: rebuild the `recipe` bytes of a `CACRecord` (SAVE_SKATER_TEAM_GRAPHICS.md 2.4, the `CharacterEntity::Pack` output) from the
installed part ids and the `Customizations` block, so the native port can rewrite it after a skater is edited.
Labels: **R** = verified byte-exact on the sample saves, **I** = inferred / not exercised by any sample.
Prototype and evaluation: `scratchpad/save/recipegen.py` (+ `casdb.py`, `corpus.py`, `regen_eval.py`, `firstdiff.py`, `rule_coverage.py`),
see section 9. Nothing in the repo was changed; no proprietary data is copied here (ids and attribute names only).

**Port (2026-11-01):** ported to C++ as `assets/include/skate3/assets/save_cac_recipe.hpp` (`build_cac_recipe`,
`cac_recipe_hints`; `CasDb` keeps every LOD, matvar names and the `<ud>` attributes). ctest `memcard_save_tests --cas-db <xml>` rebuilds
every sample record with the hints of its own recipe: 732 of 732 PS3 profile records byte-identical, 1664 of 1705 records over all
sample folders (the rest: parts in no cas_db, hand-edited recipes). Edit Skater's Finish (`CasSession::save_record`) rebuilds the recipe
whenever the look changed, with the hints of the old recipe (per-LOD shapes dropped for changed parts).

## 1. Result

Every recipe is regenerated from `installed[26]` + the record's own `Customizations` + the cas_db XML, and compared byte for byte
(`regen_eval.py`). Two inputs are *history*, not derivable from the parts (section 5, section 7): the placeholder id of a user-generated
stamp's decal, and whether a component list is in the "as loaded from a shipped recipe" shape. The "history supplied" row takes both from
the previous recipe of the same record (that is what the port can do for every component it did not touch); the "no history" row uses
the fresh-skater policy.

| Sample set | records | history supplied (R) | no history (placeholder policy) |
|---|---|---|---|
| PS3 `SKATER.P`, 148 saves, all records | 732 | **732 / 732 identical** | 395 / 732 (all 326 records without a user-gen stamp, 69 of 406 with) |
| PS3, unique records (md5 of the record) | 217 | **217 / 217** | 75 / 217 |
| PS3 + Xbox 118 files, all records | 1,337 | **1,309 / 1,337** (97.9 %) | 829 / 1,337 |
| PS3 + Xbox, unique records | 333 | **306 / 333** | 113 / 333 |

PS3 + Xbox, history supplied: 1,160 identical as plain Pack output, 149 identical with the per-list "as loaded" shape (section 6),
28 not regenerated, all explained (19 of them also contain as-loaded lists, section 6):

| not identical | n | why |
|---|---|---|
| part id absent from every cas_db (18) | 18 | hand-edited / modded saves (`colors\*`, `sam\MAIN`, `Sam with cool board`, ... ids such as `b278a4bfb3d6c400`, `dbe5ecdf58eb9a00` that exist in no database; their recipes still list them) |
| non-Pack header | 2 | `sam_new` (`f19 = 1`), `mike no crowbar` (recipe name `mike_prop`, a prop recipe) |
| recipe grammar does not parse | 2 | `no body to love`, `invisible(braclet)` (SAVE_SKATER_TEAM_GRAPHICS.md 2.14) |
| other | 6 | `ALIAS_SKATER` slot 1 (the *record's* colour 3 part id has a corrupted byte, `c1bfb20f..` vs `c1bfb2aa..`: the record is the edited copy, the recipe is intact), `uptwo` and `ethan_with_grip` (Feet diffuse texture id swapped to another material's decal texture), `mohawk helmet` (Hair LOD id edited), `xmas skater` and `ants` slot 0 (truck/wheel lists with edited ids) |

The rule set was fitted on the 732 PS3 records. The Xbox files are an independent check (603 parseable records, 577 identical, the 26 others are the
hand-edited ones above) except for two things learned from them: the female inner torso (the requirement is `InnerCutTypeRequired`, not `IsLayeredType`, which only
the male open jackets carry) and the as-loaded shape of section 6.
Rules fired on PS3 records (records, not lists): alt material 598, hair full <-> hat variant 134, hood-up removal of hat+hair 12,
InnerTorso hidden 95 / synthesized 4, necklace removed 4, wrist item hidden 4, sock hidden 340, sock kept by leg style 26,
sock forced to the tiny sock 148, user-gen decal 406. Branches never exercised by a sample are marked I below.

## 2. The cas_db source

The recipe's ids come from `data/content/recipe/createacharacter/cas_db_xfd1ca62f_*.xml` (the file `assets/src/cas_db.cpp` scans). Structure
(R, 3,607 materials, 523 models in the superset):

```
<mat id=M type=SHADER>  <ud n="cas"> <cas.X value=..>* </ud>  <sp id=TEXTURE chn=CHANNEL/>*          (3,328 base / 3,607 with DLC)
<comp n=SLOT> <mod id=MODEL n=NAME> <ud n="cas">..</ud>
      <lod idx=0|2 id=LODID arenaid=ARENA> <matinst> <matvar id=MATERIAL n=NAME/>* </matinst>+ </lod>x2 </mod>* </comp>
```

* **The database must include the DLC.** `cas_db_xfd1ca62f_000.xml` (base game, what `createacharacter.big` holds) is a subset of
  `_010.xml` < `_012.xml` < `_015.xml` (cumulative DLC copies, found under `skate 3 map file/work/skate3_dlc_*/raw/data/content/recipe/createacharacter/`
  and `ps3 modding/maptools/edat shi/edat_ripper/edat/...`). With the base file alone 716 of 732 PS3 records regenerate; the other 16 wear
  DLC hair / glasses / hat ids that only the 015 file knows. With `_015` all 732 do. Base parts resolve identically in both.
  The viewer now loads it from the DLC packs themselves (2026-11-03, `assets/cas_sources.hpp`): TU3 globs `cas_db*.recipe` over the
  base data and every DLC big and loads the highest version (sub_8257F9B8), so with the Skate.Create pack installed Edit Skater's
  part list, the live skater and Finish's recipe rebuild all use `_015` (side-session notes `cas-dlc.md`).
* `cas.*` attributes sit on the `<mod>` (Gender, HairStyle, HairModelType, Requires*, SupportsWristItem, ...) and on the `<mat>`
  (AlternateMaterialName, IsUsedInGame, SockStyle, ...). `private/menu/cas/parts.txt` carries the same columns, so the rule inputs of
  sections 3 and 4 are available there too; only `<lod id/arenaid>`, the `<matinst>` variant lists and the `<sp>` texture lists need the XML.

## 3. Field sources of one asset list

```
str slotName        <comp n>  of the (possibly substituted) model, written in ascending ASCII name order            R (all)
u32 nAssets = 1                                                                                                    R (8,457 / 8,457)
u64 assetId         the MODEL id actually worn: the installed model, except hair variant / tiny sock / synthesized inner torso (section 4)   R
u32 nModels = 2     one per <lod>: idx 0 then idx 2                                                                R
  u8  lod           <lod idx>
  u64 #1            <lod id>       the model-file id  (e.g. c76288edc9549780)    -- SAVE_SKATER_TEAM_GRAPHICS.md names this one "arenaId"
  u64 #2            <lod arenaid>  the 0x........03e38811 arena asset id (names the RX2; what cas_db.cpp's lod0_arena holds)   R (every list)
  u32 nGroups       number of <matinst> of that LOD: 1, except the female head's LOD 0 (2: one matinst with a long variant list plus a 1-variant matinst; 243 of 243 PS3 records) and the
                    unworn windbreaker_closed_male LOD 0 (2; I)
  nGroups x { u32 nMats = 1; u64 materialId; u32 nTex; nTex x { str channel; u64 textureFile } }
```

* **Two u64s per LOD**: the spec table's `arenaId, modelFile` order is value-for-value `<lod id>`, `<lod arenaid>` (the first is the hash-like id,
  the second the `...03e38811` arena id). Both are identical to the XML in every regenerated list.
* **materialId** is the same id in every group. For a Pack-built component it is also the same id in LOD 0 and LOD 2, even when that id is not in
  LOD 2's variant list (t-shirts: LOD 2 offers `0x1293..`, the recipe still has `0x1291..`; 842 PS3 lists). It is the *rendered* material, not always the
  installed one (section 4.1).
* **nGroups = 2** (female head, LOD 0): both groups carry the *same* material (the installed head material) and the same texture list (R, 243 / 243).
  The second matinst's own single variant (`lambert1`, `2c7f3817000208dd`) is not used by Pack output; it appears only in as-loaded components (section 6, 24 Xbox records).
* **textures** = the `<sp>` list of that material (R: every channel equals the XML except `decal`, section 5). Channel order: **ascending 32-bit FNV-1 hash of the
  channel name** (`h = 0x811c9dc5; for c: h = (h * 0x01000193) ^ c`), R for 31,204 of 31,224 real texture lists (the 20 exceptions are the `mike_prop` recipe):

  | blurmask | specular | alpha | normal | environment | decal | diffuse | decal2 |
  |---|---|---|---|---|---|---|---|
  | 0x00524bd6 | 0x2ce11842 | 0x4320045b | 0x4527c498 | 0x494f8678 | 0x4d7784b8 | 0x637daa05 | 0xab25ed9a |

  This settles the pairs the samples could not: **specular before alpha, environment before decal** (I for the hash being the actual key; they
  never share a material in cas_db, so regeneration cannot depend on it). The earlier note "pooled-string creation order" is superseded.

## 4. Which slots get a list, and with which model/material

Start from `installed[]`; drop an invalid slot and a part whose ids are not in the database (`unknown`: keep the old list if the part is unchanged). Then:

| # | rule | evidence |
|---|---|---|
| 4.1 | **Rendered material**: if the installed material is not `IsUsedInGame` and has a non-empty `AlternateMaterialName` whose partner (same model, matvar name = that name) is `IsUsedInGame`, the partner is written (the shop / unlock variant is rendered with its `_d` material). Applies to Feet (363 PS3 lists), SkateBoard (591), SkateWheel (264) | R; 0 lists otherwise differ from the installed material except through 4.2 |
| 4.2 | **Hair**: worn hat with `RequiresHairModelType = hat` -> the hair model with the same (Gender, HairStyle) and `HairModelType = hat`; no hat (or hat hidden) -> the `full` variant. The variant's own sole matvar is the material (not the installed one: `female_hair_straight_wavy` full has `..._ropa`, its hat variant `..._hat_..._mat`). Hat `RequiresHairModelType = none` -> **no hair list**. `full` -> full variant (I, no sample) | R 134 PS3 lists (this is the spec's "140 lists with asset != installed model": 134 hair + 6 sock) |
| 4.3 | **Hood-up hoodies**: `OuterTorso.RequiresRemovalOfComponents = "Hat,Hair"` (equivalently `RequiresHairModelType = none`) removes the Hat and Hair lists. Hat `RequiresRemovalOfComponents = "Glasses"` (4 hats) removes the Glasses list | R: hood-up 12 PS3 + 7 Xbox records; hat -> Glasses 1 Xbox record (the 12 PS3 `missing:Glasses` mismatches seen first were DLC glasses, not this rule) |
| 4.4 | **InnerTorso**: a list exists iff the outer torso has `InnerCutTypeRequired` (open jackets / zip hoodies, 18 models). It is the installed inner torso, or, when none is installed (4 of 5 PS3 cases, 8 Xbox records), the inner torso whose `InnerCutType` equals the requirement (male `under open long sleeve` = `ae9ed937cdae2b01 / 1e2a03e38817`, female `under shortsleeve` = `99682ac8c94c94ac / 237903e38817`). Any other outer torso: an installed inner torso is **not** listed (95 PS3 records). `shirt_ls_buttonup_male_top_button_only` has the requirement but no sample (I) | R |
| 4.5 | **Jewellery** is not listed when the outer torso has `IsNecklaceRemoved = yes` (59 models; 4 PS3 records, 8 Xbox) | R |
| 4.6 | **WristItem** is not listed when the Arm model has `SupportsWristItem = no` (2 arm models, `male_arms_wristdown` seen; 4 PS3 records, 1 Xbox) | R |
| 4.7 | **Sock**: listed only if (a) pants have `LegModelRequired = legs_tight` or `RequiresSockStyle = tiny`: the list is then **always `socks_tiny_female` (`e901c7651adf0e17 / 2c7f381700092eca`)**, also for male skaters and whatever sock is installed (148 PS3 records; modelled as "last Sock model with `SockStyle = tiny`", the unisex `socks_tiny` is never used); or (b) the installed Leg model has `RequiresSockStyle` short / long / tiny: the installed sock (26). Otherwise the installed sock is **hidden** (340 PS3 records: long pants, knee pants without a socked leg). A sock must be installed for either case (no sample without one under tight pants) | R |
| 4.8 | Every other installed part gets its list unchanged: Arm, Leg, Rostral, Feet, Organ, SkateBoard, SkateTruck, SkateWheel, Pants, Glasses, Hat, OuterTorso, Accessory, WristItem, Jewellery. Slots never installed in any save (Torso, Misc, Equipment, Skeleton, Beard, Underwear, Belt, Piercings) never get a list | R |
| 4.9 | `male` is not an input: the gender enters only through the part ids and the Customizations `isMale` byte (the record's own) | R |

`unknown part ids`: 18 of the 8,914 installed ids and the lists built from them are not in the XML of the base game; with the DLC xml only edited ids are left.

## 5. Stamps and the `decal` channel (the only texture that differs from the XML)

A Customizations stamp applies to the list whose **asset id equals the stamp's `partModel`** (not "by key": key 3 hits the OuterTorso on 6 records;
a stamp whose part is no longer worn is dropped, 253 stamps). Then, in stamp-key order (R):

* built-in stamp (`isUserGen = 0`, valid `stampMaterial`): `decal` := the `decal` texture of the `stampMaterial` (a Misc `logo_object` material); 894 PS3 lists (Hat 309, SkateBoard 337, Arm 214, OuterTorso 34).
* user-generated stamp (`isUserGen = 1`, `stampMaterial` invalid): `decal` := a **placeholder from a pool of 23 blank logo materials**
  (`logoEmpty_diffuse_N_tga_Mat`, Misc materials `0x1cac..0x1cc2`, decal textures `0x186d03e38818 .. 0x188303e38818`; ids 0x186d..0x187b seen).
  Within a record the ids rise in the order of the FNV-1 hash of the slot name = OuterTorso, Leg, Arm, Hat, SkateBoard (R, 193 / 193 records with two or more).
  **Which pool entry the first one gets (offset 0..14) and the gaps between entries is session state** (the allocator's history in the CAS session that
  last wrote the record): not derivable, and identical skaters in different saves differ. I: any pool entry is valid for the game since the real
  graphic is bound by URL at run time. Policy: reuse the old recipe's ids for stamps that stay, else consecutive from `0x186d03e38818` in that order (`DYN_BASE`).
  The 326 PS3 records without a user-gen stamp regenerate exactly regardless; the 406 with one regenerate exactly only with the old ids.
* empty stamp (no path, invalid material): `decal` stays at the XML value (Arm 92, Leg 56 lists).
* The override is written only on a LOD whose `<matinst>` offers the stamped material: for the stampable t-shirts only LOD 0 (LOD 2 keeps `0xf96..`), for
  hoodies, jackets and `arms_*_wholetorso` both LODs (R; 1,670 lists overridden, 127 lists whose LOD does not offer the material stay at the XML value). I: no sample has a non-empty stamp with `location = -1`.

## 6. Components "as loaded" (per-LOD shape) - Xbox only, 168 of 603 parseable Xbox records

Pack writes each component as it currently exists. A component loaded from a *shipped* (authored) recipe and never rebuilt by the CAS assembler has its own
LOD 2 variant and its own extra-group variant: LOD 2 material = the LOD 2 matvar with the same `diffuse` texture (unique in 179 of 179 lists), group 2
material = the group's own matvar (`lambert1`), and the stamp decal is not bound on LOD 2 (its material differs from the stamped one). It is a *per list* property
(one record mixes 1 as-loaded list with 7 Pack-shaped ones), found in the shipped default skaters (new-career slots 1..4, e.g. with `shirt_ls_buttonup_male_open`; 159 OuterTorso, 24 Rostral, 20 Hair lists) and in
skaters whose OuterTorso / Hair / head were not touched since. Regeneration reproduces it exactly (149 / 168 records, the other 19 are in the hand-edited table)
when told which lists are as-loaded; no PS3 sample has one. Port rule: **if a component's part is unchanged, keep its old list** (this also keeps its placeholder id).

## 7. Header, Customizations, trailer

* Header (R, 732 PS3 + 436 Xbox recipes): `u32 7`, `str "cas_db"`, `u32 3`, `u32 25`, `u32 2`, `u32 nLists`. Deviations are hand edits (`f19 = 1`, `mike_prop`).
* `u8 1` then the **record's own** `Customizations` block, with two changes (R, all 732; the spec's "identical in only 144 of 732" is fully explained):
  1. the **stamps are sorted by key** (0..4); the record keeps them in map/insertion order (e.g. 4, 2, 3, 0, 1): 577 differing records differ only in that;
  2. when **no Hair list is written** (4.2 none / 4.3), the colour entry of slot 1 (hair) has `partModel = partMaterial = kInvalidPartID` (12 / 12); every
     other colour entry, including the hat colour under a hood-up hoodie and the sock colour of a hidden sock, is copied unchanged.
  Colours, morphs, placement/location words, `isMale`, `isTopless` and everything else are bit-identical to the record's. There is no "newer record copy":
  the record is the editor state and the recipe is that state serialised in key order; the only mismatches left are hand edits.
* Zero padding to a multiple of 4, then `u32` = number of bytes before it (= recipe length - 4); the record's `S` (+4 and +12) = the recipe length (R, 732 / 732).

## 8. Port recipe (algorithm)

```
comp = components(installed)                     # section 4: substitution, hiding, alt material
decal[slot] = stamps(comp, customizations)       # section 5: stamp.partModel == asset id; pool ids from the old recipe or DYN_BASE
for slot in sorted(comp):                        # ASCII order
   emit slot name, nAssets=1, assetId, nModels=2
   for lod in (0, 2): emit lod, <lod id>, <lod arenaid>, nGroups = #matinst,
        per group: nMats=1, material (same for all groups/LODs), textures sorted by FNV-1/32(channel), decal replaced on LODs that offer the material
emit 1, Customizations(record's, stamps sorted by key, hair colour part cleared if no Hair list), zero pad, trailer
keep an old list instead when its part (model, material, stamp) did not change   # preserves placeholder ids and as-loaded shapes
```

`cas_db.cpp` must additionally keep, per model: the `<ud>` attributes of 4.x, both `<lod>` entries (`id`, `arenaid`, the full variant list of every `<matinst>`) and, per
material, `AlternateMaterialName`, `IsUsedInGame`, `SockStyle` and the `<sp>` list in file order; and it has to read the DLC xml.

## 9. Files (all under `C:\Users\manni\AppData\Local\Temp\claude\M--Skate-3-Modding-and-saves-Native-build\6d575f9c-09fa-4b77-97e9-1ec3f6b4df52\scratchpad\save\`)

| file | purpose |
|---|---|
| `recipegen.py` | `Gen.regen(installed, male, custom, comp, dyn, per_lod)`, `hints_from_recipe(old_recipe)`; `python recipegen.py <SKATER.P>` regenerates and compares all records of a save |
| `casdb.py` | cas_db XML loader (`load(path)`; default = the DLC `_015` file, `XML000` = base) |
| `corpus.py`, `savelib.py`, `cacrec.py` | save / record / recipe parsers and encoders (read only access to the sample saves) |
| `regen_eval.py` | the tables of section 1 (`python regen_eval.py [-v]`), `firstdiff.py` first differing field, `rule_coverage.py` rule hit counts, `final_eval.txt` its output |

Open items (I): the placeholder pool allocation order beyond the within-record order, the three unexercised branches (hat `full`, top-button-only inner torso, stamps with `location -1`),
the `windbreaker_closed_male` two-group LOD 0, a missing hat-variant of a hair (fall back to the same model), and whether the game would accept stamps/decals in a different pool entry.
