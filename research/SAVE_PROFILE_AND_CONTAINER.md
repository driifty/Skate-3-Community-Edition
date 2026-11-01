# SKATER.P: MC02 wrapper, MEMCARD container, savable interface, profile / settings components

Date: 2026-11-01. Build analysed: the project's TU3 Xbox 360 image (`research/private/tu3/tu3-mapped.bin`, base `0x82000000`),
read with the ReXGlue disassembler and an IDA 9.5 scratch copy that has partial symbols. Labels: **R** recovered (read in
code or data, addresses given, or measured on real saves), **I** inferred, **NF** not found. The base-XEX/TU3 identity warning
in `PROJECT_MEMORY.md` still applies: addresses describe the analysed image.

Scope: the 0x1C-byte MC02 wrapper; the payload (CRC, MEMCARD_ROOT, chunk tree, tuple encoding, padding); the
`IMemcardSavable` interface and the component registry; the save and load call flow; and these leaves: version marker
`a87dcaf2/2f201190`, `online` `bdf5eea4/bdf5eea4`, and the `SKATER_PROFILE` group `e9f3bbb9` (`b769659d`, `900625f7`, `942814da`,
`b3332152`). Other groups are other documents (see `SAVE_FORMAT.md`).

## 0. Result in ten lines

1. **R** Wrapper words 5 and 6 are `Crc32(payload[0..0x280004))` and `Crc32(wrapper[0..0x18))`; `Crc32` is the plain MSB-first
   0x04C11DB7 CRC described in 2.1 (no zero remap). Write: `82EBE348` (profile, multi-file) and `82EB2D88`. Load check: `82EB40A0`.
2. **R** Payload word 0 is `Sk8::GetCRC(payload+4, 0x280000)` (`8296E898`): the same CRC, but a result of 0 becomes `0xFFFFFFFF`.
3. **R** Every tag is a 33-hash of a string: `h = 0xFFFFFFFF; h = h*33 + c` (`8251A150`). `59F2D89B` = "MEMCARD_ROOT", `2F201190` =
   "IMemcardSavable::SaveMemcardSaveVersion", `A87DCAF2` = "UNLOCKABLES", `E9F3BBB9` = "SKATER_PROFILE", `00009946` = "CAC",
   `BDF5EEA4` = "online", `F20E404A` = "STATISTICS", `1CF68BAE` = "DYNAMICOBJECTS", `34DD3DFD` = "Sk8ChallengeSystem",
   `710A6B95` = "ProgressionManager"; leaf tags are hashes of "ProfileBackEnd::Settings" (`B769659D`), "...::ProfileData" (`900625F7`),
   "...::MusicPlayer" (`942814DA`), "...::GodHandSettings" (`B3332152`).
4. **R** The group order in the file is the order in which the savables were constructed (the registry order); the **loader matches
   file chunk *i+1* to registry entry *i* in lock step** (`8251A940`). A missing or reordered group makes that group and
   normally every later one fall back to defaults (3.3). A writer must emit all 8 groups, in order.
5. **R** Leaf `length` counts its own 16-byte header; group `length` does not; the next chunk starts at `chunk + 16 + align4(length)`
   for both (so every leaf is followed by 16 bytes of zero slack).
6. **R** A rewriter built only from this document (tags, versions, tuples) reproduces **259 of 259 real SKATER.P files byte for byte**,
   including both wrapper CRCs and the payload CRC (148 website saves + 111 Xbox black-box saves; 2.6).
7. **R** `e9f3bbb9` = `ProfileBackEnd` (BackEnd module 7, singleton `dword_8306707C`): 4 leaves written by `82500428` in the order
   Settings v13 (30 tuples), ProfileData v5 (7), MusicPlayer v3 (104), GodHandSettings v2 (1).
8. **R** The loader checks versions only for ProfileData (5 or 3), MusicPlayer (3) and GodHandSettings (2); Settings and `online`
   are read without a version check and missing trailing tuples keep their defaults (3.3).
9. **R** `bdf5eea4` is the savable registered as "online" (BackEnd module 8, object size 712): one int at `object+640`, default 0.
10. **NF** What triggers autosave from Lua scripts; bit meanings of two flag words; consumers of five settings bytes (section 7).

## 1. Evidence and cautions

* Symbols: the IDA database has partial symbols whose names are attached to the **wrong neighbour** in places. Use addresses.
  Examples: vtable `822FD948` is labelled CACBackEnd but is ProfileBackEnd's `IMemcardSavable` vtable (its constructor
  `824FADF8` assigns it); vtable `822FDC28` is labelled ProfileBackEnd but holds `DynamicObjectsBackEnd::SaveData`.
* The IDA type library (`tSettings`, `tMusicPlayer`, `eSk8FEGameOptions`) comes from another build. Its field offsets and enum values
  do **not** match TU3 (TU3 option ids reach 34, the library's stop at 24). Every offset below was read from the TU3 disassembly.
* Real saves: 148 `THE NEW WEBSITE\saves\*\SKATER.P` and 111 `xbox modding\black box\...\SKATER.P` (all 259 are MC02-wrapped, 0x280020
  bytes). Read only.
* Reproduction scripts (not in the repo, scratch only): `...\scratchpad\prof\rebuild.py` (parser + spec-derived writer + checksum
  proofs), `survey.py` (per-tuple value histogram over all saves), `h33.py`.

## 2. Byte layouts

### 2.1 MC02 wrapper (R)

The file `SKATER.P` inside the Xbox save package entry `ALIAS_SKATER` (I: type prefix "ALIAS" is returned by `8251AC28`, name "SKATER" is passed to `InitFilename`; `SAVE_FORMAT.md` confirms the package name on real saves) is:

| Offset | Size | Value | Meaning | Where |
|---|---|---|---|---|
| 0x00 | 4 | `4D 43 30 32` ("MC02") | magic, checked on load | `82EB40A0` (`v62 != 1296248882`) |
| 0x04 | 4 BE | `0x00280020` | total file length = `0x1C + headerLen + bodyLen` | load: must equal the file size the container reports |
| 0x08 | 4 BE | `0` | length of the optional "header" buffer (empty for SKATER.P) | |
| 0x0C | 4 BE | `0x00280004` | length of the body buffer = the payload | |
| 0x10 | 4 BE | `0` | `Crc32(header buffer)`; `Crc32` of fewer than 4 bytes is 0 | |
| 0x14 | 4 BE | e.g. `0x4844E9CC` | `Crc32(body)`, all 0x280004 payload bytes (including payload word 0) | |
| 0x18 | 4 BE | e.g. `0x2AAC5D32` | `Crc32(bytes 0x00..0x17 of this header)` | |
| 0x1C | 0x280004 | payload | | |

**`Crc32`** (`RealmcIface` function `82EA9678`, table at `83048388`; `Sk8::GetCRC` `8296E898` uses the same table at `82164B50`):

```
Crc32(b, n):  if n < 4: return 0
  c = ~BE32(b[0..4))                                   // seed is the complement of the first big-endian word
  for each remaining byte x:  c = TABLE[c >> 24] ^ (c << 8) ^ x      // MSB-first, polynomial 0x04C11DB7
  return ~c                                            // NO zero remap
GetCRC(b, n) = Crc32 with: if result == 0 return 0xFFFFFFFF            // payload word 0 only
```

Test vector: `Crc32("123456789") = GetCRC("123456789") = 0x74527081`. The repo's `native_profile_crc` / `ea_memcard_crc`
implement `GetCRC`; using it for the wrapper words differs only in the 2^-32 case that the CRC is 0.

**Worked example** (website save `B4KR\SKATER.P`):
`4D433032 00280020 00000000 00280004 00000000 4844E9CC 2AAC5D32`, then payload word 0 `F2E84510`.
`Crc32(payload) = 4844E9CC`, `Crc32(first 24 bytes) = 2AAC5D32`, `GetCRC(payload[4..]) = F2E84510` (all three recomputed).

**Write path (R).** The profile is a *multi-file* save (`MemcardProfile::SaveData` `8251A818` calls `InitMultiFile`,
`GenerateSaveData` `8251AC60` queues a `FileData{name "SKATER.P", buffer = payload, length 0x280004}`).
`RealmcIface::SaveMultiFileTask::SaveFile` (`82EBE348`) writes two blocks: the 28-byte header above and the payload.
`SaveTask::SaveDataRegular` (`82EB2D88`) is the single-file twin (three blocks: header, header buffer, body) with the same words.
`SaveDataChunked` (`82EB2EB0`) is the large-file variant; its running CRC (`CalcChunkSignature` `82EBF720`: chunk 0 is `Crc32`, later chunks
continue the register) equals the one-shot CRC, so the file bytes are the same format.

**Load validation (R, `LoadTask::ReadFileLayer2` `82EB40A0`, `VerifyDataIntegrity` `82EB45B0`).** Any failure returns
`CR_CORRUPTFILE`: (1) 28 bytes read; (2) word0 == "MC02"; (3) word1 == the file size; (4) `Crc32(first 24 bytes)` == word6;
(5) header and body are read in chunks, each chunk CRC'd with `CalcChunkSignature`; (6) the bytes actually read for each part equal the
stored lengths (words 2 and 3); (7) the computed header and body signatures equal words 4 and 5 (the header check is skipped
when no header bytes were read). The body buffer the game provides for the profile is 0x280004 bytes (`8251AF20`), so any other body
length is unsupported (I: it would not fit the buffer).

**Container extras (R/I).** The Xbox package that holds `SKATER.P` also holds a 32-byte all-zero file `RMCDEL` (seen next to
`SKATER.P` in the website folders). The string `RMCDEL` is a Realmc constant (`8205FC54` and neighbours); the code that creates it
was not traced (I: placeholder entry of the Realmc save namespace). The STFS packaging itself is `SAVE_FORMAT.md`'s subject.

### 2.2 Payload (R)

All integers big-endian. `P` = payload start (file offset `0x1C` with the wrapper; 0 in a bare PS3 file).

| Payload offset | Size | Content | Source |
|---|---|---|---|
| 0x00 | 4 | `GetCRC(P+4, 0x280000)`; 0 maps to `FFFFFFFF` | `GenerateSaveData` `8251AC60` (`GetBufferCRC` `82BF8418`) |
| 0x04 | 16 | zero (the whole buffer is zero-filled from byte 4 first: `MemFill32(P+4, 0, size-4)`) | `8251AC60` |
| 0x14 | 16 | MEMCARD_ROOT chunk header: tag `59F2D89B`, version 0, length `L`, byte `0x01` (group) + 3 zero bytes | `8251AC60` |
| 0x24 | `L` | the top-level chunks (version group, then the 8 registered groups) | |
| 0x24+`L` .. 0x280004 | | zero | |

`L` = (end of the last group) - (P+0x24). B4KR: `L = 0x220ED0`.

The loader (`MemcardProfile::LoadData` `8251A940`) never reads the root tag, version, length or flag byte: it starts at P+0x24. The CRC
is the only payload-level check. A writer should still emit the root exactly as the game does.

**Chunk header (16 bytes, `EA::Memcard::MemcardChunk`):**

| +0 | +4 | +8 | +12 | +13..+15 |
|---|---|---|---|---|
| `ID` (tag) | `Version` | `Size` | `isNestedChunk` byte: 1 = group, 0 = leaf | 0 (zero in all 259 files) |

* **Group**: `Version` = 0, `Size` = sum of its children's `16 + align4(childSize)` (the group's own 16 bytes are not counted),
  children start at +16. (`8251AC60`: `i->Size = mpChunk - i - 16`.)
* **Leaf**: `Version` = the number passed to `StartWriteChunk`; `Size` = 16 + tuple bytes + 5, **including** the 16-byte header
  (`EndWriteChunk` `8251A338`: `Size = tupleEnd - chunkStart`); body at +16.
* **Next chunk** (both kinds, writer and the loader's skip logic): `chunk + 16 + align4(Size)`. For a leaf this is 16 bytes past its
  aligned end, so the file has a zero gap after every leaf. The gap is never written; the buffer is zeroed first.
* A group may contain several leaves; all leaf tags used under one group are different.

**Worked layout** (B4KR, offsets from P):

```
0x000024 a87dcaf2 v0 len 0x30   flag 1      <- version group (tag = hash of the FIRST registered savable, UNLOCKABLES)
  0x000034 2f201190 v1 len 0x1d             <- tuples {w4 00000401} {w0}+00
0x000064 a87dcaf2 v0 len 0x2934 flag 1      <- UNLOCKABLES data
  0x000074 dc90b828 v1 len 0x2921
0x0029a8 00009946 ... 0x110948 e9f3bbb9 v0 len 0x534 flag 1      <- SKATER_PROFILE
  0x110958 b769659d v13 len 0xcd   0x110a38 900625f7 v5 len 0x89   0x110ad4 942814da v3 len 0x371   0x110e58 b3332152 v2 len 0x21
0x110e8c bdf5eea4 v0 len 0x30 -> 0x110e9c bdf5eea4 v1 len 0x1d        <- "online"
0x110ecc f20e404a, 0x116ae4 1cf68bae, 0x12532c 34dd3dfd, 0x1287bc 710a6b95 (ends at 0x220EF4 = 0x24 + L)
```

Sizes cross-check: Settings 16 + 184 + 5 = 205 = 0xCD; ProfileData 16 + 116 + 5 = 0x89; MusicPlayer 16 + 860 + 5 = 0x371; GodHand 16 + 12 + 5 = 0x21.

### 2.3 Tuple stream (leaf body) (R)

A tuple is `u32 width` then `width` raw bytes. Typed writes are only a width choice (all big-endian):

| Writer (vtable slot) | Width | Notes |
|---|---|---|
| `WriteInt/WriteUInt` (+0x14/+0x18) | 4 | |
| `WriteFloat` (+0x1C) | 4 | IEEE bits |
| `WriteBool` (+0x20) | 1 | 0/1 |
| `WriteUInt64` (+0x24) | 8 | |
| `WriteData(ptr, n)` (+0x28) and `WriteString(ptr, n)` (+0x10 forwards to it) | n | strings are written as the whole fixed buffer (32 bytes), not a C string |

**Terminator:** `EndWriteChunk` zero-fills 20 bytes at the tuple cursor but advances only **5**: a width-0 tuple (4 zero bytes) plus one
zero byte. The stored leaf `Size` includes those 5 bytes.

**Reading** (`ReadHelper` `8251A580`, `GetNextTuple` `8251A658`): the read functions (`ReadString/Int/UInt/UInt64/Float/Bool`, vtable
+0x34..+0x48, **all the same function** `8251A578`) copy exactly the *file's* tuple width into the destination, with **no type or size check**.
After a read the cursor moves to the next tuple; at the width-0 terminator (or past `mpEndOfBuffer`) the cursor becomes null and every
later read returns false and **leaves the destination unchanged**. So a leaf with fewer tuples than the loader asks for keeps the
default of the missing fields, and extra tuples are ignored. A writer must use the exact widths in section 4.

### 2.4 Component registry and file order (R)

`RegisterForSave(name)` (`8251A150`) stores `mNameHash = hash33(name)` and appends `this` to the global vector
`begin=dword_8309A750, end=dword_8309A754, capacity=dword_8309A758` (grows via `8252B800`). Constructors run in the BackEnd
initialiser `824FBAB8` and in `Workspace::InitWorkspace` `8285B780`. The file order proves this order on all 259 saves.

| # | Name (hash) | Registered by (call site) | Savable vtable: Save / Load / Default | Leaves written (tag v) |
|---|---|---|---|---|
| 0 | UNLOCKABLES `a87dcaf2` | `UnlockablesBackEnd` ctor `825039F0` (`824FBDFC`) | `822FD8D0`: `82505150` / `82505000` / `82505208` | `dc90b828` v1 |
| 1 | CAC `00009946` | `82519258` (`824FBE64`) | `822FE328`: `825199B8` / `82519878` / `82519B90` | `631bf1bc` v8 |
| 2 | SKATER_PROFILE `e9f3bbb9` | `ProfileBackEnd` ctor `824FADF8` (`824FBEC8`) | `822FD948`: `82500428` / `824FFB90` / `825009E8` | `b769659d` v13, `900625f7` v5, `942814da` v3, `b3332152` v2 |
| 3 | online `bdf5eea4` | inline in `824FBAB8` (`824FBF64`) | `822FD858`: `82506AC8` / `82506B38` / `82506BD0` | `bdf5eea4` v1 |
| 4 | STATISTICS `f20e404a` | `StatsBackEnd` ctor `8250CFF8` (`824FC18C`) | `822FDB88`: `8250F130` / `8250ED50` / `8250F590` | `128302a4` v21 |
| 5 | DYNAMICOBJECTS `1cf68bae` | inline in `824FBAB8` (`824FC2E4`) | `822FDC28`: `82510698` / `82510520` / `825107B8` | `42159ea4` v4 |
| 6 | Sk8ChallengeSystem `34dd3dfd` | `8254EDF0` (`8285BA3C`) | `822FED38`: `825528C8` / `825529A8` / nullsub `82B61BB8` | `ad4fab48` v3, `5f4cad58` v1 |
| 7 | ProgressionManager `710a6b95` | `827CC3B8` (`8285BA98`) | `82311840`: `827CE580` / `827CE7B0` / nullsub | `3ebbfceb` v0, `cf5ea754` v3, ... |

Entries 6 and 7 have **no DefaultData** (nullsub): a mismatch leaves their in-memory state as constructed, not reset.

### 2.5 `EA::Memcard::IMemcardSavable` (R)

Object layout (savable sub-object): `+0 vtable`, `+4 mNameHash`, `+8 mpChunk` (current chunk), `+12 mpEndOfBuffer`, `+16 mpCurrChunkTuple`, `+20 mPopupID`.
In `ProfileBackEnd` the sub-object sits at `object+12`. Vtable (`IMemcardSavable` base `822FE2B0`):

| Slot | Address | Function |
|---|---|---|
| +0x00 | `824FA830` | destructor |
| +0x04 | `8251A310` | `StartWriteChunk(id, version)`: `mpChunk->ID = id; ->Version = version; cursor = mpChunk + 16` |
| +0x08 | `8251A2D0` | `StartWriteChunk(const char* name, version)`: hash33(name) then slot +4 |
| +0x0C | `8251A338` | `EndWriteChunk`: zero-fill 5 bytes, `Size = cursor - chunk`, `mpChunk += 16 + align4(Size)` |
| +0x10 | `8251A3B0` | `WriteString(ptr, n)` -> slot +0x28 |
| +0x14 / +0x18 | `8251A3D0` / `82E1F3E8` | `WriteInt` / `WriteUInt` (4 bytes) |
| +0x1C, +0x20, +0x24 | `8251A418`, `8251A460`, `8251A4A8` | `WriteFloat` (4), `WriteBool` (1), `WriteUInt64` (8) |
| +0x28 | `8251A4F0` | `WriteData(ptr, n)`: store `n`, then bytes |
| +0x2C | `8251A6F8` | `StartReadChunk(id, uint* outVersion)`: scans forward from `mpChunk` (step `16+align4(Size)`) for `ID == id` until `mpEndOfBuffer`; on a hit sets `mpChunk` and the tuple cursor and returns the chunk's `Version` |
| +0x30 | `8251A6B8` | `StartReadChunk(const char* name, uint* outVersion)` |
| +0x34..+0x48 | `8251A578` | `ReadString/Int/UInt/UInt64/Float/Bool(void* dst, bool advance)` -> `ReadHelper` |
| +0x4C | `8251A600` | `ReadData(void** ptr, uint* n, bool advance)`: pointer to the tuple data, no copy |
| +0x50 | `8251A778` | `GetNextChunkID(uint*, bool advance)` |
| +0x54 | `8251A150` | `RegisterForSave(name)` |
| +0x58 / +0x5C / +0x60 | per class | `SaveData` / `LoadData` / `DefaultData` (pure in the base) |

Because `StartReadChunk` scans **forward only** from the chunk found last, the leaves inside a group must appear in the order the
loader asks for them (ProfileBackEnd: Settings, ProfileData, MusicPlayer, GodHandSettings). The scan is not bounded by the group:
`mpEndOfBuffer` is `P+0x280000`.

## 3. Save and load flow

### 3.1 Building the payload (R, `MemcardProfile::GenerateSaveData` `8251AC60`)

```
buf = 'P' data buffer (0x280004 bytes: GetDataBufferSize(80) = 0x280000 + 4, 8251AF20)
zero buf[4 .. 0x280004)
buf[20] = hash33("MEMCARD_ROOT"); buf[32] = 1                       // root header; version 0
end = registry[0]->SaveMemcardSaveVersion(buf + 36, bufEnd)         // 8251A1F0: group (tag = registry[0].hash, flag 1),
                                                                    //   leaf "IMemcardSavable::SaveMemcardSaveVersion" v1 = { WriteInt(1025) }
for each savable s in registry order:                               // 8251AC60 loop
    chunk(end).ID = s.mNameHash; flag byte = 1; s.mpChunk = end + 16
    s.SaveData()                                                    // vtable +0x58: StartWriteChunk / Write* / EndWriteChunk per leaf
    chunk.Size = s.mpChunk - chunk - 16; end = s.mpChunk
buf[28] = (end - buf - 36)                                          // root length L
buf[0]  = GetCRC(buf + 4, size - 4)
```

`SaveData` entry: `MemcardProfile::SaveData` `8251A818` (also `InitX360SaveInfo`), `OnSaveDone` `8251EDA8` (sets `mProfileSaved`,
frees the buffers, notifies the front end). `MemcardManager::Save` `82BF8910` runs `memFile->SaveData`, then issues the multi-file save
(`SaveMultiFileTask::SaveFile` `82EBE348`, wrapper in 2.1).

### 3.2 Loading (R, `MemcardProfile::LoadData` `8251A940`)

Call chain (R for each link's role, I for the async glue): sign-in / boot flow (`Sk8IFEMemcard::OnSignInComplete` `82521540` sends flow
message 32, `OnBootupCheckDone` `82521318` message 33) -> `StateMemcardLoadFlow` -> `XenonMemcardManager::Load` `82BF8C18` ->
`LoadTask`/`LoadMultiFileTask` (`82EB3A40`, `82EBE4C0`) -> `ReadFileLayer2` (wrapper checks, 2.1) -> `MemcardManager::LoadDone` `82BF6858`
-> `MemcardProfile::LoadData`:

```
profile->ResetToDefault()            // 8251AEB8: calls DefaultData (vtable +0x60) of EVERY registered savable
ProfileBackEnd::Reset(825009F0)      // and once more explicitly
mProfileLoaded = mProfileSaved = mbIsUsingSavedProfile = false
if !IsCrcPass('P'):  return          // 82BF8330: GetCRC(P+4, 0x280000) == word0 (exact; the stray "+v4" term is 0 here). Sets mLoadDataCrcFailed
SortSavables()
v = registry[0]; v.mpChunk = P+52 (first child of the first group); v.end = P+0x280000
if v.StartReadChunk("IMemcardSavable::SaveMemcardSaveVersion") && v.ReadInt() == 1025:
    c = P+36 + 16 + align4(size of the first group)                  // the SECOND top-level chunk
    for s in registry (in order):
        if s.mNameHash == c.ID:  s.mpChunk = c + 16; s.end = P+0x280000; s.LoadData()      // vtable +0x5C
        c += 16 + align4(c.Size)                                     // advances for every registry entry, match or not
else:
    for s in registry: s.DefaultData();  ProfileBackEnd::SetProfileName(&mpFilename[6])     // name = file name after "SKATER"
mProfileLoaded = mProfileSaved = mbIsUsingSavedProfile = true
```

`LoadDone` then calls `OnLoadDone` (`Sk8IFEMemcard::OnLoadDone` `825217F8` runs the stored callback), or, if `mLoadDataCrcFailed`, reports
`STATUS_ENTRY_CORRUPTED` with `RESULT_FAILED` through `Sk8IFEMemcard::OnLoadFailed` `82521850` (flow message 37) and frees the buffers.

### 3.3 Version mismatch and missing components (R)

| Situation | Result |
|---|---|
| wrapper magic / size / CRC / length mismatch | `CR_CORRUPTFILE`; the profile is not loaded |
| payload CRC mismatch | `mLoadDataCrcFailed` -> "corrupted entry" failure; savables stay at the defaults set by `ResetToDefault` |
| version leaf missing, or value != `0x401` | **every** savable gets `DefaultData`; the profile name is taken from the entry name |
| chunk *i+1*'s tag != registry[*i*].hash | that savable keeps its default and is skipped, but the file pointer still advances one chunk, so all later savables are matched against the wrong chunk (a missing group shifts everything after it) |
| leaf tag not found inside the group | the savable's `LoadData` reads nothing and leaves the default (or, for `online`, calls DefaultData) |
| Settings leaf version != 13 | no check: the tuples present are read in order, missing trailing ones keep defaults (v12 files lack the last bool) |
| ProfileData version != 5 and != 3 | leaf ignored entirely (name, flags stay default) |
| MusicPlayer version != 3, GodHand version != 2 | leaf ignored |
| tuple wider than the destination | overflow: **not checked** |

Savables 6 and 7 (challenge system, progression) have no DefaultData, so "default" for them means "unchanged from construction".

### 3.4 When the game saves and loads (R unless marked)

* **Autosave message.** Hermes message `cMsgInitAutosave` (kind `0x478AA499`, Lua name `InitAutosave`, strings `822ED7E0/822F47D4`) is received by
  `FrontEndManager::ReceiveInitAutosaveMsg` `825DE0B8`: if the boot flow has run, it queues a request in `SaveLoadManager`, calls
  `TryCancelBufferedRequest` `82524380` and `TrySaveLoad` `82524420`, and posts a `0xBF6ABED7` message (the save/result effect, I).
  `TrySaveLoad` pops the next request and runs `SaveCommands` `825244D0`: for a profile (case 0) it takes
  `GetCurrentlyActiveProfile()`, `InitFilename("SKATER")`, and sends flow message 36 which `StateMemcardAutoSaveFlow`
  (`82712878`, `827128F0`) executes via `MemcardManager::Save`. The "saving" popup stays at least 2.0 s (`mTimeInState / 60 >= 2.0`).
* **C++ posters of `InitAutosave`** (R, by scanning the message constant): `82651B40` (team / profile editing screen finish),
  `827CD298` and `827CF570` (progression / career front-end screens), `82855B18`, plus the Lua binding `823A5178`/`823A5260`.
  I: challenge and mission scripts reach it through the Lua binding; which scripts do is **NF**.
* **Options screen.** Leaving it (`8260D158`) compares the working copy with the snapshot (`8260E388`) and, if any option changed, queues a profile save
  through the same `SaveLoadManager` path before closing.
* **New profile.** `StateMemcardSaveNewProfileFlow` (`82710300`, `DoSaveProfileFileFlow` `827101F8`): keyboard name entry, then a first save of
  the defaults with `InitFilename("SKATER")` and `SetProfileAutoSave`.
* **Load.** At boot after sign-in, once per profile (3.2). (`MemcardProfile::OnDeleteDone` `8251ABC8` is the delete path: it calls
  `DeleteCurrentActiveProfile` after a successful container delete; not a load or save trigger.)

## 4. Components

The tuple indexes below are the order in the file. `OBJ` = the `ProfileBackEnd` object (singleton `dword_8306707C`; BackEnd module table
`83067060`); the savable sub-object is `OBJ+12`. "Observed" = histogram over the 259 saves.

### 4.1 Version marker `a87dcaf2` / `2f201190` v1 (R)

| # | Type | Value | Meaning |
|---|---|---|---|
| 0 | i32 | `0x00000401` (1025) | save-format marker. Written by `SaveMemcardSaveVersion` `8251A1F0`; required by `LoadData` (`== 1025`), otherwise the whole profile falls back to defaults. Observed `0x401` in 259/259. |

The group tag is the hash of registry[0] ("UNLOCKABLES"), not a separate savable. It is the first top-level chunk and its leaf must be the
first child (the loader seeks it from `P+52`).

### 4.2 `SKATER_PROFILE` = `ProfileBackEnd` (group `e9f3bbb9`)

`ProfileBackEnd` constructor `824FADF8` (module index 7). `SaveData` `82500428` writes, in this order: `SaveSettings` `825004B0`, `SaveProfileData` `825007E8`,
`SaveMusicPlayer` `82500908`, then "GodHandSettings". `LoadData` `824FFB90` calls `LoadSettings` `824FFD10`, `LoadProfileData` `82500108`,
`LoadMusicPlayer` `82500310`, reads GodHandSettings, then broadcasts two messages (below). `DefaultData` `825009E8` -> `Reset` `825009F0`.

TU3 object layout recovered from the code (offsets in decimal and hex; this replaces the library's):

| OBJ offset | Content |
|---|---|
| +40 (0x28) | `char profileName[32]` |
| +72 (0x48) | `char profileNick[32]` |
| +104 (0x68), +108 (0x6C), +112 (0x70), +116 (0x74) | four i32 (ProfileData tuples 2..5) |
| +120 (0x78) | u64 (ProfileData tuple 6) |
| +128 (0x80) .. +200 (0xC8) | the settings block (Settings leaf, plus unsaved byte +156) |
| +208 (0xD0) .. +648 (0x288) | music player (i32 +208, i32 +212, char[32] +216, 100 x u32 from +248, i32 +648) |
| +652 (0x28C) | 8 bytes (GodHandSettings) |

#### 4.2.1 Settings leaf `b769659d` v13 (R; 30 data tuples + terminator; v12 has 29)

Widths: 20 x 1-byte, 9 x 4-byte, 1 x 8-byte. Order and offsets from `825004B0`/`824FFD10`; defaults from `824FFAB0` (settings init at `OBJ+128`)
and `825009F0`. Rows marked "NF" have no reader besides the Options snapshot (`8260BE48`, `8260E388`).

| # | OBJ+ | Type | Field | Default | Observed (259) | Meaning and game system | Label |
|---|---|---|---|---|---|---|---|
| 0 | 128 | f32 | SFX volume | 1.0 | 1.0 x234, ~0.1 x10, other | Options slider id 7 (`8260C258`: step 0.1, clamp 0..1, <0.05 -> 0); `Sk8::Audio::SFXObj_Master::UpdateParams` `824D5160` (reads +128 and +136) | R (field), I (SFX) |
| 1 | 132 | f32 | Dialogue volume | 1.0 | 0.0 x207, 1.0 x45 | Options slider id 8; consumer NF | R / I |
| 2 | 136 | f32 | Music volume | 1.0 | 0.0 x253, 1.0 x2 | Options slider id 9; `MusicPlayerCmdTranslator::Set/GetMusicVolume` `825AD1F8`/`825AD238`; `SFXObj_Master::UpdateParams` (x32767); song chyron `8249A7E8`; `GameMusic` gate `8249C078` | R |
| 3 | 144 | u64 | SFX pack key | `0xD7EDBD362D7D2152` | that value x259 | Options id 10 "SFXPACK" (label `ID_GAMESETTINGS_SFXPACK`): Attrib collection key picked by prev/next (`8260C258` -> `82486870`), name shown by `8260D968`; consumers `82486570`, `82487A60` | R |
| 4 | 152 | f32 | Video calibration | 0.0 | 0.0 x259 | Options id 25 "VIDEO_CALIBRATION"; after load, sent to the renderer in message `0x1AC27549` (`824FFB90`); brightness/gamma, exact use I | R / I |
| 5 | 157 | u8 | Subtitles | 1 if language id in {3,4,5,6}, else 0 | 0 x209, 1 x50 | Options id 14; `FrontEndManager::RefreshSubtitle` `825DF0A8`, getter `825A2D78` | R |
| 6 | 158 | u8 | Mini-map | 1 | 0 x252, 1 x7 | Options id 15; HUD getter `826652B8` | R |
| 7 | 159 | u8 | Trick analyzer on | 0 | 0 x259 | crossbar labels `ID_CROSSBAR_TRICK_ANALYZER_ON/OFF` (`8261DE88`), toggled with 161 as a mutually exclusive pair (`8261E4A0` case 4); getter `82669944`; input gate `826941B8` | R |
| 8 | 160 | u8 | unknown | 0 | 0 x259 | NF | NF |
| 9 | 161 | u8 | Manual meter on | 0 | 0 x259 | crossbar `ID_CROSSBAR_MANUAL_METER_ON/OFF`; HUD manual meter `8255E080`; getter `8266A304` | R |
| 10 | 164 | u8 | HUD | 1 | 0 x231, 1 x28 | Options id 16 (also calls `FrontEndManager` HUD setter `825DA2A0`); `82706B40` applies it on entering Free Skate | R |
| 11 | 162 | u8 | unknown | 1 | 1 x259 | NF | NF |
| 12 | 163 | u8 | Vibration (rumble) | 1; `Reset` takes `XenonSystemHudMonitor::GetSetting(0x10040003) > 0` (the Xbox controller-vibration profile setting, I) when readable | 1 x232, 0 x27 | Options id 19; after load posted as message `0xB40F549C` to the simulation (`824FFB90`, `825009F0`) | R |
| 13 | 168 | i32 | Units | 1 (imperial); region Europe -> 0 | 1 x257, 0 x2 | Options id 24 (0 metric, 1 imperial); mirrored to `LanguageManager.mUnitType` | R |
| 14 | 172 | u8 | unknown | 1 | 1 x259 | NF | NF |
| 15 | 176 | i32 | unknown | 0 | 0 x259 | NF | NF |
| 16 | 180 (0xB4) | i32 | **Difficulty** | 1 | 0 x257, 3 x2 | Options id 28 and the welcome screen (`82609D38`, stores the answer 0..2). Names from `825E7648`: 0 `DIFFICULTY_EASY`, 1 `NORMAL`, 2 `HARDCORE`, 3 `MOTORIZED`, >=4 `TEST`. Consumers `8256AF60`, `825A6E88`, `8273D6B0`, `826F87B0`, `827052C0`, `827C51E0`. **Easy = 0** | R |
| 17 | 184 | i32 | HOM mode option | 0 | 0 x259 | Options id 29 `ID_GAMESETTINGS_HOM_MODE_OPTIONS`, 0/1 | R / I |
| 18 | 188 (0xBC) | i32 | **Camera height** | 0 | 0 x163, 1 x96 | Options id 11 `CAMERA_ANGLE_TOGGLE`: 0 `CAMERA_LOW`, 1 `CAMERA_HIGH`; set by the welcome camera step (`82609BA0`); `827052C0` | R |
| 19 | 192 | u8 | Off-board camera Y invert | 0; `Reset` takes `XenonSystemHudMonitor::GetSetting(0x10040002) > 0` (the Xbox Y-axis-inversion profile setting, I) | 0 x251, 1 x8 | Options id 12 | R |
| 20 | 193 | u8 | Off-board camera X invert | 0 | 0 x259 | Options id 13 | R |
| 21 | 194 | u8 | Auto sign-in | 1 | 0 x163, 1 x96 | Options id 21 (`8260E068`); `StateMainMenu::DoSignIn` `82703960` | R |
| 22 | 195 | u8 | Grind transparency | 0 | 0 x259 | Options id 26 | R |
| 23 | 196 | u8 | skate.feed: boot flow | 1 | 0 x257, 1 x2 | Options id 30 `SKATEFEED_BOOTFLOW` | R |
| 24 | 197 | u8 | skate.feed: chyron | 1 | 0 x231, 1 x28 | Options id 31; reader `8273A990` | R |
| 25 | 198 | u8 | skate.feed: incoming message | 1 | 1 x235, 0 x24 | Options id 32; reader `8273A990` | R |
| 26 | 199 | u8 | skate.feed: outgoing message | 1 | 1 x228, 0 x31 | Options id 33 | R |
| 27 | 165 | u8 | Cam-man toggle | 0 | 0 x259 | Options id 17 `CAM_MAN_TOGGLE`; read by `82801990` (HUD visibility rule, replay/film) | R / I |
| 28 | 166 | u8 | unknown | 0 | 0 x259 | NF | NF |
| 29 | 200 | u8 | skate.feed: status message | 1 | 0 x130, 1 x51 (181 v13 files) | Options id 34; readers `8273A3E8`. **Absent in v12 files (78 of 259)**; stays at its default 1 | R |

Not saved: OBJ+156 (default 1), compared only by the Options snapshot. The observed skew toward "off" (HUD, mini-map, auto sign-in) is the user
community's template saves, not the code default.

Post-load side effects (`824FFB90`): the vibration bool (+163) is sent as Hermes message `0xB40F549C` to the simulation port, the float +152 as `0x1AC27549` to the
render manager port. A port that skips the load flow must apply both.

#### 4.2.2 ProfileData leaf `900625f7` v5 (R; 7 data tuples; v3 is also accepted)

| # | OBJ+ | Type (width) | Field | Default | Observed | Meaning | Label |
|---|---|---|---|---|---|---|---|
| 0 | 40 | bytes (32) | Profile name | "PLAYER 1" + NUL (rest not cleared) | "Dr.Pepper" x137 and 11 others | `SetProfileName` `82500BC8` copies at most 31 bytes (a 32nd is never written), writes a NUL only if the source is shorter, sets flag bit 2 and calls `PlayersBackEnd::UpdatePlayerName(0)` `824FF158`. The loader calls it on every load. **Zero the unused tail when writing**: a shorter rename leaves stale bytes after the NUL. Game readers: `GameCmdTranslator::GetProfileName` `825A5528`, keyboard `82710760` | R |
| 1 | 72 | bytes (32) | Profile nickname | zeros | zero x254 | stored/restored as is; use NF | R / NF |
| 2 | 104 | i32 | `mNewProfile` | 1 | 0 x259 | cleared in `StateGameRootFlow::EnterImpl` `8270ACD0`; tested by `827CF960`, `82654C60` | R |
| 3 | 108 | i32 | profile flags | 0 | 7 x259 | bit 0: set in front-end flow `82654C60` (when `mNewProfile`) and `82604748`; bit 1: set in `82704FD8` (online "SkateProfileDeleteUserThumbnails" request); bit 2: set by `SetProfileName`, tested by `82650EC0` | R (bits), I (names) |
| 4 | 112 | i32 | one-shot flag | 0 | 1 x258, 0 x1 | set to 1 by the tiny setter at `8264A838` (near the challenge-map translator; caller NF) | R / NF |
| 5 | 116 | i32 | popup-shown flag | 0 | 1 x257, 0 x2 | `sub_827CFD48`: opens popup `0x132` once, then stores 1 | R / I |
| 6 | 120 | u64 (8) | online user id | 0 | 140 distinct small values (e.g. `0x1BC2FB`) | written by `StateOnlineSignIn` `826EE590` from `82742E30()` (the same value is sent as `userId` in the profile web request `82704FD8`); 0 for an offline port | R / I |

#### 4.2.3 MusicPlayer leaf `942814da` v3 (R; 104 data tuples = 103 x i32 + 1 x 32-byte string)

| # | OBJ+ | Type | Field | Default | Observed | Meaning | Label |
|---|---|---|---|---|---|---|---|
| 0 | 208 | i32 | current song index | 0 | 0 x238, 4/2/3 | `MusicPlayerCmdTranslator::GetCurrentSongIndex` `825ACFD8`; writer `825E44F8` | R |
| 1 | 212 | i32 | music mode | 1 | 1 x233, 2 x26 | 0 off, 1 world music, 2 music player (`MusicSystem::FrontEndTrigger` `82499468`, `UpdateMusicMode` `8260BBE0`, `RevertMusicMode` `825E4BC8`) | R / I |
| 2 | 216 | bytes (32) | playlist name | zeros | zero x254 | NF | NF |
| 3..102 | 248 + 4i | u32 x100 | song id per slot | `MusicCore::GetMusicPlayerSongIDFromIndex(i)` for i < count (non-zero only) | 46 non-zero in 238 files, 5 in 21 | music-player song order; ids are soundtrack hashes | R / I |
| 103 | 648 | i32 | song count | `MusicCore::GetNumMusicPlayerSongs()` | 46 x238, 5 x21 | `GetPlaylist` `825ACC80`, `825E4830` | R |

#### 4.2.4 GodHandSettings leaf `b3332152` v2 (R; 1 data tuple, width 8)

| # | OBJ+ | Type | Field | Default | Observed | Meaning | Label |
|---|---|---|---|---|---|---|---|
| 0 | 652 | 2 x 32-bit | `GodHandSettings` | word0: leftover stack bits with the top byte forced to `0xC0` OR `(top byte AND 7)`; word1: `1.0f` | `c392120f 3f800000` x238, `8392120f 3fc00000` x21 | written from the simulation state by `sub_825CB440` (a front-end camera routine near `825C47E8`); loader requires leaf version 2; consumer NF. Copy the 8 bytes as opaque | I |

The default word0 is not deterministic (it is stale register data in `825009F0`), so a fresh profile can carry any `0xC0xxxxxx`..`0xC7xxxxxx`.

### 4.3 `online` group `bdf5eea4` / leaf `bdf5eea4` v1 (R for layout, I for the class)

Registered by name "online" in `824FBAB8` (module index 8, object size 712 bytes; savable at `object+12`; global `dword_83067080`). I: this is the
Online back end (neighbouring symbols `OnlineBackEnd::SigninConfirmCallback`, `GameInviteConfirmed` at `82506220`..). `SaveData` `82506AC8`:
`StartWriteChunk("online", 1); WriteInt(object[+640]); EndWriteChunk`. `LoadData` `82506B38`: `StartReadChunk("online")`; found -> `ReadInt(+640)`,
not found -> `DefaultData` `82506BD0` (= 0). No version check.

| # | Type | Field | Default | Observed | Meaning | Label |
|---|---|---|---|---|---|---|
| 0 | i32 | flag word at object+640 | 0 | `7` x231, `0x1B` x21, `1` x5, `0` x2 | bit field of online / first-run state; bit meanings NF | R (layout), NF (bits) |

## 5. What a writer must do to produce a file the game accepts (R)

1. Build the payload as a zero-filled 0x280004-byte buffer. Never write outside the chunk tree; the unused tail stays zero.
2. Root header at P+0x14: tag `59F2D89B`, version 0, length `L` (sum of top-level chunk bytes), byte 0x01.
3. Top-level chunks, in this exact order, with group header `{tag, 0, size, 01 00 00 00}`:
   `a87dcaf2` (version group, one leaf `2f201190` v1 = `{w4 00000401}`), then `a87dcaf2`, `00009946`, `e9f3bbb9`, `bdf5eea4`,
   `f20e404a`, `1cf68bae`, `34dd3dfd`, `710a6b95`. **Do not omit or reorder a group** (lock-step matching). An empty group is allowed
   (its savable then finds no leaf and keeps its default); a group with a wrong or missing tag shifts the match for everything after it.
4. Inside a group put the leaves in the order the loader reads them (`e9f3bbb9`: `b769659d`, `900625f7`, `942814da`, `b3332152`).
5. Leaf: header `{tag, version, size, 00 00 00 00}`; tuples `{u32 width, bytes}` with the exact widths of section 4; terminator
   `00 00 00 00 00`; `size = 16 + tuple bytes + 5`; next chunk at `leaf + 16 + align4(size)`. Group size = sum of `16 + align4(leafSize)`.
6. Versions: Settings 13, ProfileData 5, MusicPlayer 3, GodHand 2, online 1, version leaf 1. Settings v12 (29 tuples) also loads.
7. Strings are fixed 32-byte buffers, NUL padded; names at most 31 characters.
8. Checksums, in this order: payload word 0 = `GetCRC(P[4 .. 0x280004))` (0 -> `FFFFFFFF`); then for the Xbox file the wrapper words:
   `[0x14] = Crc32(payload)`, `[0x18] = Crc32(wrapper[0..0x18))`. The wrapper CRC includes payload word 0, so compute it last.
9. Xbox wrapper: `MC02`, `0x280020`, `0`, `0x280004`, `0`, `crc`, `crc`. A bare PS3-style file is just the payload (no wrapper).
10. To preserve unknown components, copy their group bytes verbatim (tags, versions, tuples); do not re-pack them with other widths.
11. The Xbox save package itself (STFS signature, `ALIAS_SKATER` entry, `RMCDEL`) is outside the file and console-signed; see `SAVE_FORMAT.md`.

## 6. Hook map for the port (field -> system)

| Field (tuple) | System that must consume or produce it | Port status note |
|---|---|---|
| Difficulty (Settings 16), Camera height (18) | Career/welcome setup (`NEW_CAREER_PROFILE_SETUP.md`: `82609D38`, `82609BA0`), physics difficulty switch (Easy = 0), gameplay camera | the port's Easy default is difficulty 0 |
| Profile name (ProfileData 0) | `SetProfileName`, front-end text (`GetProfileName`), team/pro roster names | zero the tail |
| SFX / dialogue / music volume (Settings 0..2) | audio mixer (`SFXObj_Master::UpdateParams`), music player UI | |
| SFX pack key (Settings 3) | Attrib `SFXPACK` collection selection | opaque `u64` when not modelled |
| Vibration (12), Y/X invert (19, 20), units (13), subtitles (5), mini-map (6), HUD (10), trick analyzer (7), manual meter (9), cam-man (27), grind transparency (22) | input / HUD / camera systems | simple booleans |
| auto sign-in (21), skate.feed flags (23..26, 29) | online front end; inert offline | preserve |
| Music mode / song list (MusicPlayer 1..103) | music player and ambient music | preserve; song ids are soundtrack hashes |
| online flag word (`bdf5eea4`) | online back end | preserve; default 0 |
| GodHand pair, unknown settings bytes, ProfileData 2..6 | none known | preserve exactly |

## 7. Not found / open

* **NF** consumers of Settings bytes 160, 162, 166, 172 and i32 176 (only the Options snapshot reads them); the dialogue-volume consumer.
* **NF** bit meanings of the `online` flag word (0/1/7/0x1B) and of ProfileData flags beyond the three set sites in 4.2.2.
* **NF** which Lua scripts post `InitAutosave`, and any per-event autosave outside the posters in 3.4 (the C++ posters found are front-end screens).
* **I** the exact class of the "online" savable (module 8); the GodHandSettings producer's purpose; the `0xBF6ABED7` message after an autosave request.
* **I** the load glue between the boot flow messages and `XenonMemcardManager::Load` (the async Realmc task hand-off was not traced instruction by instruction).
* Not covered here: STFS packaging, PS3 savedata protection, the other groups' leaf contents, `RMCDEL` creation.
