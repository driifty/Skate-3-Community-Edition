# crunch (Unity's fork): the CRN -> DXT transcoder only

`crn_decomp.h`, `crn_defs.h` and `crnlib.h`, unchanged, from https://github.com/Unity-Technologies/crunch, branch `unity`,
folder `inc/` (fetched 2026-11-25 with the user's permission). Copyright (c) 2010-2016 Richard Geldreich, Jr. and Binomial
LLC; Unity Technologies' changes; zlib licence (the notice at the end of each file).

Used by `assets/src/unity_crunch.cpp` to turn the "Crunched" DXT1 / DXT5 textures of Skater XL maps (Unity 2019.3 asset
bundles, research/SKATERXL_MAPS.md) back into the DXT blocks the GPU samples, at load. Only the decoder is built; crnlib
itself (the compressor) is not part of this repository.
