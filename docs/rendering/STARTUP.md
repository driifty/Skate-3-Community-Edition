# Original startup presentation

Run `VIEW_STARTUP.cmd`. Default sequence now uses the original ESRB APT screen,
the original combined EA/Black Box VP6 movie with its English audio, then the
original press-start APT. Enter is the keyboard adapter for controller Start.
Escape closes. `BUILD_VIEWER.cmd` builds the new `skate3_startup_viewer` target.
FFmpeg must be installed on PATH; the existing installation was used here.
No substitute artwork, movie trim, rewritten prompt or invented splash timers.

Required private inputs: `work/retail-ui` (original frontend/font/button files),
and the owned data directory containing `big/db.big` and
`movies/EA_Blackbox_english_ntsc.vp6`. Default data path is the existing sibling
`skate 3 data/game/data`; `--game-data PATH` overrides it. Assets stay ignored.

## Recovered TU3 evidence

- **Screen registry base is 8302F1A8**, not 8302F1C8: entries 0 Ignore,
  1 CommonBrowser, 2 Loading_PressStart, 3 demo press-start, 4 save-warning,
  5 ESRB. The earlier research accidentally started two entries into the table;
  that interpretation is superseded. No demo disclaimer/save-warning was added
  to the retail path from the incorrectly offset table.
- StateBootFlow 826FDE48 pushes backend5. Factory 825E8C40 assigns its vtable
  82302D90. Its OnEnter 82608E00 opens screen5, and update 82608E38 sets done
  at 4000ms. Optional preceding backend47 is gated by a runtime flag and is
  not enabled by this viewer; do not call it a movie player/language selector.
- 826FDEF0, specifically 826FDFB4..826FDFF8, selects key
  2BA7201FC1C3D6C5 (`ea_intro`) and backend24. Factory vtable82303390,
  handlers8260AFD8/8260B058/8260B398 drive movie initialization/play/completion.
  `fe_movie/ea_intro` is read from the original database at runtime: filename
  EA_Blackbox, volume .8, interrupt threshold inherited as 5000ms, no looping.
  MVhd declares 1280x720, 268 frames, rate299699/10000: 8.942305 seconds.
  No Skate2 intro trim or separate Black Box bumper is copied.
- 826FE138 replaces the backend with22; vtable82302FB0. 82608F18 opens screen2.
  Intro callback82608FB0 selects authored state1. 82609050 admits Start after
  its >1500ms gate; 82609238 records code0 down, admits on code44 release;
  82609188 sets state2 and signals the boot module. Host supplies controller0
  or Enter as the diagnostic port; no Xbox profile is fabricated.
- pressstart.apt SetState at0x4396F chooses ID_PRESS_START_360, starts the
  spotlight/start and root/fadein; state2 clears text and plays fadeout.
  ScreenManager.IntroComplete comes from the authored intro; animation clocks
  use the original16ms APT tick. Movie completion uses its own rate/EOF.
- Native inline formatter82CA14D0 consumes up to16 `<B:name>` tags (optional
  `~`), forms `button_<name>.Texture`, and reserves paired bars in layout.
  Font82808388/82808708 advances48*scale-2; 82808E58 draws the original
  texture at .8 size, centred on a48px cell with offsets4/3. Native constants
  are used here. Layout markers are internal; ActionScript text stays intact.

The original APT interpreter, font loader, RX2 decoder and Vulkan UI renderer
are reused. Inline glyph support is shared with the existing menu renderer.
The original screenshot now shows the Start icon rather than literal markup.

## Host adapters and remaining gaps

The startup viewer now continues beyond Start. On a profile without saved settings, it plays the original press-start APT, schedules its authored root `outro` after the child spotlight fade, waits for `ScreenManager.OutroComplete`, then opens the original Welcome Setup APT. Confirmed welcome settings lead to the original `intro_movie`, then Coach Frank and the existing team-name, logo, first-team and profile-name adapters. The WelcomeFlow order is still a close-parity host approximation; the native fresh-profile/memcard order is not fully established.

The difficulty-description text field disables the authored `autoSize=center` behavior that was escaping its word-wrapped box. Coach Frank’s body prompt uses the same correction and remains centered within the cyan panel. Both pages now forward keyboard arrows/Enter and edge-triggered controller D-pad/A into their authored menus, with a 120 ms input throttle. The Welcome difficulty page was captured after this fix; a headless screenshot of settled Coach Frank confirms the prompt wraps to two lines. A headless interaction diagnostic moved the Coach Frank highlight to No, read selection value 1, sent Select, started the root outro label, and observed the authored `ScreenManager.OutroComplete`; the full hidden path then reached team-name entry. Real controller hardware was not tested. The Yes/tutorial branch remains to be traced; continue checking each page’s text and input against retail.

Cutscenes now use the original `screens/main/fmv_popup` APT overlay. At each `fe_movie` interrupt threshold it shows the authored bottom-right **A Skip / B Cancel** prompt. Controller A, Enter or Start skips; B or Backspace dismisses the hint while the movie keeps playing. Hidden captures verified the prompt at the `ea_intro` 5000 ms threshold and simulated A-skip transitions for `ea_intro`, `intro_movie`, and `coach_frank_intro`; the last reached the friend-owned editor handoff. A hidden Coach Frank No-to-team-name flow also completed with zero Vulkan validation messages. Real controller input still needs a separate check. Diagnostics used `--mute`; normal gain remains 2%.

The standalone viewer defaults to 2% audio gain (`--volume 0.02`). `VIEW_STARTUP.cmd` passes the decoded FE audio folder and host save paths under `%USERPROFILE%\Documents\Codex\private`; custom arguments appended to the command override those defaults. Diagnostics used `--hidden --mute`, so no visible game window was opened.

The PC name fields enforce 1..16 ASCII characters and native nonblank/name validation; host sidecars preserve team identity, profile data and settings components, but are not a full retail profile/container or memcard flow. Two logo thumbnails (`goofy`, `regular`) are unavailable in the supplied archives. The viewer stops at the friend-owned editor handoff; the FE `0x0B` transition hook's final destination and initial gameplay are unresolved. The two Welcome preview producers are unattached and released by the host.

Boot resources load synchronously rather than through the native asynchronous boot module. Native network-invite admission, optional GVR and idle attract video remain unimplemented. Native screen-transition scheduling is approximated at some boundaries.

Video decoding is FFmpeg through a hidden pipe, preserving every original frame and file rate. One UI texture is updated in-place with barriers/mips. Decode failures are explicit; FFmpeg diagnostics go to TEMP/skate3-startup-ffmpeg-<pid>.log.

English GSTR/SDEN EA-XA movie audio uses the adapted MIT Skate2 reference decoder and Windows waveOut; it has not been compared to Xbox hardware. Original FE one-shots and press-start ambience are decoded from the user's owned game data with `tools/prepare_startup_audio.py` and played when `--fe-audio` points to the decoded sample folder. The current live run loaded original sample 318 for `titlescreen_start` and ambience bed 23. Existing APT font fallback, masks and stage-scaling limitations remain.
## Press-start title sound

Press-start's authored script calls `Audio.PlaySound(FE_SOUND_SKATE3_TITLE)` when it
opens (welcome/Coach Frank use `FE_SOUND_SKATE3_WELCOME`/`_TUTORIAL`). Chain:

- **INFERRED name lookup.** No `FE_SOUND` string exists in the TU3 image or in any
  fe `.apt/.const` (all of fedata/fedynamic/miscboot searched), so TU3 resolves the
  constant natively, presumably by hash; that routine is not traced. Data support:
  `FE_SOUND_<X>` = vault class `fe` record `<x>` (lowercase, key = lookup8) for 47
  of the 52 constants the screens use; the other 5 have no record. The viewer
  keeps the authored name as a HOST symbol and applies this mapping.
- **RECOVERED record/playback** (TU3 reading via the Rust reference, addresses are
  facts): record +8 = sk8_menu sound id (>= 1 plays), +4 = level (> 0 plays),
  `sub_824955B8`; the front-end block `[level*volume, 1, 0, dt, 1, 1]`,
  `sub_824958F0`; Splice start/voices/step `sub_82975700/829757D0/82975A60/
  82975CC8/82976860`, fade curves `82976FF0`, Rsp0 linear 16.16 resampler, Pan2D1.
  `skate3_title` = sound 375 at level .94 -> container -> record 173: five layers of
  samples 52/53 (pitch .5/1, delays .102/.603/.816/1.075/1.443 s, fades, pans
  -20..-10 deg), 2.29 s. `skate3_start` is 376; nothing authored plays it here.
- **HOST/INFERRED:** volume word = free-skate MixMap Master output 0 (14568/32767);
  the front-end MixMap state is unrecovered. CRT `rand()` seed 1 (two layers carry
  ±0.03 pitch randomisation). 256-sample frames; Windows waveOut 5.1 output, one
  output per one-shot so sounds overlap (retail's front-end object has 10 slots).
  The retail capture check below puts this volume within about 1 dB of retail.
- **Samples:** the bank's tree is read from owned `audio/audiofiles.big` at runtime;
  its 63 EA-XMA samples are decoded once into ignored `private/startup-audio`:

```powershell
python -B tools/prepare_startup_audio.py "../skate 3 data/game/data" private/tools/vgmstream/vgmstream-cli.exe private/startup-audio
```

vgmstream r2117 (`vgmstream-win64.zip`, SHA-256 `6c4a8a38...dc6c`, the Rust
reference's pin) lives in ignored `private/tools/`. All 63 decoded frame counts
equal their SNR headers. Without the folder the viewer logs `FE_SOUND_UNAVAILABLE`.
`--fe-audio DIR` overrides it; `--fe-sound-wav PATH` dumps each render (5.1 PCM16).

## Press-start ambience bed and Start sound

The steady bed under press-start is ambience bed 23, `23_Press_start_screen`
(`ambienceresident.big` .snr header + `ambience.big` .sns body, 5 ch, 48 kHz,
1,511,036 frames = 31.48 s, looping). The Rust reference only exports beds 01-22.

- **RECOVERED chain (TU3 code, addresses are facts).** Table `83026088` (29 x 24
  bytes, set up at `825EB268` with count 29; record key at +16) maps backend 22 to
  vault record `45CD33B77C942951` of class `1FCCED72C8A5FE81`, whose field
  `79948D742323546E` = 10 (the only record with 10; backends 5-8 also map to it,
  the movie backend 24 does not). `8248AA10` stores that field at audio system
  `[-572]+1196`. The audio constructor (`824845B8`, `82484AE4`) sets byte `+1204`
  = 1. Ambience update `824D3E40`: while `+1204` and `+1196 == 10`, the zone is
  forced to `5EADF1818A721AF9` (class `656AAE7BB40F6C7F`): bed 23, volume 1.0,
  time_a 1.0, time_b 1.0. Start (`82609238`) requests `titlescreen_start`
  (key `2E772A5D96767A5F`, sk8_menu 318, level .7, no repeat); its handler
  `82495D54` clears `+1204`, so the zone override ends and the bed fades out.
- **RECOVERED, dead hook:** the press-start intro callback `82608FB0` requests
  `titlescreen_startfx` (key `E3071166217C9661`) with repeat = 1 and `82608F58`
  stops it, but the record has no sk8_menu/HOM/moment sound, so `825DFAF0` sends
  nothing. It is logged as `FE_SOUND_SILENT`, not substituted.
- **Level and fades:** bed gain = zone volume x Ambience MixMap bed output -11 dB
  (Rust reference, retail-checked in four zones); zone phase machine
  `824D3C28/824D3FE0/824D41E0` fades linearly over time_b in and time_a out.
  INFERRED: linear MixMap input->gain; the bed's low-pass/pitch outputs are not
  modelled. HOST: looping waveOut buffers, 5.0 -> 5.1 (L C R Ls Rs -> FL FC FR BL BR).

**Retail capture check** (`retail boot sequence.mp4`, scratch scripts
`bed_align.py`/`fe_level.py`/`fe_energy.py`, ITU 5.1->stereo downmix ASSUMED):
- the decoded bed waveform correlates **0.993** (0.995 on an independent window)
  with the capture; stream position 0 plays at video 19.737 s, about 0.5 s after
  the movie audio ends; the fitted bed explains 97-99 % of the power 21-24 s,
  including its own transients at 23.44 and 24.20 s;
- the Start click (sound 318) starts at 24.603 s; the bed fade-out starts 0.083 s
  later and reaches digital silence at about 25.6 s (1.0 s fade, as traced);
- **FE volume:** the click's energy relative to the in-capture bed is +0.6..+1.2 dB
  over ours (signal 285-525x the residual floor), i.e. a volume word of about
  15,700-16,700 vs the free-skate 14,568 used. Within the method's error
  (downmix assumption, sound 318 randomisation), so 14,568 stays, labelled
  INFERRED-and-consistent. The title swell (sound 375) is about 25 dB under the
  bed here and is not measurable in this capture; the "faint buzz" on entering
  press-start is mostly the bed fading in.
- Open: retail is silent during ESRB although backend 5 also maps to mode 10
  (likely ambience resource readiness in the async boot module); the viewer starts
  the bed with press-start, matching the capture. The ~0.5 s bed start latency,
  the 0.08 s fade-out latency, and the ~0.15 s burst after the autosave warning
  (a screen not implemented here) are not modelled.

`tools/prepare_startup_audio.py` decodes the bed to `private/startup-audio/ambience`
(SHA-256 manifest; decoded frames equal the SNR header).

## Validation and diagnostics

Fresh full MSVC Release build-vulkan-debug build passes, startup /W4 /WX.
CTest43/43 passes, including regenerated builders. Added six inline-format checks;
1498 asset checks pass without optional disc fixtures. A separate CTest run used
the original VLT fixture. Press-start glyph capture3frames, original intro capture,
1000-frame fixed-clock complete boot/Start test, and16-second real-time audio
boot/Start test all shut down with **zero Vulkan validation messages**.
Real-time run presented3837 frames; original audio duration8.94229 seconds.
Private captures: startup-glyphs.png, startup-blackbox.png, startup-complete.png.
No controller hardware or subjective audio-listening comparison was performed.

```powershell
VIEW_STARTUP.cmd --movie pressstart --ticks 120 --freeze --frames 3 --validation --screenshot private/startup-glyphs.png
VIEW_STARTUP.cmd --mute --fixed-step --frames 1000 --test-start-ms 2000 --validation
VIEW_STARTUP.cmd --seconds 16 --test-start-ms 2000 --validation
```

`--movie pressstart|esrb|welcomescreen|coachfrank|skate101` retains individual authored
screen diagnostics. `--state`, `--ticks`, `--freeze`, `--edge-offset` are explicit
inspection controls. `--fixed-step` requires `--mute`; `--test-start-ms` generates
a diagnostic Start gesture, not a normal-game auto-continue policy.

Private original binaries/IDA DB/listings remain in research/private/startup.
The copied database initially folded writable globals as constant; later extracts
correct section permissions. Raw instructions take precedence over pseudocode.
Base-XEX1488D4E4 vs TU5C087C2C/media/signature warning remains unresolved.
Nothing here is hardware-verified Xbox parity. Startup edits are local, uncommitted.
