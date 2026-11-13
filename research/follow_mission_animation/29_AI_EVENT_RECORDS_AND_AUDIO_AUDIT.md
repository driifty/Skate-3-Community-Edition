# 29 — AI observed-event records (wipeout / respawn / trick) and the audio hook (static audit, no game run)

2026-11-09. Listing: `research/private/follow_mission_animation/audio_obs.txt` (8245E6C8-8245ECA0, git-ignored). Complements doc 19 C1 (audio requirement for the audio owner). RECOVERED unless marked.

## 1. The AIOut event record
`AISkaterManager::{Wipeout,Respawn,Trick}ObservedEvent(AIOut*, observedIndex[, &scorable])` (`8245E6C8`, `8245E848`, `8245E8C0`) fill one event record of the AI output struct (`AIOut*` = `*(r3)`): a flag word at `+0` plus payload fields:
| event | flag bits set in `+0` (and `+36`) | payload |
|---|---|---|
| Wipeout | `+0 |= 0x00100000` (`+36 |= 0x10000000`), then `0x80000000` (index present), `0x40000000` (character present) | `+4` = observed skater index, `+8` = character id |
| Trick | `+0 |= 0x00040000` (`+36 |= 0x04000000`), then `0x08000000`, `0x04000000`, `0x01000000` | `+20` = observed index, `+24` = scorable id, `+32` = character id |
| Respawn | same shape as the wipeout one (own bit; listing 8245E848) | index, character |
`GetCharacterFromObservedIndex 8245E740` maps the observed AI index to the character-table row (the 168-byte `characters` records, doc 22 sec. 9; fallback id 97) via the global character table (`28768+8`) and the AI manager's skater list.
`AISkaterManager::UpdateAudioEvents 8245EAA8` (374 instructions of the range) walks the observers and, per observed AI skater within a distance bound (a float constant at `82300000+2408`), calls the same event writers (`8245EB80 / EBAC / EBDC` = the three event kinds) so the audio / reaction systems receive "AI skater X (character Y) did trick Z / wiped out / respawned". The consumers are the character-voice and crowd / reaction audio (UNKNOWN which banks): this is the data the C1 requirement needs (a per-character AI event stream), separate from the per-skater board audio.
CE: no AI event stream exists; the leader's tricks, bails and respawns post nothing.

## 2. Already documented elsewhere (not repeated)
* Foot IK / contact for AI skaters: doc 07 (NPCs have none in CE; retail runs the physical skeleton IK for AI actors that are full actors).
* Obstacle avoidance: doc 27. Wipeout request writers: doc 25 sec. 5.

## 3. Open
The audio side of `UpdateAudioEvents` (what each event sounds like and the distance gates) and the board-roll / pop / landing audio of AI actors (per-skater `SkateBoard` physics outputs, `SFXObj_SkateBoard::UpdateRolling 824C6198`, doc 19 C1): a job for the audio owner with the C1 requirement.
