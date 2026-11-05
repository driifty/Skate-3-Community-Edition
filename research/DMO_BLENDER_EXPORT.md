# Retail DMO Blender exports (2026-11-03)

## Result

Generated 20 Blender files under ignored `private/retail-dmo-blends/` from the user's own `data/content/worlddmo.big`:

- Four DMO stream collections: Downtown, Industrial, University and Global.
- Sixteen individual retail model-asset files, grouped by ATOC asset ID under `models/`.
- Four neutral-clay PNG previews and `IMPORT_REPORT.txt`.

All 20 `.blend` files were reopened in Blender 5.2.3 and checked against their saved mesh-object, vertex and polygon counts. The stream exports contain 139 mesh objects, 40,504 vertices and 30,478 triangles in aggregate; no presentation mesh was skipped by the current position decoder.

## Evidence and limits

- **RECOVERED:** model vertex and index buffers, primitive ranges and source asset IDs, decoded from the retail DMO ATOC/SFIL/RX2 streams. Retail source archive: `data/content/worlddmo.big`; presentation cells are `DMO_<District>/cPres_Global.xsf`.
- **INFERRED:** source meshes use Y-up coordinates; conversion to Blender Z-up is `(x, y, z) -> (x, -z, y)`. This is the conventional right-handed conversion and is recorded in each scene/object.
- **PROVISIONAL / unresolved:** the four collection files retain the model meshes in their authored local coordinates; they are not assembled map layouts. The companion `Sim` records include custom `0x00EB001A` data, but this export does not decode a verified instance-placement transform from it. Textures/material bindings are also not reconstructed; Blender files use neutral clay.
- Geometry is private user output, not an installer/runtime input or a shipped retail asset. Nothing was committed.

## Reproduction used this session

The temporary exporter source is `work/dmo_blend_export.cpp`; it links the project's existing `skate3_assets.lib` and reads the original archive directly. The Blender importer is `work/build_dmo_blends.py`.

```powershell
$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
& $cmake -S work -B work/dmo-export-build -A x64
& $cmake --build work/dmo-export-build --config Release -- /m /v:minimal
work\dmo-export-build\Release\dmo_blend_export.exe ..\data\content\worlddmo.big private\retail-dmo-blends\geometry
& 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe' -b --python work\build_dmo_blends.py -- private\retail-dmo-blends
& 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe' -b --python work\verify_dmo_blends.py -- private\retail-dmo-blends
```

Validation result: `VERIFIED 20 Blender files`. The collection scenes are useful as catalogs; use the per-asset files when you need individual local-space models.
