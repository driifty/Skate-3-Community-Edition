# Player foot strikes: 2026-11-02 native increment

RECOVERED from Skate 3 TU3-derived Rust `skate-audio/src/player/footsteps.rs`
(and its linked audio spec); native code in `viewer/src/player_footstep_audio.hpp`
and `player_footstep_splice.hpp`. Applicable reference GPL license retained in
`docs/licenses/skate-audio-reference-GPL-3.0.txt`. Base-XEX/TU3 identity warning
and partial-symbol limitations remain; this is software evidence, not hardware parity.

Implemented the two held `playercharacter_footstep` programs (25 consumed words,
B then A post / A then B redeliver), using the real 192-slot
`fstep_skateshoe1_sm.abk` program, shared emitter/Common/Foley utility globals,
OffBoard MixMap outputs, material map word 6, footplant countdown, and recovered
step-code / four-frame landing-bucket conditioners. The three PointNegGraphData16
curves, packet tail, EQ chain, run-mode thresholds, material selectors/gains,
and sound-to-submix EQ references are read from owned db.big. Missing required
curves/tail/EQ tables throw; no unity gain is substituted for silent outputs.

The distinct foot-strike Splice layers now use four isolated slots per foot.
Each local rising plant stops that foot's old four slots and starts the surface
and step layers in reference order. Ordinary flat concrete chooses sk8_foley86
(walk) /107 (run); the existing62/63 movement overlays remain separate. Surfaces5/7
add the material layers;3/4 add the hard step layer. Surface gain and HI20/LI20/PI20
values come from db.big. Shared level7 vs11 is selected by footA's material,
as the recovered update does for both feet. Pitch1 updates slot playback dynamically.
`FrontendSound::float_pcm()` preserves pre-quantization float samples so a source
render at unity cannot clip before the actual owner gain is applied.

HOST / remaining gaps: Splice selection constants for the surface/step sample
sets are the recovered shipped table in the Rust reference, rather than dynamically
resolved individual vault keys. The backend pre-renders individual Splice records
with owner pitch1 then resamples the result at current owner pitch; per-member
elapsed / delay / record-clock behavior under varying pitch is not hardware verified.
Native per-slot mono -> Pan2D -> six-channel output is folded to host stereo
(FL+sqrt(.5)*(FC+BL), FR+sqrt(.5)*(FC+BR), LFE omitted), preserving the existing
FrontendSound panner behavior; this is not a native5.1 claim. Environment sends
and the shared eEQ-chain return remain open. PI20 coefficient arithmetic follows
the reference RBJ-f32 formula, with the same ulp uncertainty documented there.
The isolated helper does not synthesize gait, material contacts, or strength.
The parent live caller owns exact sensor flags, raw tags, animation strength,
ObjPos enable flags, and the shared MixMap tick.

Verification: fresh Release build using Visual Studio18 CMake,
`cmake --build work/audio-focus-build --config Release --target skate3_aems_footstep_bank_probe --parallel 2`.
Then `work/audio-focus-build/viewer/tests_rendering/Release/skate3_aems_footstep_bank_probe.exe`
with audiofiles `G:/Skate 3 recomp/data/audio/audiofiles.big`, decoded
`private/game-audio/footsteps`, db `private/game-data/big/db.big`.
Packet/curve/tail/EQ/step-code/landing-bucket checks passed. Real MixMap with
both ObjPos controllers enabled yielded OffBoard7=2593, pitch4086; real integrated
shoe peak0.133105 and energy77.4332 at game gain1, with two Splice starts. The
standalone AEMS program alone has peak4.06535e-05,34 Player nodes,192 slots,
25-word payload and nonzero PCM for each of seven surfaces. This explains why
program-only PCM was insufficient to establish the complete foot-strike sound.
No listening or full gameplay claim. Root agent owns main.cpp integration and
updates the shared HANDOFF.md to avoid concurrent checkpoint edits. No commit.

Integrated gameplay verification (normal game volume1.0): offboard_walk_remount starts7 shoe Splice layers, peak0.0483335; ride_ollie_kickflip starts1 pushing layer, peak0.0114235; darkcatch starts8 layers, peak0.121716 and primary0→30 then B28 ends while airborne; offboard_jump starts13 layers, peak0.0481099, nonzero jump65/apex66 overlays. All four runs graph diagnostics0, validation0, output_failed0. Logs work/audio-feet-final-{walk,tricks,darkcatch,jump}.log. Current executable work/audio-focus-build/tools/deck_viewer/Release/skate3_deck_viewer_feet_next.exe. Listening still required.