# Physics Attribulator tools (offline research)

These tools consume the existing `skate3_assets` VLT reader through its public
API. No renderer-owned source is changed. Build from the repository root:

```powershell
cmake -S . -B build -DSKATE3_BUILD_PHYSICS_ATTRIB_TOOLS=ON
cmake --build build --config Release --target skate3_physics_attrib_dump skate3_board_profile
build/tools/physics_attrib_dump/Release/skate3_physics_attrib_dump.exe OWNED_DB.big physicstrucks
build/tools/physics_attrib_dump/Release/skate3_physics_attrib_dump.exe OWNED_DB.big physicswheels
build/tools/physics_attrib_dump/Release/skate3_board_profile.exe OWNED_DB.big private/deck.s3deck private/board.s3deck
```

`skate3_board_profile` resolves stock board settings with inheritance from the
original database, logs their keys/raw values, and appends their explicit words
to a **new S3DECK03** profile.
S3DECK03 is S3DECK02 plus the raw `physics_jump/default` (460-byte) and
`physics_mode` easy/normal/hardcore/motorized/test (112-byte) layouts used by
the ollie pop kernel (research/OLLIE_PATH.md). The reader accepts V1, V2 and V3. It accepts only a legacy **S3DECK01** deck input
and refuses an existing output. Keep all profiles and dumps private. No Rust
stock constants are used to populate the new truck/wheel/joint/drive settings.
The supplied deck geometry/inertia remains constructor-derived, not a native
capture. Stock iterations and the resolved triangle edge-culling tolerance are
read from physics/default. Unknown live scheduling/exclusion settings are not
invented by this tool. See `research/BOARD_ASSEMBLY.md` for the format, source
addresses, hashes and limitations.

Field names are not stored in the database. The public reader hashes the
requested identifiers; unknown schema names remain hashes in the dump. See
`research/TRIANGLE_FEATURES.md` for the physics/default field recovery.
