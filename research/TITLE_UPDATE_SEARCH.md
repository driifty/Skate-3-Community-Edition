# Skate 3 title-update lookup, 2026-10-25

User reports the new skate out 2/default.xex is extracted from an ISO ripped
from their console. It is byte-identical to the previous supplied XEX:
SHA-256 c4872d721a21bbb50b78551f75cd44b0fd3dbccd9611a337d18da449fc2e3ada.
This records provenance; it does not imply a modified rip. Its parsed execution
header reports title 454108E6, media 1488D4E4, version/base raw words 00000005.

Queried XboxUnity's live catalogue directly:
https://xboxunity.net/Resources/Lib/TitleUpdateInfo.php?titleid=454108E6
It lists only media 5C087C2C: TU1 (21446), TU3 (21774), TU4 (24541), all with
BaseVersion 00000003. No 1488D4E4 update is listed. Web search also found no
verified alternative for that media ID; this is not proof none exists.

The recomp project's installer selects TU3 21774:
https://github.com/mchughalex/skate3recomp/blob/main/src/skate3_title_update_installer.cpp
Downloaded https://xboxunity.net/Resources/Lib/TitleUpdate.php?tuid=21774
to the Rust workspace's ignored .local/tu-search/unity-21774.tu. Size 1,773,568
bytes, SHA-256 a3fcff1e0b6059d307e9877063e50a99aca8ac41c93ca054de653f7bf16bca0e.
It is BYTE-IDENTICAL to the user's existing TU_12K2276_000000C000000.00000000000O3.
The project's pinned default.xexp hash is the already-recorded eb9ef910...
payload identity. No executable/game asset was replaced or patched in this search.

Conclusion: the existing package is the public recomp's expected TU3, not a
corrupt download. Compatibility of that package with this base XEX is still
unresolved. The loader's RSA-signature-source-digest warning remains distinct
from the media-ID discrepancy. Do not suppress it or declare Xbox parity.
Further work should establish the base edition/execution metadata and actual
patch source identity, rather than repeatedly downloading the same TU3.
