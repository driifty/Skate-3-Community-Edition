# Menu button icons and native text measurement

Updated2026-10-29. Target owned Xbox360 Skate3 TU3. Local-only source changes; original APT/AS2, bitmaps and listings remain private. The broad base-XEX/TU3 identity warning is unresolved.

## Shared alignment correction

RECOVERED native APT layout constructor **82CA1A60..7C** calls cFont vtable+0x44 and multiplies by text size; the virtual target is **828063C0..82806404**. This reads **cFont+0x164**, then its Y scale. **ReadHeader82807920** fills+0x164 from the literal `Ascent`, while **82807974** fills+0x168 from `LineHeight`. Constructor **82CA1F18** stores the measured ascent at output+0x68. This value stays the single font ascent even for a wrapped string.

The host incorrectly returned line-count * LineHeight * scale as `textHeight`. Original `button_menu.SetInfo` positions labels at buttonY - textHeight/2 -4. Futura Heavy's source Ascent37 vs LineHeight50 therefore shifted the label several pixels upward, making correctly placed icons appear misaligned throughout menus. The shared AptInstance::text_height now returns Ascent * vertical font scale. Truly empty strings still return0; the original literal `#` blank retains one ascent, because marker stripping occurs later in the native pipeline. LineHeight is still used separately for wrapping, scrolling and multiline row spacing.

This is a recovered measurement correction affecting all APT screens using textHeight, including picker footer, options and Challenge Map. No individual menu icon offsets were tuned.

## Two different icon render paths

**CustomButton footer/control:** the original source button_item2 sets the native component string. Actual symbol-resolved callback **AptRenderingIntegration::CustomControlRender825D4828**, call **825D49C4**, dispatches **FrontEndManager::RenderButton825DF618**. Scalar construction gives local quad(-24,-24)..(textureWidth-24,textureHeight-24), transformed by the original component matrix. The original button_A bitmap is64x64 but opaque ink occupies12..35, so its visible24px circle is centered at approximately(-.5,-.5) after this mapping. Centering the whole64px texture instead would move the ink incorrectly. Retain authored button_item2's mButtonRender translation and parent/button-menu transforms.

**Inline `<B:name>`:** formatting converts up to16 markers to original `button_name.Texture` images. cFont **82808388** first draws the icon via **82808E58**, then reserves `48 * fontScaleX -2` for the text pen. The draw function independently uses texture dimensions*.8 and48px reference-cell offsets, minus4 in X and3 in Y. Quad size is not automatically multiplied by the font advance scale: the native prepass and matrix are distinct. An early suspicion that dimensions needed fontScale multiplication was rejected after reading the actual caller. Keep this path separate from footer controls.

Historical825BC... callback addresses in older notes are not the current symbol-resolved callback. Use the ranges above. Raw listings, texture measurements and nine-range byte provenance are in private/finger-research/.

## Verification

- Fresh build-vulkan-debug Release full build, exit0; full CTest104/104 PASS, including the original-script footer centering/empty-literal checks plus the regression that multiline textHeight retains the native ascent measurement.
- Visual checks: private/finger-research/freeplay-button-height-fixed.png, challenge-map-buttons-fixed.png, cas-options-buttons-fixed.png. All finite runs exited cleanly with zero Vulkan validation messages. X Settings then B Back was checked inside CAS.
- General bitmap-font fallback, every menu variant, localized strings, aspect ratios and native animated transitions are not exhaustively pixel-compared. Do not equate the shared correction or test count with100% UI parity.
