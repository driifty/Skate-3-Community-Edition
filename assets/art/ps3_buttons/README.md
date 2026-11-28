# PS3 button pictures (built into the game)

`buttons.rps3` is the PS3 release's own button art: `data/fe/source/images/buttons/ps3/buttons.rps3` taken out of a stock
PS3 `fedynamic.big` (BLUS30464), unchanged (279,992 bytes, SHA-256
`94ad065a266034b936d933fffabd82e18e2f19f24057a88e08a86fcb51701c12`). It holds the same 66 textures, under the same
names, as the Xbox 360 game's `buttons.rx2`: Cross, Circle, Square, Triangle, L1, L2, R1, R2, L3, R3, Start, Select, the
sticks and the d-pad, each with a `_hud` twin.

The build packs it into the game (`assets/CMakeLists.txt`, `cmake/embed_files.cmake`), so a PlayStation pad shows these
pictures without the player having a PS3 copy of the game (user, 2026-11-28). It is read like the file in the `.big`
(`skate3::assets::built_in_ps3_buttons`, `research/BUTTON_PROMPTS.md`).
