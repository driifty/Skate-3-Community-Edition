// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== Realistic Mod ==== The Realistic Mod's settings window (HOST, Community Edition; user, 2026-12-03: "For that I think a custom UI
// popup would be better like the advanced replay editor or tas tool, rework it, add a save and load button too"). A panel on the right
// of the screen, over the game: the game keeps running, so the pad skates while the mouse sets the values and every change is felt at
// once. Drawn with the Advanced Editor's kit (replay/studio ui.hpp) in the front end's font, the TAS tools' colours.
//   header   the mod On / Off, the close box
//   tabs     Physics, Tricks, Grinds, Assists, Camera: a slider a value (drag it, the wheel over it; right click or a double click puts
//            back Skate 3's own value, the mark on the track), a switch a setting. Tunables: Krinsher's tunables (user, 2026-12-03: his
//            Reflipped table's Tunables group, "credit him"), a chip a group, the values in the game's own numbers; the lists scroll
//            (the wheel away from a track, the bar on the right)
//   Presets  the built-in two and the saved files (the one the settings match is marked), a name box, Load / Save / Delete / Folder:
//            Save writes the name typed (or, with the box empty, the saved preset picked; a second click replaces one that is there)
//   footer   what the row under the mouse does, messages
// F12 (the game) or the mod page's Open Settings Window opens it; F12, Esc or the close box shuts it. Everything goes through the running
// mod (modding::realistic_control()): the settings are the mod's own (saved with it, in demos and TAS runs as before).
#include "skate3/assets/text_edit.hpp"
#include "skate3/modding/realistic_mod.hpp"
#include "skate3/render/ui.hpp"
#include "skate3/replay/studio/ui.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets { struct AptFontBinding; }

namespace skate3::viewer::host {

namespace rui = replay::studio::ui;

// What the window asks of the game.
struct RealisticWindowLinks {
    std::function<bool()> mod_on;            // the mod is switched on (Game Settings > Mods)
    std::function<void(bool)> set_mod_on;    // switch it on / off there
    std::function<bool()> online;            // in an online session: the game plays stock Skate 3 whatever is set
    std::function<void(const std::filesystem::path&)> open_folder; // the presets folder in Explorer
};

class RealisticScreen {
public:
    RealisticWindowLinks links;
    const assets::AptFontBinding* font = nullptr; // the front end's "Futura Std Medium"

    bool is_open() const { return open_; }
    void open();
    void close();
    void toggle() { if (open_) close(); else open(); }
    // the name box is being typed into: the host turns the window's text queue on and hands its keys over (text_keys) before frame()
    bool typing() const { return open_ && naming_; }
    void text_keys(std::vector<assets::TextKey> keys, assets::TextClipboard clipboard) { keys_ = std::move(keys); clip_ = std::move(clipboard); }
    // the pointer is over the window (the game leaves the mouse to it)
    bool over(const rui::Input& in) const { return open_ && panel_.contains(in.pointer); }

    // One displayed frame: the mouse and keyboard (Esc, Enter, Ctrl+S, typing); draws the window when open and `visible` (not under a menu).
    void frame(const rui::Input&, double seconds, bool visible = true);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    void message(std::string text, double seconds = 3.0);

    // Test hook (hidden runs have no mouse): "F:command;..." at the window's frames F (counted from its first frame, open or not):
    // open, close, tab=N, group=N (Tunables' group N), click=x,y, rclick=x,y, dclick=x,y, drag=x0,y0,x1,y1,N, move=x,y, wheel=N,
    // scroll=N (rows down the list at the pointer), type=TEXT (into the name box), key=ESC|RETURN|CTRL+S. tap=WHAT clicks a named place
    // (test_rect).
    void set_script(std::string script);
    std::string trace_line() const;
    // Where things are this frame (UI units, after a frame): "close", "power", "tab:N", "group:N", "row:N", "track:N" (N = the row's
    // index in the list shown, section titles counted), "preset:N", "name", "load", "save", "delete", "folder", "switch_on". Empty when
    // not drawn (or scrolled out of sight).
    rui::Rect test_rect(std::string_view what) const;

private:
    struct PresetItem { std::string name; bool built_in = false; bool current = false; };
    void layout();
    void draw_header(modding::RealisticControl&);
    void draw_tabs();
    void draw_rows(modding::RealisticControl&);
    void draw_off();
    void draw_presets(modding::RealisticControl&);
    void draw_footer();
    bool button(std::string_view id, const rui::Rect&, std::string_view label, bool on = false, bool enabled = true);
    std::uint32_t wid(std::string_view id) const;
    void handle_keys(modding::RealisticControl&);
    void apply_script(rui::Input&);
    void do_save(modding::RealisticControl&);
    void do_load(modding::RealisticControl&);
    void do_delete(modding::RealisticControl&);
    void remember(std::string_view what, const rui::Rect& r);

    bool open_ = false;
    int tab_ = 0;
    int group_ = 0;              // Tunables: Krinsher's group shown
    std::map<std::string, float> scroll_; // each list's scroll
    float w_ = 1280.f;
    rui::Input in_;
    rui::Canvas canvas_;
    rui::Rect panel_, header_, tabs_, groups_, body_, presets_, footer_;
    std::uint32_t active_ = 0;   // the button pressed (released over it = a click)
    int drag_row_ = -1;          // the slider being dragged
    bool drag_changed_ = false;
    std::string hint_;           // the row under the mouse
    std::vector<PresetItem> items_;
    int selected_ = -1;          // into items_
    float preset_scroll_ = 0.f;
    bool naming_ = false;
    assets::TextEdit name_;
    std::vector<assets::TextKey> keys_;
    assets::TextClipboard clip_;
    enum class Confirm { none, replace, remove } confirm_ = Confirm::none;
    std::string confirm_name_;
    double confirm_until_ = 0.0;
    std::string message_;
    bool message_warn_ = false;
    double message_until_ = 0.0, clock_ = 0.0;
    double last_press_ = -10.0;           // the last left press (a double click)
    std::array<float, 2> last_at_{};
    std::vector<std::pair<std::string, rui::Rect>> places_; // test_rect
    // the test script
    struct ScriptItem { std::uint64_t frame; std::string command; };
    struct ScriptDrag { float x0, y0, x1, y1; std::uint64_t from, to; };
    std::vector<ScriptItem> script_;
    std::vector<ScriptDrag> script_drags_;
    std::uint64_t script_frame_ = 0, script_release_ = 0;
    std::optional<std::array<float, 2>> script_pointer_;
};

} // namespace skate3::viewer::host
