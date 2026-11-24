# Community Edition bug log (branch `ce-bugs`)

Small bugs and quick jobs done on the `ce-bugs` branch (worktree `..\skate3-ce-bugs`), newest first. Each entry: what was
wrong, what changed, how it was checked, what was not. The user's test folder for this branch is
`.TESTING BUILDS\Skate 3 Community Edition - Bugs` in the Community Edition clone (tools/make_test_folder.py with that OUT).

## 2026-11-24: the launcher squashes its pages in a small window (Controllers page)

User: "ui looks good at scale on controller config however when its minimized to run in a window it squishes it all can
we make it properly scale itself to fit in smaller and smaller windows" (screenshots: full screen at 2560 x 1440 looks
right; the default 1200 x 750 window wraps the Controllers page's rows and cuts it off behind a scroll bar).

**Cause.** The launcher draws at one fixed size (main.qss: 10 pt text, fixed paddings; fixed widget sizes). A small
window could only re-flow the page (FlowLayout rows wrap) and scroll: at 1200 x 750 the Controllers page needed 810 px
more height than it had.

**Fix (HOST, launcher only).** `launcher/gui/ui_scale.py`: the whole window is drawn at one scale, the largest step
(0.5 .. 1 in 0.025 steps) at which the Controllers page (the fullest page) fits the window with every row of boxes on one
line; never above 1, so the full-screen look is unchanged. What scales: the stylesheet's px / pt lengths (fonts,
padding, radii; 1-2 px lines stay), layout margins / spacing, spacers, fixed / minimum / maximum widget sizes, label
pictures (logo) and button icons; the stick preview draws its lengths times the scale; the mod list's icon / grid sizes
follow it. One scale for every page (changing page never resizes the sidebar). Below 0.5 the text is unreadable, so the
pages scroll instead. The window's minimum size went from 960 x 620 to 640 x 400.
- How the scale is chosen: `ControllersPage.natural_size()` (every flow row on one line, nothing scrolled) plus the
  window around the page, measured AT a scale; sizes do not shrink in proportion (the style's own arrows / frames, 1 px
  lines: the need per unit of scale grows from 1301 px at scale 1 to 1464 px at 0.5), so a linear guess picked 0.7 where
  0.8 fits. `fit_scale` binary-searches the steps; each step's need is cached (it does not depend on the window size) and
  the cache is dropped when the need at the current scale changes (another handler's boxes, a longer device name). A
  restyle costs about 60 ms; a first fit up to about 300 ms, later fits one restyle. Fits run 40 ms after the last resize,
  on show (before the first frame) and when the page's boxes change.
- Values the launcher's own code sets while scaled are taken as new full-size values at the next fit; the mod details
  panel (animated width) is left out (`ui_scale.SKIP`).

**Measured (hidden window, WA_DontShowOnScreen, scratch launcher root, no pad read):** scale 1 at 2560 x 1400, 0.8 at
1920 x 1040, 0.75 at 1600 x 1000, 0.65 at 1440 x 900, 0.525 at 1200 x 750 (all with nothing to scroll); 0.5 and scrolling
at 1000 x 620 and below. The same size gives the same scale whichever way the window was resized. Home / Mods / Game
Settings checked at 1200 x 750 and 2560 x 1400 (smaller with the window, nothing broken).
Tests: launcher/tests/test_ui_scale.py (stylesheet scaling, steps, the search, a window at 1280 x 800 / 1500 x 950 / back
to full size restores every size, a tiny window stops at 0.5 and scrolls); launcher suite 55 / 55.

Test folder: `.TESTING BUILDS\Skate 3 Community Edition - Bugs`, build 562515 (this commit's launcher and game).

User's choice (asked: every page shrinks with the window, or only the Controllers page?): "Keep it for all".

**Not checked:** a real drag-resize by hand (the fit waits for a 40 ms pause; the page re-flows at the old scale while
dragging); a 125 % / 150 % Windows display scale (measured at run time, so it should hold).
