# The save icon: where TU3 puts it (2026-11-09)

User: "when not coming out of edit skater it sits in the bottom left but like when coming out of edit skater its in the centre
look into the logic that decided its location cause its dynamic". Game: Skate 3 Xbox 360 TU3 (IDA copy
`research/private/tu3/symbols/sk83_tu3-saveicon.i64`, scripts and dumps in `research/private/tu3/symbols/saveicon/`).
R = RECOVERED (read in code / data), I = INFERRED, P = PROVISIONAL.

## 1. The movie (R)

`data/fe/source/controls/autosave.apt` (fedata.big; the PS3 BLES copy in `default skate backup` is byte-identical, md5
8a9db580..., and so is `screens/main.apt`). main.apt loads it as `_level2` (`loadMovie("source/controls/autosave.swf",
"_level2")`), above everything main.apt and `_level1` (main3dhud) draw. Root frame 0 places `mcWheel` (the save / load tag)
at **(1148, 630)** of the 1280 x 720 stage. Labels: `corner` (frame 4, no move) and `central` (frame 19 moves depth 1 to
**(640, 360)**). Script (`private/hud-data/actions/data_fe_source_controls_autosave.txt`):

```
_global.Save_EnableTag(style, ...)  = autosave.mThis.SetSavingVisible(true, style)
_global.Save_HideTag()              = autosave.mThis.SetSavingVisible(false, "false")
SetSavingVisible(bEnable, style):
  mSaveTagEnabled = bEnable
  if bEnable:
     mStyle = style
     if style == "true":  mScreen._x = 0; mbSetOnce = false; mScreen.gotoAndPlay("central")
     else:                this.UpdatePosition(); mScreen.gotoAndPlay("corner")
     mScreen.mcWheel.gotoAndPlay("save"); mScreen._visible = true; AnimationOn()
  else: mScreen._visible = false; AnimationOff()            (no hide animation)
UpdatePosition(): if (!mbSetOnce && _global.Screen_EdgeOffset > 0) { mScreen._x -= Screen_EdgeOffset; mbSetOnce = true }
SetLoadingVisible(b) (the loading wheel): UpdatePosition(); gotoAndPlay("corner"); mcWheel.gotoAndPlay("load")
```

So the corner is the **bottom right** (1148, 630), moved left by Screen_EdgeOffset in 4:3 (136 -> 1012); the centre is the stage
centre. mScreen is the root (`loadtag = new autosave(this)`; mThis = loadtag).

## 2. Who passes the style (R)

* `Sk8::FE::AptIntegration::CallFunction(eASCall id, bool, char*, int n, ...)` 825D3B38 calls the `_global` names of the table
  `gActionScriptCalls` 8302C608; ids 50 `Load_EnableTag`, 51 `Save_EnableTag`, 52 `Load_HideTag`, 53 `Save_HideTag`
  (8302C6D0..6DC).
* `FrontEndManager::EnableAutoSaveTag(bool bEnable, bool bIsDelete)` 825DF4F8 (asm in `saveicon/asm/825DF4F8-asm.txt`):
  `this+0x1A1 = bEnable` (save tag on). On enable: `CallFunction(51, 0, 0, 2, centre ? "true" : "false", bIsDelete ? "true" :
  "false")` with centre = **`this+0x1A0`**, and `this+0x14B = centre`. On disable: `+0x14B = 0`, `CallFunction(53)`, then
  `Load_EnableTag` again when loading flags (`+0x19C`) are pending. `EnableLoadingTag` 825DF470 does nothing while `+0x1A1`.
* Callers: `EA::Memcard::Sk8IFEMemcard::ShowMemcardActivityIcon(bSaving, bDelete)` 82522310 (every memcard save / delete; a
  load shows the load tag instead) and `OnUpdateIconVisibility` 825223F0 / `sub_82521710` (hide).

## 3. FrontEndManager+0x1A0, "centre the save icon" (R)

Every store of `stb rX, 0x1A0(FrontEndManager)` (`saveicon/t5_field.txt`, decompiles in `saveicon/dec_1a0/`), with the state
named from vtable slots (slot 3 = OnEnter, 4 = OnUpdate, 6 = OnLeave: checked on named OnEnter / OnLeave / OnUpdate) and
StateManagerFrontEnd::Initialize 825E8C40 (state ids = array index):

| value | where | state |
|---|---|---|
| 1 | FrontEndState_CaC::Shutdown 82603358 (Finish 82603290 -> Yes) | Edit Skater (state 15) |
| 0 | CAS shutdown operation complete: 825FAAF0 case 2 (via FECASCallback 825F4B68) | Edit Skater |
| 0 | FrontEndState_CaC::OnUpdate 825FBAE8 state 3, before PopState | Edit Skater |
| 1 / 0 | OnEnter 8260B400 / OnLeave 8260B448 | Keyboard (state 26) |
| 1 / 1 / 0 | OnEnter 8260BF58 / slot 8 8260BFE8 / OnLeave 8260C048 (then the options save) | Options (state 45) |
| 1 / 0 | OnEnter 826102A8 / slot 2 82610828 | Replay Editor (Replay2, state 12) |
| 1 / 0 | cheat effect handler 82656198 (from 82656080) / OnLeave 826555A8 | Extras (state 18; "Miracle Whip items unlocked" etc.) |
| 1 / 0 | 82617FE8 (before PushState(69) = FrontEndState_MagazinePromo) / 82618428 | state 2 (challenge flow, pushed by 828544E0) |
| 1 / 0 | OnEnter 826211F8 / OnLeave 826212F8 | state 59 (online, Net::Core listener) |

The flag is read only when a write starts, so the place is fixed for that icon. No state sets it in gameplay: in-game autosaves
(challenge `TriggerAutoSave` 82855B18, career / progression posters 827CD298 / 827CF570), the team screen (82651B40 posts
`InitAutosave` 0x478AA499 when the screen is left, then PopState: the keyboard has closed), Options (cleared in OnLeave before
its save) and Save Park (keyboard closed, popups, capture states) show the **corner** (I for Save Park and the team screen: the
order of the keyboard's OnLeave and the memcard flow start was not traced frame by frame).

The user's RexGlue capture `M:\videos\Videos\2026-11-01 17-50-26.mp4` (left half: TU3, right half: the port then) shows the
Edit Skater exit: "Yes" on ID_CAC_EXIT_CAC_CONFIRMATION, then black with the orange icon in the centre (t = 14.0 s).

## 4. The dim behind the central icon (R)

`AptRenderingIntegration::CustomControlRender` 825D4828: for the custom control hashed as `"fadebackground"` (8306720C, set in
the ctor 825D3D00) it draws the FE fade and, while `FrontEndManager+0x14B`, `RenderBackground` with colour 8232FA80 =
**(0, 0, 0, 0.8)**. The control is `controls/fadebackground.apt` (one always-placed custom-control sprite, no script), created by
main.apt as `gFadeBackground` in its screen layer after the screen manager, chyron and subtitle and before `gPopups`: it dims the
FE screens and the world, not popups, `_level1` (HUD) or the icon (`_level2`).

## 5. How long it stays (R)

`ShowMemcardActivityIcon` starts the Sk8IFEMemcard stopwatch (+2768) only when the save tag was not already up (+2750), and calls
EnableAutoSaveTag(true) every time. `HideMemcardActivityIcon(bool now)` 825223D0 sets +2751 (hide requested) and, if `now`,
+2752. `OnUpdateIconVisibility` 825223F0 hides when `+2752 || (+2751 && (load tag || (save tag && elapsed > 3.0))) || +2753`:
at least **3.0 s** from the first appearance, and not before the write has finished. The profile autosave flow keeps its write
state at least 2.0 s (StateMemcardAutoSaveFlow 82712878, `mTimeInState / 60 >= 2.0`, SAVE_PROFILE_AND_CONTAINER.md 3.4).

## 6. The port (branch save-icon)

* `assets/save_icon_state.hpp`: the flag (`set_central`) and `notify_write()` (captures the flag at the write).
  `ProfileSave::write()`, `park_session::save` and `remove_saved` call it.
* `SaveIndicator::show(central)` calls the movie's own `SetSavingVisible(true, "true"/"false")`; hide after 3.0 s from the first
  write and 2.0 s from the latest (I: the port's writes finish at once; 2.0 s is the autosave flow's minimum); the 0.8 black quad
  while central. Before: always "central" (the host jumped the root to the label), 2.0 s from the latest write, a 0.5 s tail.
* Edit Skater: `CreateSkaterScreen::finish` Yes sets the flag (CaC::Shutdown), main.cpp clears it after the final build, before
  leaving the set (the shutdown op's end). Every other port write keeps it clear: corner.
* Carried across hosts: a scene reload whose menu does not adopt the loading screen (other UI textures) used to start a fresh,
  hidden icon, so the Edit Skater icon vanished after ~8 loading frames. `PauseMenuHost::adopt_save_icon` now hands the icon's
  state (on, place, timers) and the seen-write serial to the new host (TU3's icon belongs to singletons that outlive FE states).
* HOST capture: `--save-icon-shot PATH` writes PATH-N.png 10 and 60 presented frames after each icon appears.
* Wide screens (port extension, I): the corner follows the gameplay HUD's rule (`apt_hud_edge_offset`): 0 at 16:9 and 136 at
  4:3 are TU3's script; wider, the host sets the root `_x = -offset` (21:9 2560 x 1080: 1329 instead of 1148).
* Not ported because the port has no save there: Options / Keyboard / Replay Editor / Extras cheat codes / MagazinePromo /
  online centre cases. When those get saves, set the flag as in the table (e.g. the cheat-codes branch: `set_central(true)` in the
  code's effect handler 82656198, `false` when Extras closes).
* Known difference: the port draws the dim just under the icon, over popups and the HUD (TU3: under them).

Bottom left vs bottom right: TU3's data and the RexGlue capture's loading wheel (the same clip, same corner) put the corner icon at
the bottom right. The port follows the data; the user's "bottom left" was not reproduced by anything in TU3.
