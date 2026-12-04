# Sky files the Graphics Overhaul reads (HOST mod)

2026-11-24. The reader is `assets::load_hdr_image` (assets/src/host_graphics.cpp); PIZ is assets/src/exr_piz.cpp, DWAA / DWAB
(2026-12-04) assets/src/exr_dwa.cpp.

| File | What is read |
| --- | --- |
| `.hdr` (Radiance RGBE) | flat, old and new run-length scanlines, `-Y` or `+Y` |
| `.exr` (OpenEXR) | single-part scanline files; compression NONE, RLE, ZIPS, ZIP, **PIZ**, **DWAA** and **DWAB**; HALF, FLOAT or UINT channels named R, G, B (or one Y); no subsampling |

Not read: tiled, multi-part or deep `.exr` files, and the PXR24, B44 and HTJ2K compressions (the log names the one found:
`HOST_SKY sky ... could not be read: unsupported EXR compression (...)`, and the retail sky is shown). Since 2026-12-04 the
game also says so on screen, in its own popup ("The sky "..." can't be loaded: ... The original sky is shown instead.",
tools/deck_viewer/main.cpp after host_graphics_tick); before, a dropped file that could not be read was only in the log.

An image over 8192 x 4096 is averaged down by 2, 4, ... while it is read (each texel the mean of its block), so a 12k or
16k panorama loads. Both readers do this now; before 2026-11-24 only the `.hdr` reader did and a large `.exr` was refused.

## PIZ

Most HDRI sites save `.exr` files with PIZ, so before this two of the three `.exr` skies in the user's folder showed the
retail sky. A PIZ chunk is up to 32 lines:

1. the smallest and largest 16-bit value that occurs, and a bitmap of the values that occur;
2. Huffman-coded 16-bit words: canonical codes, their lengths sent 6 bits each with zero runs, and one extra symbol that
   repeats the previous word;
3. the words are a 2D wavelet transform, one plane per channel word (a FLOAT sample is two words), of each pixel's rank
   among the values that occur; the bitmap turns ranks back into values.

The format is OpenEXR's and the reader follows its reference implementation's algorithms
(docs/licenses/OpenEXR-BSD-3-Clause.txt).

## Checked

- `skate3_sky_dump <sky> <out.f32> [grid]` (assets/tools/sky_dump.cpp) decodes a file with the game's reader and writes it
  averaged to a small grid. The same file decoded by Blender 5.2 (its own OpenEXR), averaged the same way:

  | File | Format | Game | Worst relative difference over 98304 cells |
  | --- | --- | --- | --- |
  | autumn_field_puresky_4k.exr | PIZ, FLOAT, 4096 x 2048 | 1.5 s | 5.9e-8 |
  | DayEnvironmentHDRI046_12K-HDR.exr | PIZ, HALF + alpha, 12288 x 6144 (read as 6144 x 3072) | 5.1 s | 5.8e-8 |
  | rogland_clear_night_4k.exr | ZIP, FLOAT, 4096 x 2048 (control) | 0.9 s | 6.0e-8 |

  That is float rounding: the two decodes agree.
- ctest `host_graphics_sky_files` (tests/rendering/host_graphics_check.cpp, new as a ctest): two tiny PIZ files written by
  OpenEXR's encoder through Blender (tests/rendering/piz_samples.hpp: 19 x 35 HALF in two chunks, 9 x 5 FLOAT) decode
  exactly; a file cut short is refused; 27 copies with one damaged byte each either decode or are refused, none crashes;
  a 16384 x 4 image comes out 8192 x 2 with exact block means; PXR24 is refused by name.

## DWAA / DWAB (2026-12-04)

The user's `red sunset sky.exr` (4500 x 2250 HALF RGB, DWAA) showed the retail sky with nothing said ("why dont this load on
the hdri thing"): DWA was refused. DWAA (32 lines a chunk) and DWAB (256) are one lossy codec (OpenEXR's DwaCompressor,
DreamWorks); exr_dwa.cpp reads version 2 chunks:
- 11 little-endian u64 sizes, the channel rules (suffix, CSC index, scheme LOSSY_DCT / RLE / UNKNOWN, type), then the UNKNOWN
  (zlib), AC (PIZ's Huffman, `exr_huffman_decode`, or zlib), DC (zlib + the ZIP codec's delta and byte split) and RLE (zlib + EXR
  run lengths) parts.
- LOSSY_DCT: 8 x 8 blocks, DC per block and component, AC zig-zag with 0xff nn zero runs and 0xff00 block ends, OpenEXR's
  inverse DCT, Rec. 709 YCbCr -> RGB for an R G B set, round to half, then the curve back to linear (x^2.2 to 1, e^(2.2 (x-1))
  above).
- Found on the way: assets/src/zlib_inflate.cpp refused a dynamic block with an empty distance code (zlib's own output for
  data with no repeats: the DWAA sample's RLE part). zlib allows it; so does the reader now (inflate_tests has that stream).

Checked against OpenEXR's own decode (Blender 5.2 reading the files):
- the user's sunset: 30 373 352 of 30 375 000 values identical, the rest within 0.27 % (float rounding in the DCT / colour
  transform near a half's rounding edge); a ZIP copy re-saved by Blender (`red sunset sky (zip).exr`) also loads.
- ctest `host_graphics_sky_files`: tests/rendering/dwa_samples.hpp, two files written by OpenEXR's encoder through Blender
  (21 x 40 HALF RGBA DWAA: lossy DCT + alpha as RLE + a chunk stored as is; 24 x 20 FLOAT RGB DWAB) decode to exactly
  OpenEXR's values; 64 copies with one damaged byte decode or are refused, none crashes.

## Not checked

- PIZ with data needing the 16-bit wavelet path is only covered by the two real skies above (by hand), not by ctest: a
  sample with more than 16384 distinct values in a chunk would be too large to embed.
