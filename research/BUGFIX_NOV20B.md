# Playtest bug pass bugfix-nov20b (2026-11-20)

Branch `bugfix-nov20b` off main 17730cc, worktree `..\skate3-bugfix-nov20b`, test build `.TESTING BUILDS\builds\bugfix-nov20b`,
launcher `.TESTING BUILDS\bugfix-nov20b.bat`. The user's list (after playing the merged bugfix-nov20 build):

1. "grind sounds are always metal"
2. "ped attack with board animations missing"
3. "peds should get angry when hit"
4. "music menus dont exist (photo attached with restart Song and Next track), tbf the LB menu is off its using the prepatch one
   not the one that came out after" (retail LB quick menu: Go To Marker / Place Marker / Object Dropper / Restart Song /
   Next Track; the port shows the first three)
5. "the orange save icon shows up at the complete wrong time trace the times it should show up"
6. "the challenge complete thing is like partially complete" (retail clip M:\videos\Videos\2026-11-20 20-55-00.mp4: PCU Tour
   won; goal line ticks green, the cyan crest bursts in and shrinks to "OWNED" with stars, a two-rectangle frame zoom over a
   blurred scene, then the result card "Epic!" with A Continue / B Retry over the blurred game)

TU3 traces: Sonnet agents, notes in the side-session notes folder (bugfix-nov20b-*.md), IDA dumps in
research/private/tu3/symbols/bugfix-nov20b/.

## 1. Grind sounds always metal - FIXED (the tag conversion); the rest NOT confirmed by ear

TU3 (RECOVERED, bugfix-nov20b-grindsnd.md): the grind investigation stores the edge triangle's 7-bit audio TAG (material + 1) at
manager +0x5BC -> PhysOut_Grinds +0xD8 -> PhysOut_Audio +0x28; FillSkaterData turns it into the material id like the wheels'
(827A24B0..24D8: tag 0 or tag - 1 > 0x8F -> 143 none, else tag - 1, disassembly checked) before SFXObj_Rail (824C28B0) maps it to
the grind row (GetGrindMaterial 82494E18, sfx_map word 4) and the splice voices pick Skate_Metal or Skate_Collisions by the row's
metal byte. The port passed the raw tag (Grinds +216) to grind_material() and land_rail: one material off for every grind (53 of
128 tags land on another row, e.g. Metal -> concrete, Wood_Ramp / Concrete_Aggregate -> Coping, i.e. metal coping).
Fix: main.cpp converts the tag as FillSkaterData does for the Class_grind loop, the rail splice voices and land_rail; a
`GRIND_AUDIO tag= material= row= (raw-tag row ...)` line on each grind start.
Checks (hidden, University, grind sweep cases, SKATE2_TRACE_AUDIO): concrete ledge tag 3 -> row 1 SmoothConcrete, GRINDS samples
13..23 on the Skate_Collisions bank; planter curb tag 4 -> row 0; a rail tag 16 -> row 6 Rail3, samples 55..59 + Skate_Metal.
Sweep of the 40 University grind cases (notes folder bugfix-nov20b-grind_sweep.txt): 31 grinds; 17 on row 6 (Rail3) before and
after, 11 moved row 0 -> 1 (both concrete), 3 unchanged. So on these spots the old off-by-one did not turn concrete into metal:
the user's "always metal" is NOT explained by this fix alone. Next: hear a wood ledge / concrete curb in the test build; if they
still sound metal, trace the Class_grind program's sample choice and the land_rail truck (96) clank against TU3.

## 2 / 3. Peds: angry when hit, "attack with board" animations - NOT DONE (traced only)

TU3 (bugfix-nov20b-pedhit.md, RECOVERED): a Full contact posts a `collision` mood event; male peds: 1st hit only the knockdown /
stagger, 2nd from the same skater WARN (skatercollisionwarn: WarnChannel NPC_WARN_CHN_N1..N8 over locomotion, 3.5 s, head/torso
watch), 3rd ANGRY CHASE (skatercollisionchase: 1.25 s hold, 8 m/s run, takedown attempt 3.0 s with the ped's own
livingworld_entity_takedown row: NPC_ATCK_PUSH_*, CLTHSLN_*, BDYCHK_*), after a takedown TAUNT (NPC_ATCK_TAUNT_*) then 5.5 s
ignore; security01 chases at once; female peds / granny flee or watch. "Attack with board" = most likely those takedown clips
(the port has them only in zombie mode). Next: an anger counter per ped and the zombie chase generalised to each ped's row.

## 4. LB quick menu music rows - FIXED (not seen in a run yet)

TU3 (bugfix-nov20b-lbmenu.md): the retail hud2/hudphonelist movie already has the rows; TU3 answers
GetPhoneListCanShowMusicOption (826611A8 -> sub_8249C078) and the title update ships no changed movie. D-pad Left (AptDLeft,
.repeat) = Restart Song (FE sound 0xDB6349B1, MusicSystem +0x685), Right = Next Track (0xAEC71C38, +0x686), only while open.
Fix: MusicSystem::quick_menu_music_available / restart_song / next_song (Music Player: restart the same song, next = a random
unplayed one; World: a new world song); main.cpp answers the native each frame and handles the D-pad while LB holds the menu.
The Y "Reset All Props" row is now a park world's only (826691D0), so in the open world the music rows follow the B row like the
user's retail picture; AreWeInSkatePark names B "Edit Park" in a park.

## 5. Save icon at the wrong times - FIXED (built, not watched in a run)

TU3 (bugfix-nov20b-saveicon.md): the icon only comes with the saves TU3 asks for: a completed challenge (after the reward /
teammate screens), Edit Skater's Finish when the skater changed (centre), leaving Options / Music Player / the team screen
with a change, a cheat code (centre), Save Park / park delete. Never on map travel, world load, pause close, unlocks, stats,
discoveries or personal bests. The port showed it for every profile write, and wrote stats at every travel / exit.
Fix: ProfileSave::write() no longer shows the icon; notify_write() at the TU3 moments (main.cpp completion autosave 0.5 s
after the screens close, CasSession::save_record only when the look / gender changed, PauseMenuHost::watch_save_screens for
Options / Music Player / team, the cheat code, --autosave-at). The port's other writes stay (silent).

## 6. Challenge complete "partially complete" - PART FIXED

TU3 (bugfix-nov20b-chaldone.md): the port already plays the retail crest (ownthespot / killedit), the endchallenge_small card,
its rewardneon intro and the random Epic! comment. Missing: (a) the HUD stays under the card: now hud_off while an end screen
is open, and the central message is hidden on open (EndChallengeOptions::OnEnter 825F0CE8); (b) the background: the retail clip
blurs a FROZEN frame with NO darkening (region means equal to 1-2 levels from 8.95 s to 11 s), unlike the FE pause blur ramp
(tint to 90/85/81). Not done: a Sonnet trace of that blur (bugfix-nov20b-endblur.md) was still running at the end.

## State when stopped (2026-11-20 night, user: "stop where your at and just note down")

Commits: 8ad09ea grind tag, 4367eda challenge HUD, cca4065 LB menu, cc5eaa9 save icon, 6924bd3 fixes two blocks the per-fix
split misplaced (8ad09ea and cca4065 alone do not build; squash or merge the tip only). The tip = the tree built and tested:
Release, ctest 221 / 221 (the worktree baseline; build-main's 222nd, vbr_decode_tu3_vs_rust, needs a private stock bank the
worktree configure does not find). Test build `.TESTING BUILDS\builds\bugfix-nov20b` is that tree; launcher bugfix-nov20b.bat.
Not checked in a run: the LB menu rows (one hidden smoke run with --marker-test showed no menu at the shot frame: the hook counts
ticks, not frames; not followed up), the save icon moments, the challenge HUD. Nobody has played it.
Next, in order:
1. Peds (sections 2 / 3): warn on the 2nd hit, chase + takedown on the 3rd, taunt, female flee (bugfix-nov20b-pedhit.md).
2. Challenge complete background (section 6): find TU3's untinted, frozen blur behind the result card; the Sonnet trace was
   stopped before writing notes (no bugfix-nov20b-endblur.md); its IDA copies were deleted.
3. Grind sound: listen on wood / concrete in the test build; if still metal, the Class_grind sample choice and the truck clank.
4. Check the LB menu, save icon and challenge HUD in a run.
