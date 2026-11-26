// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== controller cam ==== HOST (Community Edition; the user, 2026-11-26: "inside the same menu add a controller cam per se, pull
// your images from gamepad viewer, allow the user to toggle between ps and Xbox controller"). The Replay Editor's menu row
// "Controller" draws a controller over the replay, and into Render Video's video, showing the recorded inputs of the tick on screen.
// The look is GamePad Viewer's classic overlay (https://gamepadviewer.com/; overlay.gamepadviewer.com/loader/style.css
// `.controller.xbox` / `.controller.ds4` for the places, tester.js for the behaviour: buttons light when pressed past 0.25, the
// triggers fade in with their value, the sticks move 22 CSS pixels at full tilt outside a 0.25 dead zone).
// THE ART: GamePad Viewer's classic overlay SVGs, in the repository at the user's word that they have the rights (2026-11-26:
// "Repo, I have rights"; replay/editor/art/controller/README.md). tools/make_controller_art.py turns each SVG into the PNG beside
// it (2 pixels per SVG pixel) and the build puts those PNGs inside the game (cmake/embed_files.cmake -> controller_art_file).
// A PNG of the same name in a controller folder beside the exe (controller_images_folder(): <folder>/xbox/<sheet>.png,
// <folder>/ps4/<sheet>.png + controller.txt "scale N") replaces the game's own, sheet by sheet, with no build.
// THE PLACES: one table, controller_cam.cpp (kXbox / kPs4 sheet sizes, `controller_quads`): art drawn to GamePad Viewer's sheet
// layout drops in as it is; other art changes the table there.
#include "skate3/assets/skate_map.hpp"
#include "skate3/render/ui.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace skate3::replay {

enum class ControllerSkin : std::uint8_t { off = 0, xbox = 1, playstation = 2 };
inline const char* controller_skin_name(ControllerSkin s) {
    return s == ControllerSkin::xbox ? "Xbox" : s == ControllerSkin::playstation ? "PlayStation" : "Off";
}

// One tick's pad as a demo row records it (XInput: the button bits, triggers 0..255, sticks -32768..32767 with +y up).
struct ControllerInput {
    std::uint16_t buttons = 0;
    std::uint8_t left_trigger = 0, right_trigger = 0;
    std::int16_t left_x = 0, left_y = 0, right_x = 0, right_y = 0;
};

// One picture drawn for a tick: a part of one of the skin's sheets (from sx, sy, the quad's size) at a place on the controller, in
// CSS pixels of GamePad Viewer's layout (the base picture's box), how opaque, and mirrored or not (CSS rotateY(180deg)).
struct ControllerQuad {
    int sheet = 0;
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    float sx = 0.f, sy = 0.f;
    float alpha = 1.f;
    bool mirror = false;
};

// A skin's sheets in order (0 = the base): the PNG's name (<skin folder>/<name>.png) and the SVG's CSS size (its root width / height).
struct ControllerSheetInfo {
    const char* name;
    float css_w, css_h;
};
std::span<const ControllerSheetInfo> controller_sheets(ControllerSkin);
const char* controller_skin_folder(ControllerSkin); // "xbox" / "ps4"
// The controller's CSS box (.controller.xbox 750 x 630, .controller.ds4 806 x 598).
std::array<float, 2> controller_size(ControllerSkin);
// The quads for these inputs in drawing order (the overlay's DOM order), the base first; nothing that is not shown.
std::vector<ControllerQuad> controller_quads(ControllerSkin, const ControllerInput&);

// Where pictures that replace the game's own are: SKATE3_CONTROLLER_DIR, else the `controller` folder beside the game's exe when it
// holds a controller.txt; else none (empty).
std::filesystem::path controller_images_folder();

class ControllerCam {
public:
    // Makes both skins' sheets and appends them to `textures` (the UI texture list: their slots are its indexes): each sheet's PNG
    // from `folder` when it is there (<folder>/xbox/<sheet>.png, <folder>/ps4/<sheet>.png, at controller.txt's "scale" pixels per
    // CSS pixel), else the game's own (built in). Returns a line for the log: where the pictures came from.
    std::string load(const std::filesystem::path& folder, std::vector<assets::SkateTexture>& textures);
    bool ready(ControllerSkin skin) const;
    // The controller for `input`, `height` clip units tall (the screen is 2), its right / bottom edge at (right, bottom) in clip
    // space (y down); `aspect` = the screen's width / height.
    void draw(ControllerSkin skin, const ControllerInput& input, float right, float bottom, float height, float aspect,
              std::vector<render::UiVertex>& vertices, std::vector<render::UiBatch>& batches) const;

private:
    struct Sheet {
        std::uint32_t slot = 0, width = 0, height = 0;
        float scale = 2.f; // its pixels per CSS pixel
    };
    std::array<std::vector<Sheet>, 3> sheets_{}; // by skin
};

} // namespace skate3::replay
