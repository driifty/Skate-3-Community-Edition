# Retail name search: Jay Balmer (2026-11-04)

## Finding

**RECOVERED:** one unique occurrence of `Jay Balmer` appears in the user's retail `data/big/miscload.big`, entry `data/credits/credits.txt`, at byte offset `0x3874` in the decompressed 31,053-byte entry. It is listed under `#ID_CREDITS_SPECIAL_THANKS`, between Rory Armes and Jim Barnum. The archive entry itself contains the name once; the scan reported three regex hits because exact/full-name and surname-variant patterns overlap on that same occurrence.

This establishes a Special Thanks credit. It does not establish a specific job title or role beyond that section.

## Search scope

Searched `default.xex`, the local base and TU3 mapped images, every archive entry path in the 50 parseable `data/**/*.big` archives, and payloads for 5,994 selected text/database/UI/script/animation resource entries. Variants covered Jay/J. Balmer and Ballmer spellings, plus the surname alone, in ASCII and UTF-16 LE/BE.

No other occurrence appeared in that corpus. `data/audio/music/overlays.big` is a different archive format and was not parsed; opaque media payloads and non-text model/texture payloads were not searched. Raw match evidence is retained in ignored `private/dev-message-scan/jay-balmer-search.json`.

Read-only search; no code or retail assets were added to tracked source.
