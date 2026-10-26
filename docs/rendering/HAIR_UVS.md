# Hair secondary UV correction — 2026-10-26

RECOVERED: the original `cac_hair_defaultPS` instruction10 fetches `i_alpha`
(tf5) using r0.zw. Instruction11 fetches diffuse (tf3) and instruction16 normal
(tf4) using r0.xy. `cac_hair_defaultVS` fetches both UV pairs into r1 and
instruction54 publishes it to o0. This is a two-UV material; changing all hair
texture lookups to UV2 would also be wrong. Equation bodies remain unchanged.

The installed legacy `skater.glb` omitted TEXCOORD_1. The C++ converter also
ignored it when available, and the shader bridge duplicated UV0 into both pairs.
That sampled the alpha mask with the wrong coordinates, cutting holes in hair.

`tools/glb_to_skater.py` now retains TEXCOORD_1. For older GLBs it can recover
the omitted stream from the owned RX2 using the existing read-only parser:

```powershell
python -B tools/glb_to_skater.py '<installed assets/private>/skater.glb' private/skater-skinned-new.s3skater --skinned-character --rx2-model-root '<installed assets/private>/stock/data/content/createacharacter/model/cas_db' --rx2-parser-dir '../skate 3 recomp/tools/vendor/skate3_anim'
```

RX2 recovery requires exactly one explicit model per slot and one renderable
mesh, then exact float32 primary-UV and index correspondence. The converter
rejects a missing hair secondary stream, wrong source mesh, malformed lengths
and nonfinite UVs. Original sources are never modified. Review the new bundle
and replace the active private `skater-skinned.s3skater` deliberately.

The existing 56-byte vertex has room: character secondary UVs occupy
`SkateVertex.lightmap_uv`. This leaves bundle layout/ABI unchanged. The vertex
shader publishes those values separately from the map's abs(lightmap_uv)
convention, preserving signed UVs. The pixel shader receives
`r0 = (primary_u,primary_v,secondary_u,secondary_v)`. CPU skinning and scene
preparation retain both pairs unchanged. Single-stream materials retain the
previous duplicated-primary input where no secondary stream exists.

Validation: 794/794 hair secondary pairs match the original RX2 exactly; all
bundle bytes outside secondary-UV slots match the previous bundle. Source and
bundle hashes are recorded in ignored `private/hair-uv-proof.json`. The prior
bundle is retained as `private/skater-skinned-before-uv2.s3skater`.
MSVC Release viewer/rendering tests rebuild in `build-vulkan-debug`; CTest43/43
pass, including signed UV preservation through CPU skinning/scene upload.
Three synthetic Python tests pass:

```powershell
python -B tools/test_glb_to_skater.py
ctest --test-dir build-vulkan-debug -C Release --output-on-failure
```

Controlled paused University tick180 captures (`--standard-camera --frames 5
--validation`) before/after: zero validation messages each. Exactly491 pixels
change, bounded by (633,152)–(674,196), the hair area. Captures remain private:
`hair-before.png` and `hair-after.png`. The user's supplied RPCS3 screenshot is
a visual reference only; no RPCS3 files, processes or settings were accessed.

This resolves UV routing/coverage, not every remaining hair shading input.
The subsequent pass fix removes the hard0.5 cutoff and restores two blended
color passes; see HAIR_COVERAGE.md. Correct UVs alone did not restore soft alpha.
Subsequent recipe-color work removes baked native diffuse tint/alpha and restores
separate base/highlight inputs (CHARACTER_INPUTS.md). S3 color upload ownership,
native tangent/fetch/sampler/SH bindings, shadows and target gamma remain open.
The base-XEX/TU3 media/signature warning remains; no hardware parity claim.
