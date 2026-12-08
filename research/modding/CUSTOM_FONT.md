# Custom Font (`custom-font`)

User, 2026-12-08: "new mod allow the user to swap in any font and font size they want, the font should bable to load from any font
type eh ttf otf or any other common standards". From the questions: every text (menus, HUD, popups, labels); fonts from a fonts
folder and from a file dropped on the game window; a separate title font; separate HUD and menu sizes.

## The game's fonts

The retail text is bitmap fonts: `data/fe/fonts/{futuraheavy,futurashadow,futuraoverprint,futuraglow}.bmpFont` (glyph boxes,
advances, ascent, line height) and their `.rx2` atlases. The APT movies name a font by family ("Futura Std Medium", "Futura Shadow",
"Futura Overprint", "Futura Glow"); the fe_fonts db adds `AptName` aliases with a native layout (scale, offset) on the same atlases.
`FuturaOuterGlow` draws from the shadow atlas. The shadow style is a pair: "Futura Shadow" under "Futura Std Medium". There is no
kerning; the port draws a string glyph by glyph from `AptBitmapFont` + `AptTextureBinding` (`AptFontBinding`).

So a custom font is a set of `AptFontBinding`s like the game's: its glyphs drawn into an atlas, the same metrics format, the same
names. Nothing downstream (layout, wrapping, colours, the HUD palette, Movable HUD) needs to know.

## How it works

- `assets/font_raster.hpp/.cpp`: a font file -> `RasterFont` with DirectWrite (Windows' own font engine, no new library).
  - Bytes read into memory; `IDWriteFactory5::AnalyzeContainerType` / `UnpackFontFile` unpack WOFF and WOFF2; an in-memory font
    file loader serves the bytes; `IDWriteFontFile::Analyze` refuses what is not a font; face 0 of a collection (`.ttc` / `.otc`).
  - Each character of the set the game draws (`font_characters()`: ASCII 0x20-0x7E, Latin-1 0xA0-0xFF and the Windows-1252
    extras: dashes, curly quotes, bullet, ellipsis, euro, trademark, OE/oe, S/s/Z/z caron, Y diaeresis) the font has is drawn with
    `CreateGlyphRunAnalysis` (grayscale, natural symmetric, no grid fit) into an 8-bit coverage box.
  - Shelf-packed (tallest first, 2 px apart) into a 1024 x 1024 atlas: white RGB, coverage in alpha, like the game's. The em starts at
    72 px and shrinks by 0.88 until the atlas and its blurred copy both fit (Arial: 72 px).
  - The glow / shadow copy: each glyph padded 6 px and box-blurred three times (radius 6), alpha x 1.6; its own atlas and metrics.
  - Metrics: `size = em * 72 / 96` (so `em_pixels` gives the em back), ascent and line height from the font's design metrics, the
    capital height from the OS/2 table (else the H glyph, else 0.7 x ascent).
- `assets/custom_fonts.hpp/.cpp`: the mod's request (body file, title file or the game's, HUD size, menu size, a revision), the
  published set (`CustomFontSet`: a map of font name -> binding for HUD movies and one for the rest), the fonts folder
  (`--fonts-dir`; the playtest's `gamedata\fonts`, a checkout's `local\fonts`), a status line, the world labels' scale.
- `PauseMenuHost::update_custom_fonts()` (each frame, and `update_for_test`): on a new revision, draws the request's files (cached by
  path + write time) and puts the atlases in three fixed UI texture slots (`custom_font_0` body, `_1` its blurred copy, `_2` the
  title font), so switching fonts replaces pixels and never grows the table. Then for each of the game's font names:
  - its kind is the atlas its game binding draws from: Futura Overprint's -> the title font; Futura Shadow's / Futura Glow's -> the
    blurred body; the rest -> the body;
  - `k = game capital height / custom capital height` (the H glyph of each, without padding: for the Shadow / Glow kinds Futura Std
    Medium's H against the custom font's own letters, as Futura Shadow pads each glyph about 5 px with the same advances, H 33 x 40
    against Medium's 22 x 29, and the blurred copy pads 6; measuring the padded glyphs put the glow at another size than the
    letters, a doubled "Challenge Map"); the binding's scale = the game's at a text height of 1 (its native layout, else 1 / em
    pixels) x k x the size; ascent and line height = the game's / k; offsets / k. So capitals come out as tall as Futura's, on the
    same baseline, with the same line spacing.
  - The game's picture glyphs: in the game's Futura U+00AB is the **skate.** logo (skate.Feed, skate.Profile, skate.Park ...) and
    U+00BB a lightning bolt; its text writes angle quotes as U+2020 / U+2021 (drawn << / >>). Each game font's own logo / bolt is
    copied (bilinear, resized by 1 / k) into the free rows below the custom atlas's glyphs and mapped in that font's bindings
    (glyph ids 0x10000 + code); the rasterizer maps U+2020 / U+2021 to the custom font's own << / >>. No room left in an atlas: the
    font's own glyph.
  - The game font's glyph table (for reference, Futura Std Medium, non-letters): ASCII punctuation, A0 A1 A9 AA AB(logo) AD AE B0
    BA BB(bolt) BF, the Latin-1 letters it has, 152 153, 2010-2015 (2010-2012 / 2015 blank), 2018-201F, 2020 / 2021 (<< >>), 2024,
    2026, 2032-2036 / 2070 (blank), 20AC, 2122.
  - no custom font but a size other than 100 %: the game's binding at that scale.
- `AptInstance::font()`: the custom binding for its font name first (HUD or menu set by the movie's path: `screens/hud2/`,
  `screens/challenge/`, `hudcomponents/`), then for the movie's fallback font. The shadow / glow pairing in emit looks the paired
  names up the same way. The host's own text (key hints, HUD labels, the settings grid) takes `fe_font` (custom first, menu set);
  the online names and skate.Park labels over the world take it too, scaled by `custom_label_scale()`.
- `modding/src/builtin_mods.cpp` `CustomFont`: rows Body Font, Title Font, HUD Text Size, Menu Text Size and two label rows; the
  fonts folder listed by family name (read once per file; a family twice: "Name (file)"), rescanned when the folder changes;
  `file_drop` takes any font file (copied over a file of the same name) and picks it as the body font.

## The HUD's pictures of words

User, 2026-12-08: "could you change the images that just text to being based on fonts like the fakie/switch stuff and the x2/x3".
Found with `tests/rendering/hud_colour_dump` (`SKATE3_DUMP_UI_TEXTURES=<dir>` now also writes every trickdisplay2 texture and lists
the multiplier badge at x1 / x1.5 / x2 / x3) and `SKATE3_APT_TRACE=1` runs; a survey of every HUD movie texture found the rest:

| Movie | Texture ids | Picture | Drawn as |
| --- | --- | --- | --- |
| trickdisplay2 | 71, 67 (64 x 64) | x2, x3 (white, blue glow 3073FF) | white text, two blurred passes in 3073FF (glow layer), digits 55 % high, bottoms at 80 % |
| trickdisplay2 | 27, 30 (32 x 64) | SWITCH, FAKIE (C8E0E8, outline 445A78) curved along the ring | letters along the art's circle (fit of SWITCH: centre (78, 34.2), radius 65.9 px), reading up, tops outward, capitals 10 px |
| hudcountdown | 1 3 5 7 9 11 12 14 16 | 3, 2, 1, Go!, ¡Ya!, !, Los, Partez, Via! (white) | white text on the art's baseline, as tall as its capitals, centred on its ink |
| leaderboardhud | 140 143 146 148 150 152 (64 x 32) + slivers 141 / 144 (8 x 32) | SKATE with 0 .. 5 letters earned | earned BBAE8E, else 394554, outline 0F1620; the slivers (the S's left edge) hidden, the line covers them |
| leaderboardhud | 155 157 159 161 (32 x 32) | 1UP with 0 .. 3 earned | as SKATE |

x1.5 is a text field already (ID_TRICKDISPLAY_15); x1 shows no number. `AptPlayer::emit` (`picture_word` / `draw_picture_word`)
replaces just those bitmap elements when the published set has a body font (`CustomFontSet::body`): the text is laid out in the
picture's own pixels and mapped through the inverse of the element's texture matrix, so it follows the art's placement, animation
and colour transform; HUD Colours tints it as it tinted the art. The HUD Text Size does not apply (each fits its picture). Left as
art: hudthrowmes (the S.K.A.T.E. / 1-Up intro's stencil letters, each cut into several pieces with red glows) and the challenge
crests (KILLED IT / OWNED). Test aid for photos: `SKATE3_TEST_MULTIPLIER=2` / `3` pins the trick display's multiplier (main.cpp).

## Limits

- The host's own drawers (key hints, HUD labels, the settings grid) take the font but keep their own size.
- The replay studio's Canvas text keeps the font it had when it loaded.
- Characters outside the set above draw nothing (the game's fonts have no more either).
- The career magazine's text (not in CE) is untouched.
- A font with very wide letters can run past boxes laid out for Futura.

## Photos (2026-12-08, hidden runs, sent to the user)

CE New Mods notes folder `custom_font_0..4_*.jpg`: the pause menu in the game's font; Comic Sans (.ttf) body + Impact titles; Creato
Display (.otf) body + Friz Quadrata (.otf) titles on the mod's page and Audio Settings; free skate trick display in Comic Sans at HUD
130 %. The first Comic Sans run showed the two bugs fixed above (a plain << for the skate. logo, the glow at another size).

## Tests

- `font_raster` (assets/tests/font_raster_tests.cpp): Windows' Arial as `.ttf`, wrapped as a `.woff` in the test, a `.ttc`, a text
  file called `.ttf`, the extensions.
- `mods_check` Custom Font block: the page, a dropped Arial (copied, picked, drawn into two atlases, the skate. logo and bolt kept,
  U+2020 Arial's <<), the pictures of words drawn as text (the trick display at x3 in switch: x3, SWITCH; the countdown's 3 and Go!;
  none with the mod off), HUD 110 %, Title Font Game Font and back, a text file called `.otf` (refused with a status), off / on.
- Photos `custom_font_5_picture_words.jpg` (x3 game art vs Comic Sans x3 / x2, FAKIE, SWITCH) and `custom_font_6_countdown_letters.jpg`
  (3 / 2 / 1 / Go!, the 1-Up and S.K.A.T.E. leaderboards), from Party Play and free skate hidden runs.
