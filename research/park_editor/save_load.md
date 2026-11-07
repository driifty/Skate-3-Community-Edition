# skate.Park editor: SAVING / LOADING / NEW PARK / DELETE flows (TU3 Xbox 360)

Scope: the user-visible flows around Save Park, My Parks load, New Park / full templates, Delete, and the park crossbar rows.
File formats are NOT repeated (see `research/SAVE_PHOTOS_REPLAYS_PARKS.md` 3.4 / 4 and `research/PARK_TEMPLATES.md`).
Labels: R = RECOVERED (read in code/data), I = INFERRED, NF = NOT FOUND. All addresses TU3 (`default.xex` + TU3 patch).
IDA copy: `research/private/tu3/symbols/sk83_tu3-pe-save.i64`; dumps in `research/private/tu3/symbols/pe-save/run1..run21`
(`run1` = flows, `run2` = flow-message handlers 82709000..8270E000, `run3` = memcard flows, `run8` = SPARK file class,
`run14/15` = browser + load). Helper: `pe-save/show.sh <run> <addr>` prints a cleaned decompile.

Conventions for the decompiled code: `P` = the park back-end object `dword_830670A8` (an `IBackEndModule`, vtable 0x822FDCF0,
ctor 0x82510C10); `SLM` = `Sk8::BE::SaveLoadManager` `dword_830670A0`. The decompiler's argument names in
`Sk8::FE::sPopupInfo` calls are unreliable: below, popup option ORDER and texts are from the ASM/Snprintf order.

## 0. Summary table

| Address | Role | Label |
|---|---|---|
| 0x8261C238 | crossbar row type 18 `SavePark` (case 18 of the row jump table 0x8261BD24 in `sub_8261BC30`): posts flow message **120**, nothing else | R |
| 0x8270B3D0 (`StateMainGameFlow::FilterImpl`) | maps flow messages: 117 `'u'` = load saved park (state fn 0x82709C18), 118 `'v'` = travel to park world (0x827099F0), 119 `'w'` = (0x82709A90, world transition wait), 120 `'x'` = Save Park (0x8270A278), 121 = enter editor (0x8270A4B8, pushes FE state 53), 122 = (0x8270A5F0, pushes FE state 55) | R |
| 0x8270A278 | Save Park flow, enter: opens the keyboard (FE state 46); update: result 2 -> save step 0x8270A398, 3 -> exit | R |
| 0x82709740 | message filter of the same flow state: msg 124 `'|'` = keyboard accepted (copy text into the current record name, result=2), msg 125 `'}'` = keyboard cancelled (result=3) | R |
| 0x8270A398 | duplicate-name check, `ID_SKATEPARK_ALREADY_EXISTS` popup, calls `sub_82511FC0` | R |
| 0x82709F60 | callback of that popup: YES -> `sub_82511FC0(overwrite)`, NO -> flow message 120 again (re-opens the keyboard) | R |
| 0x82512500 | `FindLocalParkByName(name)` over SLM+80 records (224 B each), skips downloaded (`+56 != 0`), case-sensitive `StringCompare` of the 16-byte names at `+58`; -1 if none | R |
| 0x82511FC0 | the Save: capture (825121E8) + serialise (825132D8) + record fix-up + `RequestSave(4)` or overwrite path | R |
| 0x825121E8 | capture simulation into the park block (terrain A/C, DMO B/D, workspace[24..27] matrix, graphic, 4 teleporters) | R |
| 0x825132D8 | serialise ("temp park" buffer, 2 passes via `sub_825129D0`), FNV-1/64 into both metadata records `+0x20` | R |
| 0x825232B0 | `RequestSave(type, cb)`: next free id (max 100 parks), `ID_MEMCARD_MAX_SLOTS_REACHED_SKATEPARK`, queues request | R |
| 0x825237B8 / 0x82523950 | `OverwriteConfirmation` popup / its callback | R |
| 0x825244D0 | `SaveCommands`: request type 4 (new, buffers "IDHB"), 8 (delete, "ID"), 11 (0x822451CC buffers); posts flow msg 36 | R |
| 0x82716290 / 0x827165C8 | the SPARK save flow state machine (mislabelled `ReplaySaveFlow` in IDA): screenshot capture -> JPEG -> buffers -> save | R |
| 0x82516598 | chooses the screenshot camera matrix from the park's WORLD (location list attribute 0x1F873043) | R (use), I (scoring) |
| 0x824FD4B0 | screenshot request (matrix, flags 1/1/1, FOV/param 50.0) | R |
| 0x82716DB8 (+0x82716CA8, 0x82716B98) | JPEG encoders for the park file: full image (<= 153600 B) and thumbnail (<= 15360 B), quality 75, 65, 55 .. 5 | R |
| 0x82510B90 / 0x82510B98 | park save callback: OnSuccess -> `sub_825125A0`, OnFail -> reset + `sub_825126A0` | R |
| 0x825125A0 | post-save: free JPEG buffers, **dirty = 0**, copy saved record into current record, state 0 | R |
| 0x8262A570 | My Parks `A` on a park (browser provider) | R |
| 0x8262BBD8 / 0x8262BD38 | proceed to load; local parks post flow msg 117 via `sub_82511DE8(index)` + `PopToState(0)` | R |
| 0x82709C18 | flow state for msg 117: reset current record, queue the park body load, DLC check, finalise | R |
| 0x82709468 | body-loaded callback: `sub_82514318(P, P+548, P+552, 0)` | R |
| 0x82511828 | finalise a loaded/new park: P+12=2, install start matrix, respawn local player | R |
| 0x8270A1F8 | state: `sub_82511828`, `P+568 = file index` | R |
| 0x825113D8 | world-load hook (called from 0x828A21A0): `P+564=1`, dirty=0, copy saved record #P+568 into current record, template id from world attr 0x3F13540A | R |
| 0x825D2588 / 0x825D2670 / 0x825D26C8 / 0x82512878 | New Park: dirty popup, discard, travel | R |
| 0x82511D60 | blank both metadata records (new park) | R |
| 0x8261F9D8 / 0x826203F8 / 0x82620530 | crossbar "discard changes" check (`ID_SKATEPARK_DIRTY_*`) and its YES callback | R |
| 0x825239F0 / 0x82523BC0 / 0x82523D20 | `RequestDelete` / `DeleteConfirmation` / its callback | R |
| 0x826281D0 / 0x82626C18 / 0x8262ABA0 | delete triggers in the browser (park = case with browser mode 19) | R |
| 0x82511168 | "current world is a skate.Park world" (byte attribute of the world collection) | R (use) |

## 1. Save Park (crossbar row 18)

### 1.1 Entry
1. Crossbar park modes (CareerPark / FreePlayPark, Create tab): row list `18 5 0 9 24 43 40` = SavePark, EnterSkatePark, ReplayEditor,
   SkateReel, RatePark, FlagSkatePark, Project10 (table 0x82205B60 tab 2; the second mode table 0x822060B8 tab 1 has the same
   list). Type names from the 5-dword row table at 0x83027558 (type N = entries N*5): 18 `SavePark` loc `ID_CROSSBAR_SAVE_PARK`,
   icon `savepark`, helper `ID_CROSSBAR_SAVE_PARK_HELPER_TEXT`. R.
2. Row action 18 (0x8261C238): allocates a `FlowMessage` with id **120** and `Flow::Manager::SendMessage`. There is NO check
   (no online check, no "park empty", no "dirty" check, nothing about the editor state; the row is simply in the Create tab of the
   park modes). R.
   Editor: the crossbar belongs to the pause menu, so FE state 53 (ObjectDropper) is not on the stack while Save Park runs. I.
3. Flow (0x8270B3D0 case `'x'`): `TransitionToInternal(0x8270A278)` on the main-game flow sub-state. R.

### 1.2 Naming (0x8270A278 enter, event 0)
```
state.result(+0xD0) = 1
title   = Localizer(hash33("ID_SKATEPARK_NAME_PARK"))     // hash: h=-1; h=h*33+c  -> 0xCE310A1E
text    = P.currentRecord(+592) + 58                      // the CURRENT park's name field (char[16]); "" for a new park
Keyboard.SetData(title, text, accept=0, cancel=0, mask=0, msgLength=0, maxLen=0x10, byte=0)   // ASM args r3..r10 + stack
PushState(46)                                             // FE state 46 = Keyboard
```
- Default text = the current record's name (`P+592`, record `+0x3A`). For a freshly loaded saved park this is that park's name
  (record copied in by 0x825113D8); for a New Park it is empty (0x82511D60). For a park started from a full template it is empty
  too (the template name is NOT used). R.
- Max length 16 (`SetData` 7th arg, stored at keyboard+0x644, r10 = 0x10). The Xbox implementation `XboxKeyboard::Open`
  (0x82639CD8) maps mask 0 to flags 1 (a full Latin virtual keyboard, so the "alphanumeric" label is only nominal; no character
  filtering is done by the game afterwards: see 1.3). I for "16 is the limit passed to the OS keyboard".
- Title/description texts: `ID_SKATEPARK_NAME_PARK` only (no description).

### 1.3 Keyboard result (0x82709740, flow messages)
- Message 124: the text at message+16 (char array) is copied into `P.currentRecord+58`, at most 16 chars, **only if non-empty**
  (an empty entry keeps the old name); if exactly 16 chars were copied there is no NUL (the field runs into the author field, a
  known property of the format). Then `state.result = 2`. R.
- Message 125 (cancel / B): `state.result = 3`. R.
- Name validation: NONE in the game code (no trim, no char filter, no minimum length, no bad-word filter on this path). The only
  rule is uniqueness (1.4). An empty name is allowed (unnamed park, see 1.5). R (absence checked in 0x82709740, 0x8270A398, 0x82511FC0).
- Update event 1: `result == 2` -> `TransitionToInternal(0x8270A398)` then exit; `result == 3` -> exit (nothing saved, no popup). R.

### 1.4 Duplicate name check and overwrite (0x8270A398 event 0)
```
idx = FindLocalParkByName(P.currentRecord + 58)     // 0x82512500
if idx == -1: Save(newFile)                         // sub_82511FC0(P, 0, 0, 0)
else:         popup
```
Popup 1 (`ID_SKATEPARK_ALREADY_EXISTS`, plain popup, default priority): title `ID_COMMON_WARNING_TITLE`, description
`ID_SKATEPARK_ALREADY_EXISTS`, options **[0] `ID_COMMON_YES`, [1] `ID_COMMON_NO`**. Callback 0x82709F60:
- YES (index 0): `Save(overwrite)`: `sub_82511FC0(P, 1, idx, nameptr)` = 1.6 overwrite path, which opens popup 2.
- NO (index != 0): flow message 120 again = the keyboard re-opens (default text is the same name, so the user can edit it). R.
Popup 2 (`SaveLoadManager::OverwriteConfirmation` 0x825237B8, Critical priority, default selection 0): title `ID_COMMON_WARNING_TITLE`,
description `ID_MEMCARD_PROMPT_OVERWRITE_SKATEPARK`, options **[0] `ID_COMMON_NO`, [1] `ID_COMMON_YES`**. YES (index 1, callback
0x82523950) queues the save with the EXISTING file id; NO calls the request's OnFail (-> `sub_82510B98`: reset, nothing saved). R.
So overwriting always asks twice. The check ignores downloaded parks (`record+56 != 0`), compares the full 16-byte field, is
case-sensitive, and returns the FIRST match. It does not compare file ids: re-saving a loaded park under its own name always
reports a duplicate (its own entry). Saving it under a new name creates a NEW file (there is no in-place "save" without the
overwrite popup). R.

### 1.5 What `sub_82511FC0(P, overwrite, idx, name)` does
1. `if (P+3048 [graphic state] == 3) P+3048 = 4`. I (a custom-graphic source marker).
2. `sub_825121E8(P)` capture (1.7), `sub_825132D8(P)` serialise (1.8).
3. Current record (`rec = P+592`): `rec+57 = (dlcCodes.size != 0)` (needs-DLC flag), `rec+218 = 0` (clears the banned/flag byte),
   `rec+56 = 0` (forces "not downloaded"), `rec+24 (u64 last editor id) = first local player's id` (`**(list)+20` of
   `dword_83085418+1160`), and `if rec+12 == 0 { rec+8 = sub_82742E30() }` (creator id = local user id when unset). R.
4. New file path (`overwrite == 0`): `P+12 = 5`; `MemCopy(tempRecord(P+596) <- rec, 0xE0)`;
   `SLM->RequestSave(4, callback = P+24)` (callback object created in the P ctor, vtable 0x822FDCD8). R.
5. Overwrite path (`overwrite == 1`): `P+12 = 7`; copy `rec` -> temp record, then copy the first 16 chars of `name` into `temp+58`;
   find the list node #idx of SLM's park id list (SLM+400 / count at +408), take its file id, queue a save request with that id
   (`SLM+296`, `SLM+336 = id`) and call `OverwriteConfirmation` (popup 2). If `idx >= count` the request is dropped
   (`TryCancelBufferedRequest/TrySaveLoad`). The max-slots check does not apply (no new id is needed). R.
6. Name empty at save time: the DDATA populate (0x82527AA8, called from 0x825208D0 when the record list is built from the saved
   record) rewrites an empty `+58` as `snprintf("Skate Park %u", fileId)` (16 bytes max) and stores the file id at `+40`. R.

### 1.6 `RequestSave(4)` (0x825232B0) and the slot limit
- `AssignNextSaveIndexName(4)` (0x82523FD0): park file ids = max(existing)+1 (first id 1); returns 0 when the park list already
  holds **100** parks (replays 60). Counts: SLM `mIndexBuffer[16]` for parks. R.
- Limit reached (`100 - count == 0`): popup, Critical priority, title `ID_COMMON_WARNING_TITLE`, description
  `ID_MEMCARD_MAX_SLOTS_REACHED_SKATEPARK` (`SLM+864 = 4`).
  - if FE state 60 is on the stack: one option `ID_COMMON_OK`;
  - else two options **[0] `ID_SKATE_REEL_BROWSER`, [1] `ID_COMMON_CONTINUE_NO_SAVE`**, callback 0x82523528: option 0 opens the
    Skate.Reel browser on the parks list (to delete) unless state 60 is up; option 1 does nothing.
  Then the request's `OnFail` runs (`sub_82510B98`: state back to 0, nothing saved). R.
- Otherwise request queued (needs `mbIsUsingSavedProfile` OR type 1/3/4, so parks do not need a saved profile) and `TrySaveLoad`
  starts `SaveCommands`. R.

### 1.7 What is captured (0x825121E8)
```
sub_825112B8(P); sub_824FB7C8(P+32)                 // clear staging / block struct
terr  = Simulation second base "terrain manager" (sInstance[1].INetworkGameCollisionQuery vtable slot)
dmo   = Simulation->mWorkspace.mDmoSimManager
ws    = Simulation->mWorkspace.mWorkspace          // 16-byte rows
tele  = Simulation second base IPhysicalWorldServices slot  (4 teleporters, stride 84 B)
P+36  = sub_828676F0(terr, P+32, alloc)             // block A terrain pieces ("Skate.Park Terrain Save Data"), returns count
P+44  = sub_82884F18(dmo,  P+40, alloc)             // block B DMOs ("Object buffer"), returns count
P+52  = sub_82867DD8(terr, P+48, alloc)             // block C model list
        sub_82885410(dmo,  P+56, alloc)             // block D model list
P+60/64 = u64 at P+16                               // template id (set at world load by 0x825113D8, see 3.2)
P+80..143 = ws[24], ws[25], ws[26], ws[27]          // 64 bytes = the "skatepark_spawnpoint" matrix
P+192 = P+2780 (graphic source); memcpy(P+196, P+2784, 256) (graphic name)
P+456 = u64(P+3040) (graphic id), P+464 = P+3048 (graphic state), P+468 = 524
teleporter buffer = alloc(524, "Teleporter buffer"): u32 4, then 4 x sub_8286D338(tele[i], stream); P+472 = buffer
sub_82514DC8(P)                                      // recompute unlock set (P+144 tree) and DLC code list (P+176 vector)
```
- Everything that is in the live simulation is saved: for a park started from a FULL template the template's pieces are already
  ordinary terrain pieces / DMOs in the simulation, so they are written like user-placed ones (no reference to the `.park` file).
  The saved template id is the WORLD's id attribute (3.2), so a saved park always sits on the empty shell world. R/I.
- `ws[24..27]` = the park's start/spawn matrix. `Simulation workspace +384..+447`; `sub_8286DC78(ws, matrix)` (0x8286DC78)
  copies a matrix there, transforms six local marker matrices (`ws+0 ..+0x60`, orthonormalised) and
  `AddNonStreamedLocation("skatepark_spawnpoint", 6 matrices)` (name at `ws+448`, string 0x821813D4, created by 0x82861AA8; default
  identity). Where it is written: from a park block at load (`sub_82511828`, `sub_826E3150`, world step 0x828A21A0) and by the editor
  entry `sub_825CB440` (the non-camera-shot branch calls `sub_8286DC78(ws, OrthoNormalize(Simulation matrix))`, i.e. the editor
  camera/cursor frame becomes the spawn matrix: I, belongs to the editor topic). So on Save it is the spawn frame that the editor
  last set (or the loaded one), not the skater's current position. R (write sites) / I (meaning).
- Graphic block values come from `P+2780..3048` (logo/billboard); the park editor ports can write source 0 / empty name /
  id -1 / state 0 (the template files do). I.

### 1.8 Serialise (0x825132D8)
`sub_825129D0(P+32, &sizeCounter)` (pass 1: size only), allocate `"temp park"` (category `dword_830362A0`), pass 2 writes the block
into it (`P+480 = buffer`, `P+484 = size`), then `sub_82514D58(P, buf, size, 0)` and `(…, 1)` store the FNV-1/64 (basis 0xCBF29CE484222325
via the `-2078137563` 32-bit halves, prime 0x100000001B3, multiply then xor) at `record+0x20` of BOTH the current (`P+592`) and
the temp (`P+596`) record. Always version 12. Layout: see SAVE_PHOTOS_REPLAYS_PARKS.md 3.4. R.

### 1.9 Screenshot and thumbnail (the SPARK save flow, 0x82716290 / 0x827165C8)
Flow state (selected by `DoMemcardFlow` 0x8270DC48 for the park save entry), `sub_82716290`:
registers `MemcardCallback`, creates the data buffers when the file has "IDHB" buffers (`CreateDataBuffers`; allocator type Small
unless FE state 60 is stacked), then runs `sub_827165C8`:
```
state 1: cam = sub_82516598(P)            // camera matrix (4 rows) of the best "park camera" location of the park's world
         ScreenshotBackEnd(dword_8306708C)->RequestCapture(cb=this+52, 1, 1, 1, cam, fov/param 50.0)   // sub_824FD4B0
         postfx byte dword_83083C5C->...=0
         -> state 2 (or 6 = failure to queue; the save then finishes without images)
state 2: wait until the capture callback (0x82716DB8) set this+64 = 1 (and the editor/HUD flag dword_8306708C+20 == 0)
         -> CreateDataBuffers -> state 3
state 3: MemcardHelperThread request (sub_82522A60(dword_83082934, 1)); remember tick -> state 4
state 4: wait the helper thread's counter -> state 5
state 5: StartSaving: SetMessageState(MESSAGE_SHOW) ("saving" overlay/icon) -> state 0, then the memcard save runs
```
- Capture callback `0x82716DB8(this, fullImage, thumbImage)`:
  - `0x82716B98` thumbnail: JPEG via `JPEG::WriteJPEG(quality q)`, q = 75, 65, 55, ... 5 (`q -= 10`), repeats while the output is
    >= **15360 B** (0x3C00); stored in the file object (`+0x19C/+0x1A0` buffer/size), becomes the `N.H` file.
  - `0x82716CA8` full image: same loop, limit **153600 B** (0x25800), becomes the picture inside `N.B` (after the park block).
    Note: both functions retry while the size is >= the limit and stop when below; the image that finally fits is kept.
  - Sizes: the full image is the back-buffer size (the 16 retail samples are 1152x640, the Xbox 720p tiling size);
    the thumbnail is produced by the same capture manager via `cImageOperateMan::ResizeJPEG` to **160 x 90**
    (`ScreenshotBackEnd::GrabScreenshot` 0x824FD550 fills `mScreenshotImage` (full) and `mThumbnailImage` 160x90 for photos; the park
    path reuses the manager, so I for 160x90 being the park thumbnail). R/I.
  - For a community park saved locally (state 6) the JPEG buffers `P+488/492` and `P+496/500` (downloaded images) are used instead
    (`82716B98/82716CA8` tail). Not relevant offline.
- Camera choice, `sub_82516598(out matrix, P, templateId)` (0x82516598): looks up the park's WORLD collection (class 0x6E102D88,
  key = `P+16` template id), reads its array attribute **0x1F873043** (a list of location names; hashed with `GetHashValue32`),
  and for every location `cLocationManager::GetLocationInfo` -> matrix; each is probed once with an offset of 20.0 along its
  forward axis (vtable +28 call with radius 1.5, flags 3) and the location with the largest score (`+96` float, initial -1.0)
  wins; the winning location's 4x16-byte matrix is the screenshot camera. I for "score = how much park is visible", R for the data
  flow. So the park screenshot is NOT the player's view or the editor camera: it is a predefined authored camera of the world.
  The world attribute lists are in the db (`world` collections); the port can pick the same list or any of them.
- The pause menu is closed / the screen is the in-world view when this runs (the crossbar posts msg 120 and the main-game flow
  keeps running); no loading screen is shown for the save. I.

### 1.10 Messages / popups during and after the save
- No "Saving..." text popup is opened by the game for parks. During the file write the EA memcard layer shows the **autosave tag**
  (`Sk8IFEMemcard::ShowMemcardActivityIcon(true,false)` 0x82522310 -> `FrontEndManager::EnableAutoSaveTag`, HUD icon; `SetMessageState(MESSAGE_SHOW)`
  in `StartSaving`). R. (No localisation id; it is an icon.)
- **Success**: silent. `OnSuccess` (park callback vtable slot 1, 0x82510B90 -> `sub_825125A0`): `sub_82512398` frees the JPEG buffers
  (P+488, P+496), `sub_825149E8` rebuilds the park-challenge attribute list from the saved records, **`P+661 (dirty) = 0`**,
  `sub_825112B8` (free the "temp park" buffer P+480), if `P+12 == 5` -> `sub_82527E60(SLM+16, tempRecord.fileId, P+592)` copies the
  stored record (with the final id, `+0x28`) back into the CURRENT record (so the saved park is now the current park), `P+12 = 0`,
  temp record reset to defaults, `FE.+236+52 = 0`. If the state was 6 (community download kept locally) a popup follows:
  title `ID_CROSSBAR_SKATE_PARK`, text `ID_SKATEREEL_PLAY_PARK`, options [YES `ID_COMMON_YES`, NO `ID_COMMON_NO`] (callback 0x82512738).
  Offline Save Park (state 5/7) shows nothing. R.
  After a success the player stays where they are (in the pause menu / park); the pause menu is not closed by the flow. I.
- **Failure**: `OnFail` (slot 3, 0x82510B98): reset staging, free JPEGs, `P+12 = 0`, `sub_825126A0(P, 1)`; no popup of its own, dirty
  stays 1. The memcard layer shows its own popups: out of space for parks (`SAVETYPE_CREATEASPOT`): `Sk8IFEMemcard::OnSaveFailed`
  0x82521AB8: title `ID_COMMON_WARNING_TITLE`, description `ID_SAVE_FAILED_OPTIONS_DESC`, options
  [`ID_SKATE_REEL_BROWSER` (only if the park count `SLM+376 > 0`), `ID_COMMON_CONTINUE_NO_SAVE`] (callback 0x825224C0). Device
  removed etc.: generic EA memcard messages (`ID_MEMCARD_CHANGESTORAGEDEVICE`, `ID_MEMCARD_LOWSTORAGE_FUTURESAVES`). R.
- Dirty flag: set to 1 by editor operations (writers 0x825C84A8, 0x825C9818 native, 0x825CA178, 0x825CAC18, 0x825CBB18: all place /
  move / delete / undo style editor ops); cleared by successful Save (`sub_825125A0`), by the discard popups (3.1, 4), by the world
  load hook 0x825113D8, by `sub_82511688` (world teardown) and by `sub_82659440`. R for the write sites, I for exact edit list.

### 1.11 Template-based parks
A park started from a full template (New Park > lot > "Full" template) is saved like any other: all pieces are captured (1.7), the
template id written into the block (`P+16`) and into the record (`rec+0x30`) is the world's `Hash_..3F1..` attribute
(attribute key 1058231306 = 0x3F13540A, u64, read from the world collection class 0x6E102D88 in 0x825113D8), which is the id of the EMPTY shell
world (PARK_TEMPLATES.md table: Fullpark files carry the `_empty` world's id). So **saving a full-template park keeps the template
id of the empty shell**; reloading it travels to the shell world and instantiates the saved pieces. R (data flow in 0x825113D8).

## 2. Loading from My Parks

### 2.1 Selection (CommonBrowser state 59)
1. `A` in the browser: movie `UpdateInput` -> `CommonBrowser.OnMediaThumbSelected` (0x825B8268): plays sound `0xEA167A71`, `sub_82621470`
   (cancels pending thumbnail loads in SLM), `if !sub_82622488 (not busy: sets browser+126 = 1)`, calls provider vtable +84
   (`OnItemSelected(index)`). For the local parks provider (content type 2, mode 15 `LocalSkateParkDataReady`) this is
   **0x8262A570(provider, index)**. R.
2. 0x8262A570 for a local park (`a1[9] = index`):
   - if the record at that list position has `+218 != 0` (banned/flagged byte): popup (no title), description `ID_SKATEPARK_BANNED`, 1 option
     `ID_COMMON_OK`; selection stays in the browser.
   - else if `sub_82511168(sGameInfo.worldFile[32])` is true (**the player is currently inside a skate.Park world**): popup with description
     `ID_SKATEPARK_LOAD_PARK_CONFIRM`, options [`ID_COMMON_YES`, `ID_COMMON_NO`], callback 0x8262BB60 (YES -> proceed, NO -> back to the
     browser). This is the only "you will lose the current park" warning on this path; **there is no dirty-dependent popup here**
     (the text is shown whether or not the park is dirty). R (flow), I (the text's meaning is from its id).
   - else proceed (0x8262BBD8).
3. 0x8262BBD8: local park (record online id hi word `== -1`) or no Live session: `sub_8262BD38`; otherwise (a downloaded park with an online
   id while signed in) an online `IsContentFlagged` web request first. Offline always `sub_8262BD38`. R.
4. 0x8262BD38: `sub_82511DE8(listPosition)` posts **flow message 117** (`+12 = position`), then `PopToState(0)` (closes the whole FE
   stack back to the game / pause) and clears browser busy. R.

### 2.2 Load flow (message 117, state fn 0x82709C18, `StateMainGameFlow::FilterImpl` case `'u'`)
```
enter (event 0):
   sub_82511D60(P)          // blank BOTH metadata records (current + temp), id=-1, name="" ; P+3073=1
   sub_825112B8(P); sub_824FB7C8(P+32)
   state+188 = 2            // "loading"
   request = tSaveLoadRequest(Load, type 11 (park body 'B'), opId=++SLM+340, fileId = nth id of SLM park list, callback=position)
   SLM.push_back(request); TryCancel/TrySaveLoad
update (event 1) while state+188 == 0 (body loaded; callback 0x82709468 parsed it):
   if state+202 or state+203: exit
   if sub_82515210(P) == 0   // DLC list (P+176) not satisfied  -> state+202=1; sub_825117C0(P); OpenPopup(template 0xB8, cb 0x82709DC0)
   else sGameInfo.worldFile[20..27] = -1; TransitionToInternal(0x8270A1F8)
0x8270A1F8: sub_82511828(P); P+568 = state+196 (position); state+201 = 1
```
- Body loaded callback **0x82709468**: `if P+548: sub_82514318(P, P+548, P+552, 0)` (parse block; a4 = 0 => no unlock-list recompute... NOTE:
  `sub_82514318` with a4 != 0 calls `sub_82514DC8`, with 0 it does not), clears `P+548..560`, posts a front-end event (id 1154819087 = 0x44D5240F, payload 11) and `state+188 = 0`. R.
- `sub_82514318(P, block, len, a4)` (0x82514318): reset block struct, `sub_82512C00` (reader), `a4 != 0 -> sub_82514DC8`, hash into the
  temp record, copy the graphic fields (`P+2780 = P+192`, `P+2784 = P+196[256]`, `P+3040 = P+456`, `P+3048 = P+464`), then
  `sub_82515708` (graphic state 3) or `sub_82514258`. R.
- DLC check `sub_82515210(P)`: every entry of the DLC vector (P+176, 16-byte entries) must be owned (`sub_825044C0(code)`: looks the code
  up in the `default` unlockable-product collections, class `-2014872153`, attribute `0xAD4E0647` string compare). Missing DLC ->
  popup **template 0xB8** = (I, by table position validated against the New Park popups 0xBA/0xBB) `ID_ERROR_SKATE_PARK` /
  `ID_SKATEPARK_DLC_LOCKED`, options [`ID_COMMON_YES`, `ID_COMMON_NO`]; callback 0x82709DC0: YES (index 0) -> flow message 123 (pushes FE state 19)
  / NO -> flow message 44 (aborts the load; `state+202/203` reset). The CCF0007 pack (Skate Create) is the usual case. R/I.
  The older "load a world's `.park`" path (0x826E3150, online) uses error `0x1C2` instead.
- Finalise `sub_82511828(P)`: `P+12 = 2` (active), `sub_8286DC78(workspace, P+80)` installs the park's spawn matrix as "skatepark_spawnpoint",
  `P+16 = P+64`, looks up the template world collection (`P+64`), `DataSys.ResetSystem`, `LocalPlayerLoader->RestoreAll(…, 1, 0)` (re-creates the
  skater), posts simulation event `0x9A96B5F7` with the local input index. => The skater is re-created and the world uses the saved start
  matrix as the park spawn location; the exact teleport target and whether the player is placed ON `skatepark_spawnpoint` is NF.
- World hook (every world load, `828A21A0` -> `sub_825113D8(P, worldKeyLow, worldKeyHigh)`): `P+564 = 1`, dirty = 0, **if `P+568 != -1`
  `memcpy(P+592, SLM.records + 224*P+568, 0xE0)`** => the loaded park's record becomes the CURRENT record (name, ids, template id) — then
  `rec+0x30` and `P+16` are overwritten with the world attribute 1058231306. So after a load, the next Save Park offers the same
  name in the keyboard, finds the duplicate and asks to overwrite (2x popup, 1.4). R.
- Instantiation: the world's park update (vtable slot, 0x825111F8) builds terrain/DMOs from the staged block once the teleport manager is ready
  (`P+648 == 0 -> 1`: `sub_82867790(terrain, P+36, P+32…)`, `sub_82885068(dmo, P+44, …)`), after which `sub_8287F5A0` rebuilds teleporters. R.
- The travel to the template shell world (which `StateLoading` call) is driven by the flow; the world key is `P+64` (template id of the
  block). Exactly where the travel is issued after message 117 was NOT traced (NF); it happens through `StateLoading` like message 118.

## 3. New Park and templates

### 3.1 ParkSetup (FE state 58) > A (0x825D28C0 case 2)
- Unlocked (`sub_825D2B18`): play sound `0xEA167A71`, `sub_825D2588`; locked: popup 0xBB (`sub_825D2BF0 == true`, = buy the DLC:
  `ID_ERROR_SKATE_PARK` + `ID_SKATEPARK_NEWPARK_BUYTHEDLC`, [YES, NO], callback 0x825D2360) or 0xBA (progression:
  `ID_SKATEPARK_NEWPARK_PROGRESSION_LOCKED`, [YES, NO], callback 0x825D24A0) (I for the exact mapping: the table 0x8302A780.. lists
  NOPERMISSIONTOLOAD, DLC_LOCKED(0xB8), DLC_LOCKEDONLOAD(0xB9), NEWPARK_PROGRESSION_LOCKED(0xBA), NEWPARK_BUYTHEDLC(0xBB),
  PROGRESSION_LOCKED(0xBC), BUYTHEDLC(0xBD), DRPEPPERLOCK, DLCPROGRESSIONLOCK, ASSET_*...). `B` = pop state.
- 0x825D2588: `if P+661 (dirty) == 0 -> 0x825D26C8`. Else popup: title `ID_SKATEPARK_DIRTY_TITLE`, description `ID_SKATEPARK_DIRTY_DESC`,
  options **[0] `ID_COMMON_NO`, [1] `ID_COMMON_YES`**; YES (callback 0x825D2670): dirty = 0, current record id (`rec+0`, the online id) = -1,
  continue with 0x825D26C8; NO: nothing. R.
- 0x825D26C8 (New Park proper): `sub_82511D60(P)` blanks both records (name empty, ids -1); `sGameInfo.worldFile[20..27] = -1`; reads the
  selected template's world collection; attribute **0x751324B9** (string; `Hash_517A53DE751324B9`): 
  - non-empty (full templates): `sub_82512878(P, worldKey, fileName)`: `P+12 = 1`, `P+660 = 0`, flow message 118 with `+144 = worldKey|1<<32`,
    `+152 = 1`, and the path `snprintf("data\\%s", fileName)` (128 chars) at `+12`.
  - empty (empty shell): flow message 118 with `+144 = worldKey`, `+12` name empty, `+152 = 1` (no `.park` file).
  Then dirty-less pop: `PopToState(<FE root>)`, `CheckForPauseState` (closes the pause menu). R.
- Flow 118 (0x827099F0): `state+176 = key(u64)`, `state+184/+40 = flag byte`, name copied to `state+44` (128), `state+196 = -1`; with a non-empty name (or
  `state+203`) -> `0x8270A088`: `FileLoader::ASyncLoad(name)` (completion 0x8270A938: `flag == 0 -> sub_82513798` (parse for browsing only) else
  `sub_82514318(P, data, size, 1)` = full parse incl. unlock/DLC recompute); on completion the DLC check as in 2.2 (popup 0xB8), then
  `0x8270A1F8` (`P+568 = -1`). Empty name -> straight to 0x8270A1F8. R.
- After New Park the crossbar uses the CareerPark / FreePlayPark modes (the world has the skatepark attribute). The park starts un-dirty
  (hook 0x825113D8), unnamed, id -1, template id = the world attribute. A full template is edited like any park; there is no
  special "save template" path (1.11).

### 3.2 Template id and records
`0x825113D8`: `rec(P+592)+0x30 = P+16 = u64 world attribute 0x3F13540A` (decimal 1058231306) of the world collection (class `0x6E102D88`),
i.e. the same id the world rows carry. R (value read via `Collection::GetData`; which stored world field that key is, was not looked up).

### 3.3 Reset / clear options
- No "clear all" / "reset park" entry exists in the park crossbar rows (`SavePark, EnterSkatePark, ReplayEditor, SkateReel, RatePark,
  FlagSkatePark, Project10`) and ParkSetup has no reset. R (tables).
- `ID_PHONELIST_RESET_ALL_OBJECTS` belongs to the quick "phone list" HUD (`hud2/hudphonelist.apt`, text3 / Y button, items: goto/place marker,
  place photographer, `ID_PHONELIST_EDIT_PARK`, `ID_PHONELIST_OBJECTDROPPER`, `ID_PHONELIST_RESET_ALL_OBJECTS`, music prev/next). Its visibility
  native `GetPhoneListCanResetAllObjectsOption` (0x82661180 -> `sub_826691D0`) is true only when the world is a skate.Park world
  (`sub_82511168(sGameInfo.worldFile[32])`), `sGameInfo.locationName[27] == 0` and the game mode is not online (GM_OnlineChallenge /
  GM_OnlineFreeSkate); `GetPhoneListCanShowObjectDropperOption` is `sub_82668EB8` (not online, no chase, not in a challenge, etc.).
  The action it triggers (Y) was NOT traced here (NF; the quick-menu agent covers 0x82578010); by name and by
  OBJECT_DROPPER.md it resets the placed/moved dynamic objects (the "world spawner" props), not terrain pieces. I.

## 4. Delete from My Parks
- Triggers: browser `Y`-style action in `0x826281D0(provider, position)`: for a park list (browser mode 19 and `browser+124 == 0`, and
  `SLM+376 > 0` parks exist): `browser+52 = 1` (busy), `RequestDelete(deleteType = 1, fileIndex = position, callback = sub_82624648(browser))`.
  (`0x82626C18` deletes replays: type 2; `0x8262ABA0` online photos: type 3). A delete in the wrong content mode opens popup 0x120 (I: "not
  allowed"). R.
- `RequestDelete` (0x825239F0): looks up the file id at list position, builds the delete request (request kind 8 = park, "ID" buffers) and
  the scratch request, calls `DeleteConfirmation(1)`. R.
- Popup (`DeleteConfirmation` 0x82523BC0, Critical, default selection 0): title `ID_COMMON_WARNING_TITLE`, description
  **`ID_MEMCARD_PROMPT_DELETE_SKATEPARK`**, options **[0] `ID_COMMON_NO`, [1] `ID_COMMON_YES`**; callback 0x82523D20. R.
- On YES: `SaveCommands` request type 8: message 36 with the park file; `SetDataBufferTypeOverrides("ID")`: the id is removed from the
  park id list (SLM +0x10 list), the INDEX (`N.I`-style index) and DDATA files are REWRITTEN without the record; the `.H`/`.B` of the
  deleted id are no longer referenced (the STFS entry cleanup is done by the container task). After the delete the flow state
  (0x82712E50) opens the completion popup: title `ID_COMMON_WARNING_TITLE`, description **`ID_COMMON_DELETE_DATA_FINISHED`**
  (or `ID_COMMON_DELETE_CORRUPTED_DATA_FINISHED` if the item was corrupt), option `ID_COMMON_OK`. R.
- If the deleted park is the one currently loaded (`P+568`), nothing happens to the live park (the current record keeps its id; a
  later Save Park with the same name creates a new file because the duplicate scan no longer finds it). I.
- The browser list refresh: the list is rebuilt from SLM after the request (mode `LocalSkateParkDataReady`). I.

## 5. Crossbar rows in park mode (Create tab)
Row types are indices into the 5-dword table at 0x83027558 (name, loc id, icon, kind, helper id). Park modes list `SavePark(18), EnterSkatePark(5),
ReplayEditor(0), SkateReel(9), RatePark(24), FlagSkatePark(43), Project10(40)`. Actions (jump table 0x8261BD24 in 0x8261BC30):

| Row | loc id / helper | Offline | Action |
|---|---|---|---|
| SavePark (18) | `ID_CROSSBAR_SAVE_PARK` / `ID_CROSSBAR_SAVE_PARK_HELPER_TEXT` | yes, no precondition | flow msg 120 (section 1) |
| EnterSkatePark (5) | `ID_START_HUB_SKATE_PARK` / `ID_CROSSBAR_SKATE_PARK_HELPER_TEXT` | yes (sub-options) | New Park state 58 (needs the dirty check when entering ParkSetup? no: the dirty check is in ParkSetup A), My Parks state 59, Community (online), Tutorial (career) |
| ReplayEditor (0) | `ID_START_HUB_SKATE_REPLAY_EDITOR` | yes | flow msg 144 |
| SkateReel (9) | `ID_ONLINE_HUB_SKATEREEL` | local lists yes | browsers |
| RatePark (24) | `ID_CROSSBAR_RATE_A_PARK` | **no**: needs Live (`sub_8245A2D0`, PlasmaSystem state 11); else popup 0x83 (not signed in) | if online and `sub_82516C18(P) == 0` (the park is a downloaded/other user's park): set `FE+168+80 = record id`, push state 42 (rate) |
| FlagSkatePark (43) | `ID_SKATEREEL_PARK_FLAG_BUTTON` / `ID_CROSSBAR_FLAG_SKATEPARK_HELPER_TEXT` | online action | popup `ID_CROSSBAR_SKATEPARK_FLAG_CONFIRM` ([NO, YES], title `ID_COMMON_WARNING_TITLE`) -> category popup `ID_FLAG_SKATEPARK_TITLE` / `ID_FLAG_WHICH_CATEGORY_TO_FLAG` options `ID_FLAG_SKATEPARK_GEOMETRY`, `ID_FLAG_SKATEPARK_LOGOS` -> web request |
| Project10 (40) | `ID_GAMESETTINGS_PROJECT10_UNLOCK` | no (EA online pass: `GoToSignIn`) | |
`sub_82516C18(P)` = true when the current record is not a downloaded park (`rec+4 == -1`) or `rec+24` equals the local user id (own park: can't rate).
Whether Rate/Flag/Project10 are greyed in offline sessions is decided by the crossbar row builder (not traced): NF; the actions above
show what happens if activated.

### 5.1 "Discard changes" check when leaving by the crossbar
Virtual `0x8261F9D8` (crossbar class vtable 0x82303D04, table 0x82205B60, 9 dwords per tab, entries = row type) and `0x826203F8`
(table 0x822060B8, second crossbar variant): if `P+661` (dirty) and the activated row is type **1 (ChallengeMap) or 2 (OnlineChallengeMap)**
(leaving the park by travelling), or the `a4 == 1` case with row index 3 (meaning of a4 NF), the popup `ID_SKATEPARK_DIRTY_TITLE` /
`ID_SKATEPARK_DIRTY_DESC` with [`ID_COMMON_NO`, `ID_COMMON_YES`] opens (callback 0x82620530). YES: record online id = -1, dirty = 0,
then the pending row action runs (`sub_8261BC30` or tab navigation). Save Park, My Parks etc. rows do NOT trigger it. R.

## 6. Localisation ids used in these flows
Keyboard / save: `ID_SKATEPARK_NAME_PARK`, `ID_SKATEPARK_ALREADY_EXISTS`, `ID_COMMON_WARNING_TITLE`, `ID_COMMON_YES`, `ID_COMMON_NO`, `ID_COMMON_OK`,
`ID_MEMCARD_PROMPT_OVERWRITE_SKATEPARK`, `ID_MEMCARD_MAX_SLOTS_REACHED_SKATEPARK`, `ID_SKATE_REEL_BROWSER`, `ID_COMMON_CONTINUE_NO_SAVE`,
`ID_SAVE_FAILED_OPTIONS_DESC`, `ID_MEMCARD_LOWSTORAGE_FUTURESAVES`, `ID_MEMCARD_CHANGESTORAGEDEVICE`, `ID_MEMCARD_DESCRIPTION_SKATEPARK`
(container description), `LANGUAGE_MC_SKATEPARK`, `ID_CROSSBAR_SAVE_PARK`, `ID_CROSSBAR_SAVE_PARK_HELPER_TEXT`.
Community-save follow-up (not offline): `ID_CROSSBAR_SKATE_PARK`, `ID_SKATEREEL_PLAY_PARK`.
Load: `ID_SKATEPARK_LOAD_PARK_CONFIRM`, `ID_SKATEPARK_BANNED`, `ID_MEMCARD_SKATEPARK_LOAD_FAILED`, `ID_ERROR_SKATE_PARK`, `ID_SKATEPARK_DLC_LOCKED`,
`ID_SKATEPARK_DLC_LOCKEDONLOAD`, `ID_SKATEPARK_NOPERMISSIONTOLOAD`, `ID_SKATEPARK_PROGRESSION_LOCKED`, `ID_SKATEPARK_BUYTHEDLC`.
New Park: `ID_SKATEPARK_DIRTY_TITLE`, `ID_SKATEPARK_DIRTY_DESC`, `ID_SKATEPARK_NEWPARK_PROGRESSION_LOCKED`, `ID_SKATEPARK_NEWPARK_BUYTHEDLC`,
`ID_CROSSBAR_NEW_PARK`, `ID_CROSSBAR_MY_PARKS_HELPER_TEXT`.
Delete: `ID_MEMCARD_PROMPT_DELETE_SKATEPARK`, `ID_COMMON_DELETE_DATA_FINISHED`, `ID_COMMON_DELETE_CORRUPTED_DATA_FINISHED`.
Other rows: `ID_CROSSBAR_RATE_A_PARK`, `ID_CROSSBAR_RATE_A_PARK_HELPER_TEXT`, `ID_SKATEREEL_PARK_FLAG_BUTTON`, `ID_CROSSBAR_FLAG_SKATEPARK_HELPER_TEXT`,
`ID_CROSSBAR_SKATEPARK_FLAG_CONFIRM`, `ID_FLAG_SKATEPARK_TITLE`, `ID_FLAG_WHICH_CATEGORY_TO_FLAG`, `ID_FLAG_SKATEPARK_GEOMETRY`, `ID_FLAG_SKATEPARK_LOGOS`,
`ID_GAMESETTINGS_PROJECT10_UNLOCK`, `ID_START_HUB_SKATE_PARK`, `ID_CROSSBAR_SKATE_PARK_HELPER_TEXT`, `ID_START_HUB_SKATE_REPLAY_EDITOR`,
`ID_ONLINE_HUB_SKATEREEL`, `ID_PHONELIST_RESET_ALL_OBJECTS`, `ID_PHONELIST_EDIT_PARK`, `ID_PHONELIST_OBJECTDROPPER`.

## 7. Port notes (what to reproduce)
1. Save Park = keyboard (title `ID_SKATEPARK_NAME_PARK`, default = current park name, 16 chars, empty keeps old name) -> duplicate scan over
   local parks (first match, exact) -> [YES/NO already-exists] -> [NO/YES overwrite] -> silent save with the autosave icon; new id = max+1,
   100 parks max (popup `ID_MEMCARD_MAX_SLOTS_REACHED_SKATEPARK`). Empty name saved as `Skate Park <id>`.
2. After save: dirty = 0, the saved record becomes the current record (so the next save asks to overwrite), template id = world's id.
3. Screenshot: render once from one of the world's authored park cameras, full size (<= 153600 B JPEG, quality 75 down by 10) + thumbnail 160x90
   (<= 15360 B).
4. Load: no dirty popup, only `ID_SKATEPARK_LOAD_PARK_CONFIRM` when already inside a park; banned popup; DLC popup; the spawn matrix comes from the
   block (workspace[24..27]); the loaded record becomes the current record (overwrite-on-save).
5. New Park: dirty popup [NO, YES] -> blank records -> travel (full templates load their `.park` through the same parse as a saved block).
6. Delete: [NO, YES] popup, then OK popup `ID_COMMON_DELETE_DATA_FINISHED`.

## 8. Open / not found
- NF: the exact call that travels to the shell world after flow message 117 (and the skater's exact spawn pose; the matrix and the
  `skatepark_spawnpoint` location are R, but no code was found that teleports to that name; message 2 of the flow filter 0x82709740 teleports to
  a named location, the loading-screen state `StateLoading::DoTeleport` is the likely user).
- NF: the actions behind `ID_PHONELIST_RESET_ALL_OBJECTS` (Y in the phone list) and the semantic of `a4` in the crossbar dirty check.
- NF: which crossbar rows are greyed when offline (row builder), the screenshot camera scoring details (0x82516598), what exactly lists
  the world attribute 0x1F873043 per world (a db query will show it), the meaning of record flags `+0xDA`/`+0x39` beyond the above.
- I: popup template id -> text mapping (0xB8 etc.) comes from the table at 0x8302A780 + structure stride 0x38 (14 dwords); the base index was
  validated only against New Park popups 0xBA/0xBB.
- I: the keyboard maximum 16 and the thumbnail 160x90 for parks.
