# Frontend text, PCU host and HUD findings

28 October 2026. Target TU3 Xbox 360. Original assets/executable/symbols stay in ignored private/. The historical base-XEX/TU3 identity warning still applies; addresses below were read from the current mapped TU3 image.

## Board sales

RECOVERED: core_menu constructor calls gotoAndPlay(welcome) for progression milestone <0. Its progression panel (character39) has Stop actions on frames0,10,20. C++ goto_frame returned early on the current frame without requeuing its actions, so welcome0 played into progress10 and exposed authored sample 307850 / Goal4/7. Fixed same-frame action dispatch; regression checks finish uses supplied -5220 and fresh-career welcome stays at0. No earned-sales/save backend was invented.

## PCU prompt

RECOVERED: 825D6BE8..6C24 compares Futura Shadow at8220BD44 and looks up futuraheavy at8220BD54 through82809208. It attaches the second font and offsets1/0. 82CA2064..2108 draws black coverage and the sharp foreground (+1 text X). Our earlier single tinted shadow pass explains the blur. Both original bitmap atlases now render; scalar proof is private/menu/shadow-font-{native,draw}.txt. Generic Capstone VMX decoding was not used as vector proof.

RECOVERED: actionoverlay2 constructor sets signup/signuplabel autoSize=center. C++ previously recognized only left, leaving authored broad fields in width queries. Center/right autosizing now updates bounds and retains anchors. The movie places its D-pad at -4 minus half signup width (the byte FC is signed). Tests cover the original placement relation, changing text without moving the center, and black-shadow/sharp-foreground textures.

RECOVERED DATA: fe_fonts (FECFBCAF356518C4) defines APT-name/FileName aliases, ScaleX/Y and offsets. Bold banks scale .028; overprint .022; offsets0 in supplied records. Runtime reads these rows from owned db.big instead of inferring from bitmap point size. FuturaOuterGlow aliases futurashadow and does not receive the special foreground pairing. Full text layout/viewport parity is not claimed.

VERIFIED: original signup tests and all77 configured CTests pass; fresh ALL_BUILD Release passes. Finite prompt and fresh-career pause screenshots have zero Vulkan validation messages. User reference is an Xbox Xenia capture, including both signup and distant head-arrow states; camera/player pose differ in finite captures. Screenshots under private/menu/pcu-prompt-native.png and welcome-fixed.png.

## Reda and distant marker

RECOVERED DATA: PCU global spawn field555C505A36C3353A has type Sk8::Challenge::tGlobalSpawnCharacterInfo (40 bytes); references livingworld_entity class60D703C77CAB1631, key436B0C8B457D30B7, giovanni_reda, and ftl_univ_02_challengelocator_01. Character recipe giovanni_reda was extracted from owned content/marquee.big. Original model/skin/materials converted to private/npcs/reda.s3skater (8530 vertices,14677 triangles,9 materials/textures). Provenance and original recipe manifest retained privately.

RECOVERED DATA: marquee entity animation uses state/livingworldentities/marquee/motiongraph_marquee.xml: Idle invokes PlayRemappedAnimation(IdleBasicCyc). Original IdleBasicCyc records begin IP_WNDR_STND_IDLE1_0_CYC / IDLE2. AI marquee graph has DisableNavigation, LockToCurrentPosition, TrackingSkater/ProTrackSkater and HoldAtSpawn/ProWaitingForSkater. These actors/behaviours are not yet integrated; an extracted model is not a working Reda NPC.

RECOVERED DATA: PCU SignUpIndicator follow -> ribbon_spline followarrow -> arena00019AF003E38707. The user capture shows a blue world marker above Reda outside signup range. Rendering/attachment/visibility and original range transition remain outstanding. Do not substitute a guessed screen icon or a T-pose actor.

## Trick display

Original movie bridge and authored UI tests implemented; visible Kickflip, sequence1,234 and line12,345 were fixture publications only. Unknown callbacks remain diagnosable. Timers are advanced on authored16ms ticks and re-seek only when truncated time/score changes. Hidden movie sample labels are excluded from visibility checks. Live native scoring collector/session publication remains outstanding; do not award from flick gestures or animation clip names.
