// ==== demo render ==== render_settings.hpp: the export settings screen's rows and the video's file name.
#include "skate3/replay/render_settings.hpp"

#include <cstdio>
#include <set>
#include <string>

namespace demo = skate3::replay::demo;

static int failures = 0;
static void expect(bool ok, const std::string& what) {
    if (!ok) { ++failures; std::printf("FAIL %s\n", what.c_str()); }
}

int main() {
    demo::RenderChoice c;
    bool rendered = false;
    const auto screen = demo::render_settings_screen(c, [&] { rendered = true; });
    expect(screen.key() == "core:demo/render" && !screen.listed && screen.title == "Render Video", "the screen's identity");
    const auto row = [&](const std::string& title) -> const skate3::assets::HostSettingRow& {
        for (const auto& r : screen.rows) if (r.title == title) return r;
        static const skate3::assets::HostSettingRow none;
        expect(false, "a row " + title);
        return none;
    };
    expect(row("Resolution").text() == "1920 x 1080", "1920 x 1080 by default");
    row("Resolution").change(1);
    expect(c.width == 2560 && c.height == 1440, "right: 2560 x 1440");
    row("Resolution").change(1);
    row("Resolution").change(1);
    expect(c.width == 1280 && c.height == 720, "past the last: back to 1280 x 720");
    row("Resolution").change(-1);
    expect(c.width == 3840 && c.height == 2160, "left from the first: 3840 x 2160");
    expect(row("Frame Rate").text() == "60 fps", "60 fps by default");
    row("Frame Rate").change(1);
    row("Frame Rate").change(1);
    expect(c.fps == 144, "right twice: 144 fps");
    expect(row("Quality").slider && row("Quality").number() == 6, "quality 60 shows as 6 of 10");
    for (int i = 0; i < 9; ++i) row("Quality").change(1);
    expect(c.quality == 100, "quality stops at 100");
    for (int i = 0; i < 20; ++i) row("Quality").change(-1);
    expect(c.quality == 10, "quality stops at 10");
    row("HUD").change(1);
    expect(!c.hud && row("HUD").text() == "Off", "HUD off");
    row("Sound").change(-1);
    expect(!c.sound && row("Sound").text() == "Off", "sound off");
    expect(row("File Name").typed && !row("File Name").activate && row("File Name").max_length == 64, "the file name is typed");
    expect(row("File Name").text() == "(the demo's name)", "no name: the demo's");
    row("File Name").typed("  my kickflip line!.MP4 ");
    expect(c.name == "my kickflip line", "a typed name is cleaned (" + c.name + ")");
    expect(row("Videos go to the videos folder beside skate 3.exe").label, "the folder is a label");
    expect(!rendered, "nothing rendered yet");
    row("Render").activate();
    expect(rendered, "Render starts the render");

    expect(demo::clean_video_name("...") .empty() && demo::clean_video_name("a/b\\c:d") == "abcd", "path characters go");
    std::set<std::string> taken{"videos/my kickflip line.mp4", "videos/my kickflip line (2).mp4"};
    const auto exists = [&](const std::filesystem::path& p) { return taken.contains(p.generic_string()); };
    expect(demo::video_path("videos", c, "University-20261124", exists).generic_string() == "videos/my kickflip line (3).mp4", "a taken name gets a number");
    c.name.clear();
    expect(demo::video_path("videos", c, "University-20261124-1500", exists).generic_string() == "videos/University-20261124-1500.mp4", "no name: the demo's");
    std::printf(failures ? "demo render settings tests FAILED\n" : "demo render settings tests passed\n");
    return failures ? 1 : 0;
}
