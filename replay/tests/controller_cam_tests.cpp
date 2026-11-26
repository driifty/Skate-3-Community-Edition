// ==== controller cam ==== controller_cam.hpp: GamePad Viewer's classic overlay layout for one tick's inputs (which pictures, where,
// how opaque), and the art built into the game.
#include "skate3/replay/controller_cam.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }
} // namespace

int main() {
    using namespace skate3::replay;
    {
        const auto idle = controller_quads(ControllerSkin::xbox, {});
        // base, four face buttons, two sticks (the triggers at value 0, the bumpers, back / start and the d-pad are not drawn)
        check(idle.size() == 7, "Xbox at rest: the base, ABXY and the sticks");
        check(idle.front().sheet == 0 && near(idle.front().w, 750.f), "the base first, its full size");
        ControllerInput in;
        in.buttons = 0x1000 | 0x0100 | 0x0001; // A, LB, d-pad up
        in.left_trigger = 255;
        in.left_x = 32767;
        in.right_y = 3000; // inside the dead zone
        const auto q = controller_quads(ControllerSkin::xbox, in);
        bool a_pressed = false, lb = false, up = false, lt = false, stick_left = false, stick_right_still = false;
        for (const auto& c : q) {
            if (c.sheet == 4 && near(c.x, 543.f) && near(c.y, 305.f) && near(c.sy, 48.f)) a_pressed = true;
            if (c.sheet == 2 && near(c.x, 107.f)) lb = true;
            if (c.sheet == 6 && near(c.x, 261.f) && near(c.y, 345.f)) up = true;
            if (c.sheet == 1 && near(c.x, 152.f) && near(c.alpha, 1.f)) lt = true;
            if (c.sheet == 5 && near(c.x, 144.f + 22.f) && near(c.y, 239.f)) stick_left = true;
            if (c.sheet == 5 && near(c.x, 432.f) && near(c.y, 352.f)) stick_right_still = true;
        }
        check(a_pressed, "A pressed: the lit picture, 5 px lower");
        check(lb && up, "LB and d-pad up drawn when pressed");
        check(lt, "LT at 255: the trigger fully opaque");
        check(stick_left, "left stick full right: 22 px right");
        check(stick_right_still, "right stick inside the dead zone: still");
    }
    {
        const auto idle = controller_quads(ControllerSkin::playstation, {});
        check(idle.size() == 11, "PS4 at rest: the base, the face buttons, the sticks and the d-pad");
        ControllerInput in;
        in.buttons = 0x8000 | 0x0080; // triangle, R3
        in.right_trigger = 128;
        const auto q = controller_quads(ControllerSkin::playstation, in);
        bool triangle = false, r3 = false, r2 = false;
        for (const auto& c : q) {
            if (c.sheet == 4 && near(c.x, 625.f) && near(c.y, 159.f) && near(c.sx, 169.f) && near(c.sy, 57.4f)) triangle = true;
            if (c.sheet == 5 && near(c.x, 484.f) && near(c.sx, 192.f)) r3 = true;
            if (c.sheet == 1 && near(c.x, 598.f) && near(c.sx, 101.f) && std::fabs(c.alpha - 128.f / 255.f) < 0.01f) r2 = true;
        }
        check(triangle, "triangle pressed: the lit row");
        check(r3, "R3: the pressed right stick");
        check(r2, "R2 half way: the right trigger half opaque");
    }
    check(controller_quads(ControllerSkin::off, {}).empty(), "Off draws nothing");
    {
        ControllerCam cam;
        std::vector<skate3::assets::SkateTexture> textures;
        const auto said = cam.load(std::filesystem::temp_directory_path() / "skate3-no-controller-here", textures);
        check(said == "the game's own pictures", "no pictures in the folder: the built-in art");
        check(cam.ready(ControllerSkin::xbox) && cam.ready(ControllerSkin::playstation) && textures.size() == 14, "both skins, seven sheets each");
        // the Xbox base: transparent in its corner, the body opaque in its middle; each sheet twice its SVG size (rounded up)
        const auto& base = textures.front();
        check(base.width == 1500 && base.height == 1262, "the Xbox base at 2 pixels per SVG pixel");
        check(textures[7].width == 1614 && textures[7].height == 1198, "the PlayStation base after the Xbox's seven sheets");
        const auto alpha = [&](std::uint32_t x, std::uint32_t y) { return base.rgba[(std::size_t(y) * base.width + x) * 4 + 3]; };
        check(alpha(2, 2) == 0 && alpha(750, 700) == 255, "the base: a clear corner, an opaque body");
        std::vector<skate3::render::UiVertex> vertices;
        std::vector<skate3::render::UiBatch> batches;
        ControllerInput in;
        in.buttons = 0x1000;
        cam.draw(ControllerSkin::xbox, in, 1.f, 1.f, 0.44f, 16.f / 9.f, vertices, batches);
        check(batches.size() == 7 && vertices.size() == 42, "drawn: one quad a picture");
        check(near(vertices.front().position[0], 1.f - 0.44f / 630.f * 750.f / (16.f / 9.f)) && near(vertices.front().position[1], 1.f - 0.44f),
              "the base's top left: right / bottom minus its size, square pixels");
    }
    if (!failures) std::printf("controller_cam_tests: all passed\n");
    return failures == 0 ? 0 : 1;
}
