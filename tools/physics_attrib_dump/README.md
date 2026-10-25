# Physics Attribulator dump (research tool)

Prints a class's schema (field hash or name, layout offset, size, type) and the
values its `default` collection resolves to, from the retail `db.big`. It links
the renderer-owned `skate3_assets` library (the VLT reader) through its public
API only and is not part of the default build.

Build `skate3_assets` first (for example with `-DSKATE3_BUILD_VIEWER=ON`), then
compile `dump.cpp` against `assets/include` and that library. Run:

```
dump.exe "<game>/data/big/db.big" physics
```

Field names are not stored in the database. They were recovered by hashing
identifiers from the reference sources with the lookup8 Attribulator hash. See
`research/TRIANGLE_FEATURES.md` for the `physics/default` results.
