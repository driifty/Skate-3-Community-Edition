// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== The reworked Replay Editor (Community Edition, 2026-11-30; user: "anything you implement you should be able
// to do with a keyboard and mouse in replay editor, i want u to be able to keyframe properly, custom camera support like the mod for
// skater xl has where you can add custom effects loaded from fx packs as a mod, implement anything you think would be good in a
// modern replay editor"). A screen of its own (no retail movie): a timeline with tracks of keys (camera, shake, speed, look) and
// FX clips, an inspector, a camera flown with the mouse and keyboard (or a pad), presets from FX packs, undo / redo, saved edits.
// The host (replay/editor editor_host.hpp) plays the recording at time() through camera() and look(). research/REPLAY_STUDIO.md.
#pragma once

#include "skate3/assets/retail_screen.hpp"
#include "skate3/replay/studio/bundle.hpp"
#include "skate3/replay/studio/camera_rig.hpp"
#include "skate3/replay/studio/fx.hpp"
#include "skate3/replay/studio/project.hpp"
#include "skate3/replay/studio/ui.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace skate3::replay::studio {

// A pad as XInput reads it (wButtons bits, triggers 0..255, sticks -32768..32767).
struct PadState {
    std::uint16_t buttons = 0;
    std::uint8_t left_trigger = 0, right_trigger = 0;
    std::int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};

// What the editor asks of the game (the host fills it).
struct StudioLinks {
    std::function<Subject(double t, float smoothing)> subject; // the recording at a time (seconds from its first frame)
    std::function<void()> exit;                                // leave the editor (the recording is cleared, play resumes)
    std::function<void()> normal_editor;                       // back to the normal (retail) editor on the same recording
    // Save Project: the host adds the ride's demo clip ("clip.s3demo": the demo in the editor, else this run's history over the
    // recording's ticks) and the map, and writes the bundle. "" = saved, else why not.
    std::function<std::string(const std::filesystem::path& file, Bundle bundle)> save_project;
    // Open Project: the host puts a project's clip (written to `demo`) into the editor (its recorded frames; the same map only). "" = it
    // will (the recording changes, then the project's edit is applied), else why not.
    std::function<std::string(const std::filesystem::path& demo)> open_demo;
    // Render Video through the demo renderer (a headless copy re-runs the clip, with sound): the edit as JSON and the FX pack folders a
    // project brought along. "" = the render settings are open, else why not.
    std::function<std::string(const std::string& edit_json, const std::vector<std::filesystem::path>& fx_roots)> render_video;
    std::filesystem::path edits_dir;                           // where projects are saved (Ctrl+S) and opened from (Ctrl+O)
    // The normal (retail) editor's take as replay::take_text ("" = none): a project carries it ("take.txt"), and opening one hands it
    // back (open_take), so a replay saved from either editor opens with both editors' work.
    std::function<std::string()> normal_take;
    std::function<void(const std::string& take_text)> open_take;
    std::vector<std::filesystem::path> fx_roots;               // folders of FX packs (installed mods, the player's own)
    std::function<std::string()> host_message;                 // a line the game has for the player ("" = none)
    std::filesystem::path videos_dir;                          // where Export Video writes its .mp4 files
    // The Graphics tab: the game's own Graphics Overhaul settings (an edit's "On" starts from them) and the mod's skies folder
    // (local/mod-data/graphics-overhaul/skies: .hdr / .exr panoramas).
    std::function<OverhaulSettings()> game_overhaul;
    std::filesystem::path skies_dir;
};

// Export Video: the trim drawn frame by frame at a fixed rate (the speed track's slow motion as more frames) into an .mp4.
struct ExportSettings {
    int fps = 60;
    int quality = 0; // 1..100 (0: the writer's default)
    std::filesystem::path file;
};

class StudioScreen final : public assets::FeScreen {
public:
    StudioScreen();
    StudioLinks links;
    const assets::AptFontBinding* font = nullptr; // the front end's "Futura Std Medium"

    // FeScreen: the editor is one screen alone (no crossbar); it reads its own input in frame().
    void open() override;
    void close() override;
    bool input(assets::FeInput) override { return false; }
    void update(double) override {}
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const override;
    bool is_open() const override { return open_; }

    // The recording the editor shows: `id` changes when it is another one (a fresh edit then; the last one can be restored).
    void set_recording(std::uint64_t id, double seconds);
    // The host has a screen over the editor (Render Video's settings): no input, no panels, the picture as it is.
    void set_covered(bool covered) { covered_ = covered; }
    // One displayed frame: the mouse / keyboard / pad, playback, the camera and look of this frame, the UI.
    void frame(const ui::Input&, const PadState&, double seconds);
    // Right after opening: these pad buttons are already down (the press that opened the editor makes no edge in it).
    void hold_pad(const PadState& p) { pad_prev_ = p; }

    double time() const { return t_; }                      // the playhead (seconds from the recording's first frame)
    const CameraPose& camera() const { return camera_; }    // this frame's camera (shake included)
    const Look& look() const { return look_; }              // this frame's look (FX clips laid over the look track)
    bool avoid_walls() const { return avoid_walls_; }
    bool ui_hidden() const { return ui_hidden_; }
    bool playing() const { return playing_; }
    const std::vector<FxPack>& packs() const { return packs_; }
    const Project& project() const { return project_; }
    // Test / script hooks (--menu-input): the playhead, a project in place of the current one.
    void seek(double t);
    void load_project(Project);
    std::string trace_line() const; // one line for --replay-trace
    // ---- saved replays (user, 2026-11-30: "save replay files"): one .s3replay in links.edits_dir holds the ride, this edit and the
    // normal editor's take. The normal editor's Save Replay / Load Replay use these too (the editor need not be open).
    std::string write_project(std::filesystem::path* written = nullptr); // "" = saved (`written`: the file)
    std::string open_project_file(const std::filesystem::path&);        // "" = it opens (its ride loads, then its edit), else why not
    // ---- Export Video (the host writes the frames: replay/editor editor_host.hpp)
    std::optional<ExportSettings> take_export_start();     // the player asked for an export this frame
    bool exporting() const { return exporting_; }
    bool export_complete() const { return export_complete_; } // every frame of the trim has been shown
    bool export_cancelled() const { return export_cancel_; }
    void export_done(std::string message);                 // the host closed the file (or gave up): the editor is back
    // Test hook (hidden runs have no mouse or keyboard): SKATE3_STUDIO_INPUT="F:command;F:command;..." at editor frames F (from 1 each
    // time the editor opens): key=K / key=CTRL+S (pressed that frame), hold=W/30 (held 30 frames), move=x,y, click=x,y, dclick=x,y,
    // rclick=x,y, drag=x0,y0,x1,y1,N, look=dx,dy,N (a right-drag over the picture), wheel=N, at x,y in UI units (720 high).
    void set_script(std::string script);

private:
    // ---- model operations (each pushes undo)
    void edit(); // before a change: the project as it was, for undo
    void key_camera(bool everything);
    void delete_selection();
    void copy_selection();
    void paste();
    void select_all();
    void set_ease_of_selection(std::optional<Ease> ease, int step);
    void toggle_cut_of_selection();
    void apply_camera_preset(const CameraPreset&);
    void add_fx_clip(const FxPreset&);
    // user, 2026-11-30: "need to be able to trim a clip, also you cant disable a effect once youve turned it on"
    void set_trim_point(bool out, bool clear);      // I / O, the transport's Set In / Set Out (clear: back to the recording's end)
    void trim_to_playhead(bool end);                // [ / ]: the selected FX clips' start / end at the playhead (none selected: I / O)
    void switch_fx(std::vector<std::uint32_t> ids); // M: those FX clips off / on (none given: the selected ones, else the ones here)
    void toggle_preset(const FxPreset&);            // an FX tab button: off when it is on here, on again when off here, else a clip
    bool preset_on_here(std::string_view id) const; // a clip of that preset is on at the playhead
    void save_edit();
    void save_project();
    void open_load_list();
    void load_edit(const std::filesystem::path&);
    void open_project(const std::filesystem::path&);
    void render_video();
    void reload_packs();
    void set_mode(CamMode);
    void message(std::string text, double seconds = 3.0);
    // ---- the timeline's view. Ripple (user, 2026-11-30: "trip clips with shifting timeline"): with a trim, the timeline is the
    // trimmed clip alone (the ruler counts from the in point, the parts cut away are off its ends) and it shifts when the trim
    // changes; off (R): the whole recording with the cut parts darkened.
    bool rippled() const { return ripple_ && (project_.in > 0.0 || project_.out > 0.0); }
    double zero() const { return rippled() ? project_.in_point() : 0.0; }        // the ruler's 0:00 (recording seconds)
    double first_shown() const { return rippled() ? project_.in_point() : 0.0; } // where the playhead can go
    double last_shown() const { return rippled() ? project_.out_point() : project_.length; }
    std::string at(double t) const;  // a recording time as the ruler shows it
    void fit_view();                 // the trim, with room at each end for its handles
    void keep_view();                // while rippled: the view stays on the trim (easing there when the trim changed)
    // ---- the frame
    void handle_keys(const ui::Input&, double seconds);
    void handle_pad(const PadState&, double seconds);
    void pilot(const ui::Input&, const PadState&, double seconds); // the live camera flown with the mouse / keys / pad
    void sync_live();                                              // the live camera follows the track while not flown
    void layout();
    void draw_top_bar();
    void draw_inspector();
    void inspector_camera(ui::Rect&);
    void inspector_look(ui::Rect&);
    void inspector_fx(ui::Rect&);
    void inspector_presets(ui::Rect&);
    void inspector_graphics(ui::Rect&); // the Graphics tab: the edit's Graphics Overhaul and Render Video's quality
    void draw_timeline();
    void draw_popup();
    void draw_hidden_hint();
    void draw_camera_path(); // the camera track's path in the picture (while the player flies a camera of their own, or always: P)
    // ---- widgets (immediate mode: drawn and handled in one go)
    bool button(std::string_view id, const ui::Rect&, std::string_view label, bool on = false, bool enabled = true);
    bool slider(std::string_view id, const ui::Rect&, std::string_view label, float& value, float min, float max, float step, float neutral,
                std::string_view format);
    void section(ui::Rect&, std::string_view title);
    bool hovered(const ui::Rect& r) const { return !modal_blocked() && r.contains(in_.pointer); }
    bool modal_blocked() const { return popup_ != Popup::none && !in_popup_; }
    std::uint32_t wid(std::string_view id) const;
    // ---- timeline helpers
    float x_of(double t) const;
    double t_of(float x) const;
    double snap(double t, bool force = false) const;
    void zoom_at(double t, float factor);
    std::vector<std::pair<double, std::uint32_t>> all_keys() const; // every key's time and id
    double key_time(std::uint32_t id) const;
    bool move_key(std::uint32_t id, double t);
    Subject subject(double t, float smoothing) const { return links.subject ? links.subject(t, smoothing) : Subject{}; }
    const Key<CameraValue>* single_camera_key() const;
    const FxPreset* preset(std::string_view id) const;

    bool open_ = false;
    std::uint64_t recording_id_ = 0;
    Project project_;
    std::optional<Project> last_project_; // the edit of the recording before (Restore Last Edit)
    std::optional<Project> pending_project_; // an opened project's edit, applied when its clip is the recording
    std::vector<std::filesystem::path> extra_fx_roots_; // the FX packs opened projects carried (after the installed ones)
    bool covered_ = false;
    History history_;
    double t_ = 0.0;
    bool playing_ = false, loop_ = true, snap_on_ = true;
    double view_start_ = 0.0, view_len_ = 10.0;
    bool ripple_ = true;      // the timeline is the trim alone (R)
    bool fit_pending_ = true; // fit the view to the trim at the next draw (a new recording, a cleared trim)
    double dt_ = 0.0;         // this frame's seconds
    std::set<std::uint32_t> selected_;      // keys (every track) and FX clips by id
    // the live camera: what the view shows while the player flies it (`live_dirty_`), else the track at the playhead
    CameraValue live_;
    bool live_dirty_ = false;
    CamMode mode_ = CamMode::orbit;         // the kind of camera keys are written as
    float fly_speed_ = 4.f;                 // m/s
    CameraPose camera_;
    Look look_;
    bool avoid_walls_ = true;
    int tab_ = 0;                           // inspector: 0 Camera, 1 Look, 2 FX, 3 Cameras, 4 Graphics
    std::array<float, 5> scroll_{};
    std::vector<std::filesystem::path> skies_; // the Graphics tab's skies (links.skies_dir), looked at every few seconds
    double skies_scanned_ = -100.0;
    bool ui_hidden_ = false;
    float panel_opacity_ = 1.f;             // the panels fade while the camera is flown (the whole frame shows)
    int path_mode_ = 0;                     // the camera path in the picture: 0 while flying your own camera, 1 always, 2 never (P)
    enum class Popup { none, exit, load, help, context, export_settings, exporting };
    Popup popup_ = Popup::none;
    bool in_popup_ = false;                 // drawing the popup itself (its widgets take input)
    std::vector<std::filesystem::path> load_list_;
    std::uint32_t context_key_ = 0;         // the key / clip the context menu is for
    std::array<float, 2> context_at_{};
    double context_opened_at_ = -1.0;
    bool wheel_used_ = false;               // a slider took this frame's wheel (the panel does not scroll)
    // Export Video
    ExportSettings export_settings_;
    std::optional<ExportSettings> export_start_;
    bool exporting_ = false, export_complete_ = false, export_cancel_ = false;
    double export_t_ = 0.0;
    std::uint64_t export_frames_ = 0;
    void begin_export();
    std::string message_;
    double message_until_ = 0.0, clock_ = 0.0;
    std::vector<FxPack> packs_;
    std::vector<std::string> pack_problems_;
    std::string last_preset_ = "builtin/vx";
    // the clipboard: keys by track (times relative to the first)
    struct Clipboard { CameraTrack camera; ShakeTrack shake; FloatTrack speed; LookTrack look; std::vector<FxClip> fx; bool any = false; } clipboard_;
    // interaction
    enum class Drag { none, scrub, keys, box, clip_move, clip_start, clip_end, in_head, out_head, slider, pan, speed_value };
    Drag drag_ = Drag::none;
    std::uint32_t active_ = 0;             // the widget held (slider / button)
    float press_x_ = 0.f, press_y_ = 0.f, last_x_ = 0.f;
    double press_t_ = 0.0;
    bool dragged_ = false;
    std::vector<std::pair<std::uint32_t, double>> drag_from_; // keys being moved: id and time when the drag began
    FxClip drag_clip_{};
    float drag_value_ = 0.f;
    bool slider_pushed_ = false;            // the slider being dragged has pushed its undo step
    bool looking_ = false, orbiting_ = false, panning_ = false; // a viewport drag (right / Alt+left / middle) under way
    float view_x_ = 0.f, view_y_ = 0.f;     // where the cursor was last frame during a middle / Alt+left drag
    bool view_drag_started_ = false;
    double last_click_time_ = -1.0;
    float last_click_x_ = 0.f, last_click_y_ = 0.f;
    double step_hold_ = 0.0, step_repeat_ = 0.0;
    PadState pad_prev_{};
    // the test script (set_script)
    struct ScriptEvent { std::uint64_t frame = 0; std::string command; };
    std::vector<ScriptEvent> script_;
    std::uint64_t script_frame_ = 0;
    struct ScriptHold { int vk = 0; std::uint64_t until = 0; };
    std::vector<ScriptHold> script_holds_;
    std::optional<std::array<float, 2>> script_pointer_;
    struct ScriptDrag { bool right = false; float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f; std::uint64_t from = 0, to = 0; };
    std::vector<ScriptDrag> script_drags_;
    std::uint64_t script_release_left_ = 0, script_release_right_ = 0;
    bool script_double_ = false;
    void apply_script(ui::Input&);
    ui::Input in_;
    ui::Canvas canvas_;
    // the frame's layout (UI units)
    float w_ = 1280.f;
    ui::Rect top_, inspector_, timeline_, transport_, ruler_, lanes_, headers_, viewport_;
    struct Lane { ui::Rect r; int kind; int fx_lane; }; // kind: 0 camera, 1 shake, 2 speed, 3 look, 4 fx
    std::vector<Lane> lane_rects_;
    bool pointer_over_ui_ = false;
};

} // namespace skate3::replay::studio
