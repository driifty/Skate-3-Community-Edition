# The controller cam's art

The Replay Editor's controller cam (menu row **Controller: Off / Xbox / PlayStation**, `replay/editor/include/skate3/replay/controller_cam.hpp`)
draws these pictures.

- **Source:** GamePad Viewer's classic overlay skins (https://gamepadviewer.com/, `overlay.gamepadviewer.com/loader/xbox-assets/` and
  `ps4-assets/`). The project owner confirmed on 2026-11-26 that they have the rights to put this art in the repository.
- `xbox/` and `ps4/`: one SVG per sheet (the layout uses 7 sheets per controller). Each SVG has the PNG made from it beside it.
- The PNGs are 2 pixels per SVG pixel, drawn by Microsoft Edge (headless, transparent background):
  `python tools/make_controller_art.py`. Run it after changing an SVG, then build. The build puts the PNGs inside the game
  (`cmake/embed_files.cmake`, `replay/CMakeLists.txt`).
- **Where each picture goes:** one table in `replay/editor/src/controller_cam.cpp` (`kXbox` / `kPs4` and `controller_quads`). It follows
  GamePad Viewer's own `style.css`, so art drawn to the same sheet layout drops in unchanged. Art with a different layout means
  changing that table.
- **Trying art without a build:** run `python tools/make_controller_art.py --out "<game folder>\controller"`. The game uses a
  `controller` folder beside `skate 3.exe` (`xbox\<sheet>.png`, `ps4\<sheet>.png`, `controller.txt` with `scale 2`) in place of
  its own pictures, sheet by sheet.
