// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== the reworked Replay Editor: what it does each frame and its edits (studio_screen.hpp). The panels and the
// timeline are drawn in studio_view.cpp. HOST (Community Edition), research/REPLAY_STUDIO.md.
#include "skate3/replay/studio/studio_screen.hpp"

#include "skate3/io/long_path.hpp"
#include "skate3/replay/studio/bundle.hpp"
#include "theme.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <ctime>
#include <iostream>
#include <sstream>
#include <utility>

#ifndef VK_SPACE // the virtual-key codes the editor reads (winuser.h), without windows.h in this file
#define VK_BACK 0x08
#define VK_TAB 0x09
#define VK_RETURN 0x0D
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_END 0x23
#define VK_HOME 0x24
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_DELETE 0x2E
#define VK_OEM_PLUS 0xBB
#define VK_OEM_MINUS 0xBD
#define VK_OEM_2 0xBF
#define VK_OEM_4 0xDB
#define VK_OEM_6 0xDD
#endif

namespace skate3::replay::studio {

namespace {
// XInput button bits
constexpr std::uint16_t kDpadUp = 0x0001, kDpadDown = 0x0002, kDpadLeft = 0x0004, kDpadRight = 0x0008, kStart = 0x0010, kBack = 0x0020,
                        kLb = 0x0100, kRb = 0x0200, kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000;
constexpr double kFrame = 1.0 / 60.0;
float stick(std::int16_t v) {
    const float f = std::clamp(static_cast<float>(v) / 32767.f, -1.f, 1.f);
    const float dead = .24f;
    if (std::abs(f) < dead) return 0.f;
    return (f - std::copysign(dead, f)) / (1.f - dead);
}
} // namespace

StudioScreen::StudioScreen() {
    packs_.push_back(builtin_fx_pack());
    live_.mode = CamMode::free;
    mode_ = CamMode::free;
}

void StudioScreen::set_script(std::string script) {
    script_.clear();
    std::istringstream in(script);
    std::string item;
    while (std::getline(in, item, ';')) {
        const auto colon = item.find(':');
        if (colon == std::string::npos) continue;
        try { script_.push_back({std::stoull(item.substr(0, colon)), item.substr(colon + 1)}); } catch (const std::exception&) {}
    }
}

namespace {
int vk_of(std::string name) {
    for (auto& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (name.size() == 1 && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= '0' && name[0] <= '9'))) return name[0];
    static const std::pair<const char*, int> names[] = {{"SPACE", VK_SPACE}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}, {"UP", VK_UP}, {"DOWN", VK_DOWN},
                                                        {"HOME", VK_HOME}, {"END", VK_END}, {"DELETE", VK_DELETE}, {"ESC", VK_ESCAPE},
                                                        {"ENTER", VK_RETURN}, {"TAB", VK_TAB}, {"BACK", VK_BACK}, {"MINUS", VK_OEM_MINUS},
                                                        {"PLUS", VK_OEM_PLUS}, {"[", VK_OEM_4}, {"]", VK_OEM_6}};
    for (const auto& [n, vk] : names) if (name == n) return vk;
    return 0;
}
std::vector<float> numbers(const std::string& s) {
    std::vector<float> out;
    std::istringstream in(s);
    std::string part;
    while (std::getline(in, part, ',')) try { out.push_back(std::stof(part)); } catch (const std::exception&) { out.push_back(0.f); }
    return out;
}
} // namespace

void StudioScreen::apply_script(ui::Input& in) {
    ++script_frame_;
    const auto f = script_frame_;
    const auto press = [&](int vk) { if (vk > 0 && vk < 256) { in.down[static_cast<std::size_t>(vk)] = true; in.pressed[static_cast<std::size_t>(vk)] = true; } };
    for (const auto& e : script_) {
        if (e.frame != f) continue;
        std::cout << "STUDIO_INPUT " << f << ' ' << e.command << '\n';
        const auto eq = e.command.find('=');
        const std::string what = e.command.substr(0, eq), arg = eq == std::string::npos ? std::string() : e.command.substr(eq + 1);
        if (what == "key") {
            std::string rest = arg;
            for (std::size_t plus; (plus = rest.find('+')) != std::string::npos; rest = rest.substr(plus + 1)) {
                const auto mod = rest.substr(0, plus);
                if (mod == "CTRL" || mod == "ctrl") { in.ctrl = true; in.down[0x11] = true; }
                if (mod == "SHIFT" || mod == "shift") { in.shift = true; in.down[0x10] = true; }
                if (mod == "ALT" || mod == "alt") { in.alt = true; in.down[0x12] = true; }
            }
            press(vk_of(rest));
        } else if (what == "hold") {
            const auto slash = arg.find('/');
            const int vk = vk_of(arg.substr(0, slash));
            const auto n = slash == std::string::npos ? 1ull : std::stoull(arg.substr(slash + 1));
            press(vk);
            script_holds_.push_back({vk, f + n});
        } else if (what == "move") {
            const auto v = numbers(arg);
            if (v.size() >= 2) script_pointer_ = std::array<float, 2>{v[0], v[1]};
        } else if (what == "click" || what == "dclick" || what == "rclick") {
            const auto v = numbers(arg);
            if (v.size() >= 2) script_pointer_ = std::array<float, 2>{v[0], v[1]};
            if (what == "rclick") { in.right = in.right_pressed = true; script_release_right_ = f + 1; }
            else { in.left = in.left_pressed = true; script_release_left_ = f + 1; script_double_ = what == "dclick"; }
        } else if (what == "drag" || what == "look") {
            const auto v = numbers(arg);
            ScriptDrag d;
            d.right = what == "look";
            if (d.right && v.size() >= 3) { d.x0 = v[0]; d.y0 = v[1]; d.to = f + static_cast<std::uint64_t>(std::max(1.f, v[2])); }
            else if (!d.right && v.size() >= 5) { d.x0 = v[0]; d.y0 = v[1]; d.x1 = v[2]; d.y1 = v[3]; d.to = f + static_cast<std::uint64_t>(std::max(1.f, v[4])); }
            else continue;
            d.from = f;
            script_drags_.push_back(d);
        } else if (what == "wheel") {
            in.wheel += numbers(arg).empty() ? 0.f : numbers(arg)[0];
        }
    }
    for (auto it = script_holds_.begin(); it != script_holds_.end();) {
        if (f >= it->until) { it = script_holds_.erase(it); continue; }
        if (it->vk > 0 && it->vk < 256) in.down[static_cast<std::size_t>(it->vk)] = true;
        ++it;
    }
    for (auto it = script_drags_.begin(); it != script_drags_.end();) {
        auto& d = *it;
        const float u = static_cast<float>(f - d.from) / static_cast<float>(std::max<std::uint64_t>(d.to - d.from, 1));
        if (d.right) { // a right-drag over the middle of the picture: look_dx / dy each frame
            if (!script_pointer_) script_pointer_ = std::array<float, 2>{viewport_.x + viewport_.w * .5f, viewport_.y + viewport_.h * .5f};
            in.right = f < d.to;
            in.right_pressed = f == d.from;
            in.right_released = f == d.to;
            if (f < d.to) { in.look_dx += d.x0; in.look_dy += d.y0; }
        } else {
            script_pointer_ = std::array<float, 2>{d.x0 + (d.x1 - d.x0) * std::min(u, 1.f), d.y0 + (d.y1 - d.y0) * std::min(u, 1.f)};
            in.left = f < d.to;
            in.left_pressed = f == d.from;
            in.left_released = f == d.to;
        }
        if (f >= d.to) { it = script_drags_.erase(it); continue; }
        ++it;
    }
    if (script_release_left_ == f) { in.left = false; in.left_released = true; }
    if (script_release_right_ == f) { in.right = false; in.right_released = true; }
    if (script_pointer_) in.pointer = script_pointer_;
}

void StudioScreen::open() {
    open_ = true;
    script_frame_ = 0;
    script_holds_.clear();
    script_drags_.clear();
    script_pointer_.reset();
    popup_ = Popup::none;
    playing_ = false;
    drag_ = Drag::none;
    active_ = 0;
    looking_ = orbiting_ = panning_ = false;
    live_dirty_ = false;
    ui_hidden_ = false;
    reload_packs();
    message("Space plays, K keys the camera, right-drag looks, WASD flies, H lists every control", 7.0);
}

void StudioScreen::close() {
    open_ = false;
    playing_ = false;
    drag_ = Drag::none;
}

void StudioScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const {
    if (open_) canvas_.emit(v, b);
}

void StudioScreen::set_recording(std::uint64_t id, double seconds) {
    seconds = std::max(seconds, 0.0);
    if (id != recording_id_) {
        const bool edited = !project_.camera.empty() || !project_.look.empty() || !project_.fx.empty() || !project_.speed.empty() || !project_.shake.empty();
        if (edited) last_project_ = project_;
        project_ = Project{};
        if (pending_project_) { // an opened project's clip is the recording now: its edit
            project_ = std::move(*pending_project_);
            pending_project_.reset();
            message("Project opened: its ride and its edit", 6.0);
        }
        history_.clear();
        selected_.clear();
        recording_id_ = id;
        t_ = project_.in_point();
        view_start_ = 0.0;
        view_len_ = std::max(seconds, 1.0);
        fit_pending_ = true;
    }
    project_.length = seconds;
    t_ = std::clamp(t_, 0.0, seconds);
}

void StudioScreen::seek(double t) {
    t_ = std::clamp(t, 0.0, project_.length);
}

void StudioScreen::load_project(Project p) {
    edit();
    const double length = project_.length;
    project_ = std::move(p);
    project_.length = length;
    selected_.clear();
    live_dirty_ = false;
}

std::string StudioScreen::trace_line() const {
    std::ostringstream s;
    s << "STUDIO t " << t_ << " playing " << playing_ << " keys cam " << project_.camera.size() << " shake " << project_.shake.size() << " speed "
      << project_.speed.size() << " look " << project_.look.size() << " fx " << project_.fx.size() << " live " << live_dirty_ << " mode "
      << cam_mode_name(live_dirty_ ? live_.mode : mode_) << " eye " << camera_.eye.x << ',' << camera_.eye.y << ',' << camera_.eye.z << " fwd "
      << camera_.forward.x << ',' << camera_.forward.y << ',' << camera_.forward.z << " fov " << camera_.fov << " look grain " << look_.grain
      << " fisheye " << look_.fisheye << " letterbox " << look_.letterbox << " selected " << selected_.size() << " popup "
      << static_cast<int>(popup_) << " ui " << !ui_hidden_ << " exposure " << look_.exposure << " saturation " << look_.saturation
      << " lut " << (look_.lut.empty() ? "-" : look_.lut) << " overlay " << (look_.overlay.empty() ? "-" : look_.overlay) << " speed "
      << speed_at(project_, t_) << " in " << project_.in_point() << " out " << project_.out_point() << " view " << view_start_ << ','
      << view_len_ << " ripple " << rippled() << " roll " << camera_.roll << " pitch_key " << (live_dirty_ ? live_.pitch : 0.f);
    const auto who = subject(t_, 0.f);
    s << " hips " << who.hips.x << ',' << who.hips.y << ',' << who.hips.z << " heading " << who.heading;
    return s.str();
}

// ------------------------------------------------------------------ edits
void StudioScreen::edit() { history_.push(project_); }

void StudioScreen::message(std::string text, double seconds) {
    message_ = std::move(text);
    message_until_ = clock_ + seconds;
}

const FxPreset* StudioScreen::preset(std::string_view id) const {
    for (const auto& pack : packs_)
        for (const auto& p : pack.presets)
            if (p.id == id) return &p;
    return nullptr;
}

void StudioScreen::reload_packs() {
    pack_problems_.clear();
    packs_.clear();
    packs_.push_back(builtin_fx_pack());
    auto roots = links.fx_roots;
    roots.insert(roots.end(), extra_fx_roots_.begin(), extra_fx_roots_.end()); // a project's packs only where the game has none of that name
    for (auto& p : load_fx_packs(roots, &pack_problems_)) packs_.push_back(std::move(p));
    if (!pack_problems_.empty()) message("FX pack not loaded: " + pack_problems_.front(), 8.0);
}

const Key<CameraValue>* StudioScreen::single_camera_key() const {
    const Key<CameraValue>* found = nullptr;
    for (const auto id : selected_) {
        if (const auto* k = project_.camera.find(id)) {
            if (found) return nullptr;
            found = k;
        } else return nullptr; // something else selected too
    }
    return found;
}

void StudioScreen::key_camera(bool everything) {
    edit();
    CameraValue v = live_;
    v.mode = live_dirty_ ? live_.mode : mode_;
    auto* existing = project_.camera.key_near(t_, kFrame * .5);
    std::uint32_t id;
    if (existing) {
        v.cut = existing->value.cut;
        existing->value = v;
        id = existing->id;
    } else id = project_.camera.set(t_, v, project_.next_id);
    selected_ = {id};
    if (everything) {
        project_.shake.set(t_, evaluate_shake(project_.shake, t_), project_.next_id);
        project_.speed.set(t_, speed_at(project_, t_), project_.next_id);
        project_.look.set(t_, evaluate_look(project_.look, t_), project_.next_id);
    }
    live_dirty_ = false;
    message(std::string(everything ? "Keyed everything at " : "Camera key at ") + theme::clock(t_) + " (" + std::string(cam_mode_name(v.mode)) + ")");
}

void StudioScreen::delete_selection() {
    if (selected_.empty()) return;
    edit();
    std::size_t n = 0;
    for (const auto id : selected_) {
        n += project_.camera.remove(id) + project_.shake.remove(id) + project_.speed.remove(id) + project_.look.remove(id);
        const auto it = std::find_if(project_.fx.begin(), project_.fx.end(), [&](const FxClip& c) { return c.id == id; });
        if (it != project_.fx.end()) { project_.fx.erase(it); ++n; }
    }
    selected_.clear();
    live_dirty_ = false;
    message("Deleted " + std::to_string(n) + (n == 1 ? " item" : " items"));
}

void StudioScreen::copy_selection() {
    clipboard_ = {};
    double first = 1e30;
    for (const auto id : selected_) {
        const double t = key_time(id);
        if (t >= 0.0) first = std::min(first, t);
        if (const auto* c = project_.clip(id)) first = std::min(first, c->start);
    }
    if (first > 1e29) { message("Nothing selected to copy"); return; }
    const auto take = [&](const auto& track, auto& out) {
        for (const auto& k : track.keys) if (selected_.count(k.id)) { auto c = k; c.time -= first; out.keys.push_back(c); clipboard_.any = true; }
    };
    take(project_.camera, clipboard_.camera);
    take(project_.shake, clipboard_.shake);
    take(project_.speed, clipboard_.speed);
    take(project_.look, clipboard_.look);
    for (const auto& c : project_.fx)
        if (selected_.count(c.id)) { auto x = c; x.start -= first; x.end -= first; clipboard_.fx.push_back(x); clipboard_.any = true; }
    message("Copied " + std::to_string(selected_.size()) + " (Ctrl+V pastes at the playhead)");
}

void StudioScreen::paste() {
    if (!clipboard_.any) { message("Nothing copied yet (Ctrl+C)"); return; }
    edit();
    selected_.clear();
    const auto put = [&](const auto& from, auto& track) {
        for (auto k : from.keys) {
            const double t = std::clamp(t_ + k.time, 0.0, project_.length);
            const auto id = track.set(t, k.value, project_.next_id, k.ease);
            if (auto* placed = track.find(id)) placed->ease = k.ease;
            selected_.insert(id);
        }
    };
    put(clipboard_.camera, project_.camera);
    put(clipboard_.shake, project_.shake);
    put(clipboard_.speed, project_.speed);
    put(clipboard_.look, project_.look);
    for (auto c : clipboard_.fx) {
        c.id = project_.new_id();
        c.start += t_;
        c.end += t_;
        project_.fx.push_back(c);
        selected_.insert(c.id);
    }
    message("Pasted at " + theme::clock(t_));
}

void StudioScreen::select_all() {
    selected_.clear();
    for (const auto& [t, id] : all_keys()) selected_.insert(id);
    for (const auto& c : project_.fx) selected_.insert(c.id);
}

void StudioScreen::set_ease_of_selection(std::optional<Ease> ease, int step) {
    bool any = false;
    const auto apply = [&](auto& track) {
        for (auto& k : track.keys) {
            if (!selected_.count(k.id)) continue;
            if (!any) { edit(); any = true; }
            k.ease = ease ? *ease : static_cast<Ease>((static_cast<int>(k.ease) + step + 6) % 6);
        }
    };
    // the history push happens on the first changed key, before it changes
    apply(project_.camera);
    apply(project_.shake);
    apply(project_.speed);
    apply(project_.look);
    if (!any) { message("Select keys first (click a key; Shift+click for more)"); return; }
    for (const auto id : selected_) {
        for (const auto* k : {static_cast<const KeyBase*>(project_.camera.find(id)), static_cast<const KeyBase*>(project_.shake.find(id)),
                              static_cast<const KeyBase*>(project_.speed.find(id)), static_cast<const KeyBase*>(project_.look.find(id))})
            if (k) { message("Ease: " + std::string(ease_name(k->ease))); return; }
    }
}

void StudioScreen::toggle_cut_of_selection() {
    bool any = false, now = false;
    for (auto& k : project_.camera.keys) {
        if (!selected_.count(k.id)) continue;
        if (!any) { edit(); any = true; now = !k.value.cut; }
        k.value.cut = now;
    }
    if (!any) { message("Select a camera key to make it a cut"); return; }
    message(now ? "Cut: a new shot starts at the key" : "No cut: the camera moves into the key");
}

void StudioScreen::set_mode(CamMode m) {
    // the selected key when the playhead is on it (editing that key), else the camera being flown and the keys to come
    const auto* k = single_camera_key();
    if (k && std::abs(k->time - t_) > kFrame * .5) k = nullptr;
    if (k) {
        edit();
        auto* key = project_.camera.find(k->id);
        const auto pose = pose_of(place(key->value, subject(key->time, key->value.smoothing)));
        key->value = key_from_pose(pose, m, subject(key->time, key->value.smoothing), key->value);
        key->value.cut = k->value.cut;
        message("Key at " + theme::clock(key->time) + " is now a " + std::string(cam_mode_name(m)) + " camera");
    } else {
        const auto s = subject(t_, live_.smoothing);
        const auto pose = pose_of(place(live_, s));
        live_ = key_from_pose(pose, m, s, live_);
        if (live_dirty_) message(std::string(cam_mode_name(m)) + " camera (K keys it)");
        else message("New camera keys are " + std::string(cam_mode_name(m)) + " cameras");
    }
    mode_ = m;
}

void StudioScreen::apply_camera_preset(const CameraPreset& preset) {
    edit();
    const auto s = subject(t_, preset.camera.smoothing);
    CameraValue v = preset.camera;
    if (v.mode == CamMode::tripod || v.mode == CamMode::free) { // these keep where the camera is now
        const auto here = pose_of(place(live_, subject(t_, live_.smoothing)));
        CameraPose aimed = here;
        if (v.mode == CamMode::tripod) aimed.forward = normalized(s.hips + v.aim - here.eye);
        const float fov = v.fov;
        v = key_from_pose(aimed, v.mode, s, v);
        v.fov = fov;
    }
    v.cut = !project_.camera.empty(); // a preset starts a new shot when there are shots already
    auto* existing = project_.camera.key_near(t_, kFrame * .5);
    std::uint32_t id;
    if (existing) { existing->value = v; id = existing->id; }
    else id = project_.camera.set(t_, v, project_.next_id);
    selected_ = {id};
    mode_ = v.mode;
    if (preset.shake) project_.shake.set(t_, *preset.shake, project_.next_id);
    // a new shot ends the look the shot before brought along
    for (auto& c : project_.fx)
        if (c.shot && c.start < t_ - kFrame && c.end > t_) c.end = t_;
    if (!preset.fx.empty()) {
        if (const auto* fx = this->preset(preset.fx)) {
            // the shot's look: from here to the next cut (or the end of the trim when there is none)
            double end = project_.out_point();
            for (const auto& k : project_.camera.keys) if (k.time > t_ + kFrame && k.value.cut) { end = k.time; break; }
            FxClip c;
            c.id = project_.new_id();
            c.preset = fx->id;
            c.start = t_;
            c.end = std::max(end, t_ + .25);
            c.shot = true;
            for (int lane = 0; lane < 2; ++lane) { // a lane free over the shot
                c.lane = lane;
                if (std::none_of(project_.fx.begin(), project_.fx.end(), [&](const FxClip& o) { return o.lane == lane && o.start < c.end && c.start < o.end; })) break;
            }
            project_.fx.push_back(c);
        }
    }
    live_dirty_ = false;
    message("Camera: " + preset.name + " keyed at " + theme::clock(t_));
}

void StudioScreen::add_fx_clip(const FxPreset& p) {
    edit();
    FxClip c;
    c.id = project_.new_id();
    c.preset = p.id;
    const double in = project_.in_point(), out = project_.out_point();
    c.start = std::clamp(t_, in, out);
    c.end = std::min(out, c.start + 3.0);
    if (c.end - c.start < .25) { c.start = std::max(in, c.end - 3.0); }
    // a free lane at that time
    for (int lane = 0; lane < 2; ++lane) {
        const bool clash = std::any_of(project_.fx.begin(), project_.fx.end(),
                                       [&](const FxClip& o) { return o.lane == lane && o.start < c.end && c.start < o.end; });
        c.lane = lane;
        if (!clash) break;
    }
    project_.fx.push_back(c);
    selected_ = {c.id};
    last_preset_ = p.id;
    message("Added " + p.name + " (" + theme::clock(c.start) + " to " + theme::clock(c.end) + "): drag its ends to fit, click it again for off");
}

// ---- the trim and FX clips by hand (user, 2026-11-30: "need to be able to trim a clip, also you cant disable a effect once youve
// turned it on"): the trim's ends from the playhead (I / O, the transport's buttons) or dragged on the ruler (always there); an FX
// clip's ends from the playhead ([ / ], the FX tab, its menu); FX clips switched off and on again (M, the FX tab's buttons, its menu)
// without losing them.
void StudioScreen::set_trim_point(bool out, bool clear) {
    if (out && !clear && t_ < project_.length && t_ < project_.in_point() + .1) {
        message("The out point has to come after the in point (" + theme::clock(project_.in_point()) + ")");
        return;
    }
    edit();
    if (clear) fit_pending_ = true; // the timeline grows back over the end let go
    if (!out) {
        if (clear || t_ <= 0.0) project_.in = 0.0;
        else {
            project_.in = std::min(t_, std::max(project_.length - .1, 0.0));
            if (project_.out > 0.0 && project_.out < project_.in + .1) project_.out = 0.0; // the out point was before it: the end again
        }
        message(project_.in > 0.0 ? "In point at " + theme::clock(project_.in) : "In point cleared (the start of the recording)");
    } else {
        project_.out = clear || t_ >= project_.length ? 0.0 : t_;
        message(project_.out > 0.0 ? "Out point at " + theme::clock(project_.out) : "Out point cleared (the end of the recording)");
    }
}

void StudioScreen::trim_to_playhead(bool end) {
    std::vector<std::uint32_t> ids;
    for (const auto& c : project_.fx) if (selected_.count(c.id)) ids.push_back(c.id);
    if (ids.empty()) { set_trim_point(end, false); return; } // no FX clip selected: the edit's trim
    const auto fits = [&](const FxClip& c) { return end ? t_ > c.start + .1 : t_ < c.end - .1; };
    if (std::none_of(ids.begin(), ids.end(), [&](std::uint32_t id) { return fits(*project_.clip(id)); })) {
        message(end ? "The playhead is before the clip's start" : "The playhead is after the clip's end");
        return;
    }
    edit();
    for (const auto id : ids) {
        auto& c = *project_.clip(id);
        if (!fits(c)) continue;
        (end ? c.end : c.start) = std::clamp(t_, 0.0, project_.length);
        c.fade_in = std::min(c.fade_in, static_cast<float>(c.end - c.start));
        c.fade_out = std::min(c.fade_out, static_cast<float>(c.end - c.start));
    }
    message(std::string(ids.size() == 1 ? "The clip's" : "The clips'") + (end ? " end" : " start") + " at " + theme::clock(t_));
}

void StudioScreen::switch_fx(std::vector<std::uint32_t> ids) {
    if (ids.empty()) for (const auto& c : project_.fx) if (selected_.count(c.id)) ids.push_back(c.id);
    if (ids.empty()) for (const auto& c : project_.fx) if (t_ >= c.start && t_ <= c.end) ids.push_back(c.id);
    if (ids.empty()) { message("No FX clip is selected or at the playhead"); return; }
    const bool any_on = std::any_of(ids.begin(), ids.end(), [&](std::uint32_t id) { const auto* c = project_.clip(id); return c && c->enabled; });
    edit();
    for (const auto id : ids) if (auto* c = project_.clip(id)) c->enabled = !any_on; // any on: all off, else all on
    std::string what = std::to_string(ids.size()) + " FX clips";
    if (ids.size() == 1) {
        if (const auto* c = project_.clip(ids.front())) {
            const auto* p = preset(c->preset);
            what = p ? p->name : c->preset;
        }
    }
    message(what + (any_on ? " off (its clip stays: M or On brings it back, Delete removes it)" : " on"));
}

bool StudioScreen::preset_on_here(std::string_view id) const {
    return std::any_of(project_.fx.begin(), project_.fx.end(), [&](const FxClip& c) { return c.enabled && c.preset == id && t_ >= c.start && t_ <= c.end; });
}

void StudioScreen::toggle_preset(const FxPreset& p) {
    std::vector<std::uint32_t> on, off;
    for (const auto& c : project_.fx)
        if (c.preset == p.id && t_ >= c.start && t_ <= c.end) (c.enabled ? on : off).push_back(c.id);
    last_preset_ = p.id;
    const auto& those = !on.empty() ? on : off;
    if (those.empty()) { add_fx_clip(p); return; } // not here yet: a clip of it
    switch_fx(those);                                // on here: off; switched off here: on again
    selected_ = std::set<std::uint32_t>(those.begin(), those.end());
}

// ------------------------------------------------------------------ Export Video
std::optional<ExportSettings> StudioScreen::take_export_start() { return std::exchange(export_start_, std::nullopt); }

void StudioScreen::begin_export() {
    if (project_.out_point() - project_.in_point() < .1) { message("The trim is too short to export"); return; }
    std::error_code ec;
    if (!links.videos_dir.empty()) skate3::io::create_directories(links.videos_dir, ec);
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &now);
    char name[64];
    std::strftime(name, sizeof name, "replay-%Y-%m-%d_%H-%M-%S.mp4", &local);
    export_settings_.file = (links.videos_dir.empty() ? std::filesystem::path("videos") : links.videos_dir) / name;
    export_start_ = export_settings_;
    exporting_ = true;
    export_complete_ = export_cancel_ = false;
    export_t_ = project_.in_point();
    t_ = export_t_; // this frame is the video's first (its capture starts with it)
    export_frames_ = 1;
    playing_ = false;
    live_dirty_ = false;
    popup_ = Popup::exporting;
    std::cout << "STUDIO export " << export_settings_.file.string() << " at " << export_settings_.fps << " fps, " << theme::clock(project_.in_point())
              << " to " << theme::clock(project_.out_point()) << '\n';
}

void StudioScreen::export_done(std::string text) {
    exporting_ = false;
    export_complete_ = export_cancel_ = false;
    if (popup_ == Popup::exporting) popup_ = Popup::none;
    message(std::move(text), 8.0);
}

// ------------------------------------------------------------------ files
void StudioScreen::save_edit() {
    if (links.edits_dir.empty()) { message("No folder to save edits in"); return; }
    std::error_code ec;
    skate3::io::create_directories(links.edits_dir, ec);
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &now);
    char name[64];
    std::strftime(name, sizeof name, "edit-%Y-%m-%d_%H-%M-%S.json", &local);
    const auto file = links.edits_dir / name;
    skate3::io::ofstream out(file, std::ios::binary);
    out << json::write(project_json(project_));
    if (!out) { message("Could not save " + file.filename().string()); return; }
    message("Saved " + file.filename().string());
}

void StudioScreen::save_project() {
    if (!links.save_project) { save_edit(); return; }
    std::filesystem::path file;
    const auto problem = write_project(&file);
    if (problem.empty()) message("Saved " + file.filename().string() + " (the ride and the edit)", 6.0);
    else message("Project not saved: " + problem, 8.0);
}

std::string StudioScreen::write_project(std::filesystem::path* written) {
    if (!links.save_project) return "this game cannot save replays";
    if (links.edits_dir.empty()) return "there is no folder to save replays in";
    std::error_code ec;
    skate3::io::create_directories(links.edits_dir, ec);
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &now);
    char name[64], when[32];
    std::strftime(name, sizeof name, "replay-%Y-%m-%d_%H-%M-%S", &local);
    std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &local);
    Bundle b;
    b.manifest = json::Value::object();
    b.manifest.set("format", "skate3-replay-project");
    b.manifest.set("version", 1);
    b.manifest.set("name", std::string(name));
    b.manifest.set("created", std::string(when));
    b.manifest.set("seconds", project_.length);
    b.manifest.set("edit", project_json(project_));
    // the FX packs the edit uses (not the game's own): their info.json and the files their presets name, so it opens anywhere
    std::set<std::string> used;
    const auto pack_of = [](const std::string& ref) { return ref.substr(0, ref.find('/')); };
    for (const auto& c : project_.fx) used.insert(pack_of(c.preset));
    for (const auto& k : project_.look.keys) { if (!k.value.lut.empty()) used.insert(pack_of(k.value.lut)); if (!k.value.overlay.empty()) used.insert(pack_of(k.value.overlay)); }
    auto& packs = b.manifest.set("packs", json::Value::array());
    const auto read_bytes = [](const std::filesystem::path& f) -> std::optional<std::vector<std::uint8_t>> {
        skate3::io::ifstream in(f, std::ios::binary);
        if (!in) return std::nullopt;
        std::ostringstream s;
        s << in.rdbuf();
        const auto text = s.str();
        return std::vector<std::uint8_t>(text.begin(), text.end());
    };
    for (const auto& id : used) {
        if (id == "builtin") continue;
        const auto it = std::find_if(packs_.begin(), packs_.end(), [&](const FxPack& p) { return p.id == id; });
        if (it == packs_.end() || it->folder.empty()) continue; // (a pack this game does not have: the project keeps what it had)
        const auto info = read_bytes(it->folder / "info.json");
        if (!info) continue;
        packs.push(id);
        b.files.emplace_back("fx/" + id + "/info.json", *info);
        std::set<std::string> refs;
        for (const auto& p : it->presets) { if (!p.lut.empty()) refs.insert(p.lut); if (!p.overlay.empty()) refs.insert(p.overlay); }
        for (const auto& ref : refs) {
            const auto file = pack_file(packs_, ref);
            const auto rel = ref.substr(ref.find('/') + 1);
            if (!file || !safe_bundle_name("fx/" + id + "/" + rel)) continue;
            const bool in_mod = file->parent_path().lexically_normal().string().find((it->folder / "mod").lexically_normal().string()) == 0;
            if (const auto bytes = read_bytes(*file)) b.files.emplace_back("fx/" + id + "/" + (in_mod ? "mod/" : "") + rel, *bytes);
        }
    }
    // the edit's own sky (the Graphics tab): the panorama goes in too (up to 512 MB), so the project opens with it anywhere
    if (project_.graphics.overhaul == OverhaulMode::on && !project_.graphics.settings.sky.empty()) {
        const auto& text = project_.graphics.settings.sky;
        const std::filesystem::path sky(std::u8string(text.begin(), text.end()));
        const auto leaf = sky.filename().u8string();
        const std::string entry = "sky/" + std::string(leaf.begin(), leaf.end());
        std::error_code size_error;
        const auto size = skate3::io::file_size(sky, size_error);
        if (!size_error && size <= (512ull << 20) && safe_bundle_name(entry))
            if (const auto bytes = read_bytes(sky)) { b.files.emplace_back(entry, *bytes); b.manifest.set("sky", entry); }
    }
    // the normal editor's take (its cameras, trim, slow motion): opening the project gives it back
    if (links.normal_take)
        if (const auto take = links.normal_take(); !take.empty()) {
            b.files.emplace_back("take.txt", std::vector<std::uint8_t>(take.begin(), take.end()));
            b.manifest.set("take", "take.txt");
        }
    const auto file = links.edits_dir / (std::string(name) + kProjectSuffix);
    const auto problem = links.save_project(file, std::move(b));
    if (problem.empty() && written) *written = file;
    return problem;
}

void StudioScreen::open_project(const std::filesystem::path& file) {
    if (const auto problem = open_project_file(file); !problem.empty()) message(problem, 8.0);
}

std::string StudioScreen::open_project_file(const std::filesystem::path& file) {
    try {
        const auto b = read_bundle(file);
        if (b.manifest.string("format") != "skate3-replay-project") throw std::runtime_error("not a replay project");
        const auto* edit = b.manifest.get("edit");
        if (!edit) throw std::runtime_error("it has no edit");
        auto p = project_from_json(*edit);
        // what it carries goes beside the projects: <edits>/.open/<name>/ (its packs: a pack this game has is used instead)
        const auto dir = links.edits_dir / ".open" / file.stem();
        std::error_code ec;
        skate3::io::remove_all(dir, ec);
        for (const auto& [name, bytes] : b.files) {
            const auto out = dir / std::filesystem::path(name).make_preferred();
            skate3::io::create_directories(out.parent_path(), ec);
            skate3::io::ofstream o(out, std::ios::binary);
            o.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        if (std::find(extra_fx_roots_.begin(), extra_fx_roots_.end(), dir / "fx") == extra_fx_roots_.end()) extra_fx_roots_.push_back(dir / "fx");
        if (const auto sky = b.manifest.string("sky"); !sky.empty() && b.file(sky)) { // the sky it carries (the Graphics tab), as unpacked
            const auto unpacked = (dir / std::filesystem::path(std::u8string(sky.begin(), sky.end())).make_preferred()).u8string();
            p.graphics.settings.sky.assign(unpacked.begin(), unpacked.end());
        }
        reload_packs();
        if (b.file("clip.s3demo") && links.open_demo) {
            const auto problem = links.open_demo(dir / "clip.s3demo");
            if (!problem.empty()) return problem;
            pending_project_ = std::move(p);
            if (const auto* take = b.file("take.txt"); take && links.open_take) links.open_take(std::string(take->begin(), take->end()));
            message("Opening " + file.filename().string() + "...", 4.0);
        } else {
            load_project(std::move(p));
            message(file.filename().string() + " has no ride in it: its edit is on this recording", 6.0);
        }
        return {};
    } catch (const std::exception& e) {
        return file.filename().string() + ": " + e.what();
    }
}

void StudioScreen::render_video() {
    if (!links.render_video) { popup_ = Popup::export_settings; message("Render Video needs the game's demo renderer: Quick Export instead"); return; }
    const auto problem = links.render_video(json::write(project_json(project_)), extra_fx_roots_);
    if (!problem.empty()) message(problem, 8.0);
}

void StudioScreen::open_load_list() {
    load_list_.clear();
    std::error_code ec;
    if (!links.edits_dir.empty() && skate3::io::is_directory(links.edits_dir, ec))
        for (skate3::io::directory_iterator it(links.edits_dir, ec), end; !ec && it != end; it.increment(ec))
            if (it->path().extension() == ".json" || it->path().extension() == kProjectSuffix) load_list_.push_back(it->path());
    std::sort(load_list_.begin(), load_list_.end(), [](const auto& a, const auto& b) { return a.filename() > b.filename(); });
    if (load_list_.size() > 40) load_list_.resize(40);
    popup_ = Popup::load;
    scroll_[3] = 0.f;
}

void StudioScreen::load_edit(const std::filesystem::path& file) {
    try {
        skate3::io::ifstream in(file, std::ios::binary);
        if (!in) throw std::runtime_error("cannot open it");
        std::ostringstream text;
        text << in.rdbuf();
        load_project(project_from_json(json::parse(text.str())));
        message("Loaded " + file.filename().string());
    } catch (const std::exception& e) {
        message(file.filename().string() + ": " + e.what(), 6.0);
    }
}

// ------------------------------------------------------------------ the frame
void StudioScreen::frame(const ui::Input& input, const PadState& pad, double seconds) {
    clock_ += seconds;
    dt_ = seconds;
    in_ = input;
    wheel_used_ = false;
    if (!script_.empty() && open_) apply_script(in_);
    if (covered_) in_ = ui::Input{};
    if (in_.left_pressed && in_.pointer) { // a second click within 0.35 s and 6 units: a double click
        const float dx = in_.x() - last_click_x_, dy = in_.y() - last_click_y_;
        in_.double_click = clock_ - last_click_time_ < .35 && dx * dx + dy * dy < 36.f;
        last_click_time_ = in_.double_click ? -1.0 : clock_;
        last_click_x_ = in_.x();
        last_click_y_ = in_.y();
    }
    if (std::exchange(script_double_, false)) in_.double_click = true;
    if (!open_) return;
    if (links.host_message) if (auto m = links.host_message(); !m.empty()) message(std::move(m), 6.0);
    if (exporting_) { // the trim at a fixed frame rate, whatever this frame took to draw; Esc cancels
        if (export_frames_ > 0 && !export_complete_) {
            export_t_ = advance(project_, export_t_, 1.0 / std::max(export_settings_.fps, 1));
            if (export_t_ > project_.out_point() + 1e-6) export_complete_ = true;
        }
        if (!export_complete_) { t_ = export_t_; ++export_frames_; }
        if (in_.hit(VK_ESCAPE) || (pad.buttons & kB)) export_cancel_ = true;
        in_ = ui::Input{}; // no other input while exporting
    }
    const auto stage = assets::apt_screen();
    w_ = stage.height ? 720.f * static_cast<float>(stage.width) / static_cast<float>(stage.height) : 1280.f;
    layout();
    if (!covered_) {
        handle_keys(in_, seconds);
        handle_pad(pad, seconds);
    }

    // the panels: drawn and clicked in one pass (popups on top take the input first)
    canvas_.begin(w_, font);
    { // flying the camera (a viewport drag or the fly keys): the panels fade to see the whole frame, then come back
        const bool fly_keys = !in_.ctrl && (in_.key('W') || in_.key('A') || in_.key('S') || in_.key('D') || in_.key('Q') || in_.key('E'));
        const bool flying = popup_ == Popup::none && (looking_ || panning_ || orbiting_ || (fly_keys && live_dirty_));
        const float target = flying ? .12f : 1.f;
        panel_opacity_ += (target - panel_opacity_) * std::min(1.f, static_cast<float>(seconds) * (flying ? 10.f : 6.f));
    }
    if (!covered_) {
        if (!ui_hidden_) draw_camera_path();
        canvas_.set_opacity(panel_opacity_);
        if (!ui_hidden_) {
            draw_timeline();
            draw_inspector();
            draw_top_bar();
        } else draw_hidden_hint();
        canvas_.set_opacity(1.f);
        draw_popup();
    }

    // playback (the speed track sets the rate), the live camera, this frame's camera and look
    if (playing_ && !exporting_) {
        double nt = advance(project_, t_, seconds);
        const double a = project_.in_point(), b = project_.out_point();
        if (nt >= b) {
            if (loop_) nt = a;
            else { nt = b; playing_ = false; }
        }
        if (nt < a) nt = a;
        t_ = nt;
    }
    if (!exporting_) pilot(in_, pad, seconds);
    sync_live();
    const SubjectSource source = [this](double t, float smoothing) { return subject(t, smoothing); };
    const PresetLookup lookup = [this](std::string_view id) { return preset(id); };
    const Frame f = evaluate(project_, t_, source, lookup);
    if (live_dirty_) {
        camera_ = apply_shake(pose_of(place(live_, subject(t_, live_.smoothing))), evaluate_shake(project_.shake, t_), t_);
        avoid_walls_ = live_.avoid_walls;
    } else {
        camera_ = f.camera;
        const int i = project_.camera.segment(t_);
        avoid_walls_ = project_.camera.empty() ? false : project_.camera.keys[static_cast<std::size_t>(std::max(i, 0))].value.avoid_walls;
    }
    look_ = f.look;
    pad_prev_ = pad;
}

void StudioScreen::sync_live() {
    if (live_dirty_) return;
    if (const auto* k = project_.camera.key_near(t_, kFrame * .5)) { // on a key: the key itself
        live_ = k->value;
        return;
    }
    const SubjectSource source = [this](double t, float smoothing) { return subject(t, smoothing); };
    const auto pose = evaluate_camera(project_.camera, t_, source);
    CameraValue like = live_;
    like.cut = false;
    live_ = key_from_pose(pose, mode_, subject(t_, like.smoothing), like);
    if (project_.camera.empty() && mode_ == CamMode::free) live_.fov = pose.fov;
}

void StudioScreen::handle_keys(const ui::Input& in, double seconds) {
    if (popup_ != Popup::none) {
        if (popup_ == Popup::exporting) return;
        if (in.hit(VK_ESCAPE)) popup_ = Popup::none;
        if (popup_ == Popup::exit && in.hit(VK_RETURN)) { popup_ = Popup::none; if (links.exit) links.exit(); }
        if (popup_ == Popup::export_settings && in.hit(VK_RETURN)) begin_export();
        return;
    }
    const bool ctrl = in.ctrl, shift = in.shift;
    const auto stop = [&] { playing_ = false; };
    // stepping (held: repeats after 0.35 s, 30 steps a second)
    const int dir = (in.key(VK_RIGHT) ? 1 : 0) - (in.key(VK_LEFT) ? 1 : 0);
    const auto step = [&](int d) {
        stop();
        if (ctrl) { // the previous / next key on any track
            const auto keys = all_keys();
            double best = d > 0 ? 1e30 : -1e30;
            for (const auto& [t, id] : keys) {
                if (d > 0 && t > t_ + 1e-4 && t < best) best = t;
                if (d < 0 && t < t_ - 1e-4 && t > best) best = t;
            }
            if (std::abs(best) < 1e29) t_ = best;
        } else t_ = std::clamp(t_ + d * (shift ? 1.0 : kFrame), first_shown(), last_shown());
    };
    if (in.hit(VK_RIGHT) || in.hit(VK_LEFT)) { step(in.hit(VK_RIGHT) ? 1 : -1); step_hold_ = 0.0; step_repeat_ = 0.0; }
    else if (dir != 0) {
        step_hold_ += seconds;
        if (step_hold_ > .35) {
            step_repeat_ += seconds;
            while (step_repeat_ >= 1.0 / 30.0) { step(dir); step_repeat_ -= 1.0 / 30.0; }
        }
    } else step_hold_ = step_repeat_ = 0.0;

    if (in.hit(VK_SPACE)) {
        if (!playing_ && t_ >= project_.out_point() - 1e-3) t_ = project_.in_point();
        playing_ = !playing_;
        if (playing_) live_dirty_ = false; // play shows the edit
    }
    if (in.hit(VK_HOME)) { stop(); t_ = shift ? 0.0 : project_.in_point(); }
    if (in.hit(VK_END)) { stop(); t_ = shift ? project_.length : project_.out_point(); }
    if (in.hit('I') && !ctrl) set_trim_point(false, shift);
    if (in.hit('O') && !ctrl) set_trim_point(true, shift);
    if (in.hit(VK_OEM_4) && !ctrl) trim_to_playhead(false); // [
    if (in.hit(VK_OEM_6) && !ctrl) trim_to_playhead(true);  // ]
    if (in.hit('M') && !ctrl) switch_fx({});
    if (in.hit('K') && !ctrl) key_camera(shift);
    if (in.hit(VK_DELETE) || in.hit(VK_BACK)) delete_selection();
    if (ctrl && in.hit('Z')) {
        if (shift ? history_.redo(project_) : history_.undo(project_)) { message(shift ? "Redo" : "Undo"); live_dirty_ = false; }
        else message(shift ? "Nothing to redo" : "Nothing to undo");
    }
    if (ctrl && in.hit('Y')) {
        if (history_.redo(project_)) { message("Redo"); live_dirty_ = false; }
        else message("Nothing to redo");
    }
    if (ctrl && in.hit('C')) copy_selection();
    if (ctrl && in.hit('V')) paste();
    if (ctrl && in.hit('D')) { copy_selection(); paste(); }
    if (ctrl && in.hit('A')) select_all();
    if (ctrl && in.hit('S')) save_project();
    if (ctrl && in.hit('R')) render_video();
    if (ctrl && in.hit('E')) popup_ = Popup::export_settings;
    if (ctrl && in.hit('O')) open_load_list();
    if (ctrl && in.hit('N')) {
        edit();
        const double length = project_.length;
        project_ = Project{};
        project_.length = length;
        selected_.clear();
        live_dirty_ = false;
        message("New edit (Ctrl+Z brings the old one back)");
    }
    if (in.hit(VK_TAB)) ui_hidden_ = !ui_hidden_;
    if (in.hit('H') && !ctrl) popup_ = Popup::help;
    if (in.hit(VK_OEM_2) && shift) popup_ = Popup::help; // '?'
    if (!ctrl) for (int m = 0; m < 6; ++m) if (in.hit('1' + m)) set_mode(static_cast<CamMode>(m));
    if (in.hit('C') && !ctrl) toggle_cut_of_selection();
    if (in.hit('T') && !ctrl) set_ease_of_selection(std::nullopt, shift ? -1 : 1);
    if (in.hit('L') && !ctrl) { loop_ = !loop_; message(loop_ ? "Loop on" : "Loop off"); }
    if (in.hit('P') && !ctrl) {
        path_mode_ = (path_mode_ + 1) % 3;
        message(path_mode_ == 0 ? "Camera path: shown while you fly a camera" : path_mode_ == 1 ? "Camera path: always shown" : "Camera path: hidden");
    }
    if (in.hit('G') && !ctrl) { snap_on_ = !snap_on_; message(snap_on_ ? "Snapping on" : "Snapping off"); }
    if (in.hit('F') && !ctrl) { // frame the skater: the camera turns to them
        const auto s = subject(t_, live_.smoothing);
        auto pose = pose_of(place(live_, s));
        pose.forward = normalized(s.hips + live_.aim - pose.eye);
        live_ = key_from_pose(pose, live_.mode == CamMode::game ? CamMode::free : live_.mode, s, live_);
        live_dirty_ = true;
        message("Framed the skater (K keys it)");
    }
    if (in.hit(VK_OEM_MINUS)) zoom_at(t_, 1.5f);
    if (in.hit(VK_OEM_PLUS)) zoom_at(t_, 1.f / 1.5f);
    if (in.hit('0') && !shift) fit_view();
    if (in.hit('R') && !ctrl) {
        ripple_ = !ripple_;
        if (ripple_) fit_view();
        else { view_start_ = 0.0; view_len_ = std::max(project_.length, 1.0); }
        message(ripple_ ? "Ripple on: the timeline is the trimmed clip and shifts when you trim" : "Ripple off: the whole recording (the cut parts darkened)", 4.0);
    }
    if (in.hit(VK_ESCAPE)) {
        if (drag_ != Drag::none) drag_ = Drag::none;
        else if (live_dirty_) { live_dirty_ = false; message("Camera back on the edit"); }
        else if (!selected_.empty()) selected_.clear();
        else popup_ = Popup::exit;
    }
}

void StudioScreen::handle_pad(const PadState& pad, double seconds) {
    const auto pressed = [&](std::uint16_t bit) { return (pad.buttons & bit) && !(pad_prev_.buttons & bit); };
    if (popup_ != Popup::none) {
        if (popup_ == Popup::exporting) return;
        if (popup_ == Popup::export_settings && pressed(kA)) begin_export();
        if (pressed(kB)) popup_ = Popup::none;
        if (popup_ == Popup::exit && pressed(kA)) { popup_ = Popup::none; if (links.exit) links.exit(); }
        return;
    }
    if (pressed(kRb)) { playing_ = !playing_; if (playing_) live_dirty_ = false; }
    if (pressed(kA)) key_camera(false);
    if (pressed(kB)) {
        if (live_dirty_) { live_dirty_ = false; message("Camera back on the edit"); }
        else if (!selected_.empty()) selected_.clear();
        else popup_ = Popup::exit;
    }
    if (pressed(kBack)) popup_ = Popup::exit;
    if (pressed(kStart)) popup_ = Popup::help;
    if (pressed(kY)) ui_hidden_ = !ui_hidden_;
    if (pressed(kX)) set_mode(static_cast<CamMode>((static_cast<int>(live_dirty_ ? live_.mode : mode_) + 1) % 6));
    if (pressed(kDpadLeft) || pressed(kDpadRight)) { // previous / next key
        const int d = pressed(kDpadRight) ? 1 : -1;
        double best = d > 0 ? 1e30 : -1e30;
        for (const auto& [t, id] : all_keys()) {
            if (d > 0 && t > t_ + 1e-4 && t < best) best = t;
            if (d < 0 && t < t_ - 1e-4 && t > best) best = t;
        }
        if (std::abs(best) < 1e29) { t_ = best; playing_ = false; }
    }
    if (pad.buttons & (kDpadUp | kDpadDown)) { // the lens
        live_.fov = std::clamp(live_.fov * std::pow(.5f, ((pad.buttons & kDpadUp) ? 1.f : -1.f) * static_cast<float>(seconds)), kFovMin, kFovMax);
        live_dirty_ = true;
    }
    // triggers scrub (LB held: slower)
    const float rate = (static_cast<float>(pad.right_trigger) - static_cast<float>(pad.left_trigger)) / 255.f;
    if (std::abs(rate) > .08f) {
        playing_ = false;
        t_ = std::clamp(t_ + rate * seconds * ((pad.buttons & kLb) ? .25 : 1.5), 0.0, project_.length);
    }
}

void StudioScreen::pilot(const ui::Input& in, const PadState& pad, double seconds) {
    const float dt = static_cast<float>(seconds);
    const bool over_view = in.pointer && (ui_hidden_ || !pointer_over_ui_) && popup_ == Popup::none;
    // viewport drags start over the picture and last until the button is let go
    if (in.right_pressed && over_view) looking_ = true;
    if (!in.right) looking_ = false;
    if (in.middle_pressed && over_view) panning_ = true;
    if (!in.middle) panning_ = false;
    if (in.left_pressed && over_view && in.alt) orbiting_ = true;
    if (!in.left) orbiting_ = false;
    if (popup_ != Popup::none) return;

    // what the player asks of the camera this frame
    float look_x = 0.f, look_y = 0.f; // radians
    if (looking_) { look_x += in.look_dx * .0035f; look_y += in.look_dy * .0035f; }
    look_x += stick(pad.rx) * 2.2f * dt;
    look_y -= stick(pad.ry) * 1.6f * dt;
    V3 move{}; // view axes: x right, y up, z forward (metres)
    if (!in.ctrl) {
        move.z += (in.key('W') ? 1.f : 0.f) - (in.key('S') ? 1.f : 0.f);
        move.x += (in.key('D') ? 1.f : 0.f) - (in.key('A') ? 1.f : 0.f);
        move.y += (in.key('E') ? 1.f : 0.f) - (in.key('Q') ? 1.f : 0.f);
    }
    move.x += stick(pad.lx);
    move.z += stick(pad.ly);
    if (pad.buttons & 0x0040) move.y -= 1.f; // left stick click: down
    if (pad.buttons & 0x0080) move.y += 1.f; // right stick click: up
    const float speed = fly_speed_ * (in.shift ? 4.f : 1.f) * (in.alt && !orbiting_ ? .25f : 1.f);
    move = move * (speed * dt);
    // middle-drag pans, Alt+left-drag circles the skater: the cursor's movement since the last frame
    float drag_dx = 0.f, drag_dy = 0.f;
    if ((panning_ || orbiting_) && in.pointer) {
        if (view_drag_started_) { drag_dx = in.x() - view_x_; drag_dy = in.y() - view_y_; }
        view_x_ = in.x();
        view_y_ = in.y();
        view_drag_started_ = true;
    } else view_drag_started_ = false;
    const float pan_x = panning_ ? drag_dx : 0.f, pan_y = panning_ ? drag_dy : 0.f;
    float orbit_x = orbiting_ ? drag_dx * .012f : 0.f, orbit_y = orbiting_ ? drag_dy * .012f : 0.f;
    float fov_scale = 1.f;
    float roll = 0.f;
    if (over_view && !looking_ && in.wheel != 0.f && !in.ctrl) fov_scale = std::pow(.9f, in.wheel);
    if (looking_ && in.wheel != 0.f) {
        fly_speed_ = std::clamp(fly_speed_ * std::pow(1.25f, in.wheel), .25f, 60.f);
        char b[48];
        std::snprintf(b, sizeof b, "Fly speed %.1f m/s", fly_speed_);
        message(b, 1.5);
    }
    if (!in.ctrl) roll = ((in.key('X') ? 1.f : 0.f) - (in.key('Z') ? 1.f : 0.f)) * .8f * dt;
    const bool asked = look_x != 0.f || look_y != 0.f || move.x != 0.f || move.y != 0.f || move.z != 0.f || pan_x != 0.f || pan_y != 0.f ||
                       orbit_x != 0.f || orbit_y != 0.f || fov_scale != 1.f || roll != 0.f;
    if (!asked) return;

    const Subject s = subject(t_, live_.smoothing);
    if (live_.mode == CamMode::game) { // the game's camera cannot be flown: it becomes a free camera where it is
        live_ = key_from_pose(pose_of(place(live_, s)), CamMode::free, s, live_);
        mode_ = CamMode::free;
        message("The game camera became a Free camera to fly it");
    }
    CameraPose pose = pose_of(place(live_, s));
    const V3 up{0.f, 1.f, 0.f};
    V3 fwd = normalized(pose.forward);
    V3 right = normalized(cross(fwd, up), {1.f, 0.f, 0.f});
    const V3 cam_up = cross(right, fwd);
    const V3 aim = s.hips + live_.aim;
    const bool aims_at_skater = live_.mode == CamMode::orbit || live_.mode == CamMode::tripod || (live_.mode == CamMode::follow && !in.ctrl);
    // right-drag: free / head look around; orbit / follow / tripod circle the skater (Ctrl+right-drag on a follow camera: look)
    if (look_x != 0.f || look_y != 0.f) {
        if (aims_at_skater && live_.mode != CamMode::tripod) { orbit_x += look_x; orbit_y += look_y; }
        else if (live_.mode == CamMode::tripod) { // a tripod's head turns: the aim point moves across the frame
            live_.aim = live_.aim + right * (look_x * pose.look_distance) - cam_up * (look_y * pose.look_distance);
        } else {
            const float yaw = yaw_of(fwd) - look_x, pitch = std::clamp(pitch_of(fwd) - look_y, -1.55f, 1.55f);
            pose.forward = direction(yaw, pitch);
        }
    }
    if (orbit_x != 0.f || orbit_y != 0.f) { // circle the aim point, keep looking at it
        V3 v = pose.eye - aim;
        const float r = std::max(length(v), .3f);
        const float yaw = yaw_of(v) - orbit_x, pitch = std::clamp(pitch_of(v) + orbit_y, -1.45f, 1.45f);
        v = direction(yaw, pitch) * r;
        pose.eye = aim + v;
        pose.forward = normalized(aim - pose.eye);
        if (live_.mode == CamMode::orbit || live_.mode == CamMode::follow || live_.mode == CamMode::tripod) // its tilt / turn stays
            pose.forward = direction(yaw_of(pose.forward) + live_.yaw, std::clamp(pitch_of(pose.forward) + live_.pitch, -1.55f, 1.55f));
    }
    fwd = normalized(pose.forward);
    right = normalized(cross(fwd, up), {1.f, 0.f, 0.f});
    if (move.x != 0.f || move.y != 0.f || move.z != 0.f) {
        const V3 world = right * move.x + up * move.y + fwd * move.z;
        if (aims_at_skater && live_.mode != CamMode::tripod) { // closer / further and round: the offset from the aim point
            pose.eye = pose.eye + world;
            if (length(pose.eye - aim) < .4f) pose.eye = aim - fwd * .4f;
        } else pose.eye = pose.eye + world;
    }
    if (pan_x != 0.f || pan_y != 0.f) { // middle-drag: slide the camera (and what it aims at) across the view
        const float k = std::max(pose.look_distance, 1.f) * .0025f;
        const V3 d = right * (-pan_x * k) + cross(right, fwd) * (pan_y * k);
        pose.eye = pose.eye + d;
        if (live_.mode != CamMode::free && live_.mode != CamMode::head) live_.aim = live_.aim + d;
    }
    if (fov_scale != 1.f) pose.fov = std::clamp(pose.fov * fov_scale, kFovMin, kFovMax);
    pose.roll += roll;
    const auto mode = live_.mode;
    live_ = key_from_pose(pose, mode, subject(t_, live_.smoothing), live_);
    live_dirty_ = true;
}

// ------------------------------------------------------------------ keys across tracks
std::vector<std::pair<double, std::uint32_t>> StudioScreen::all_keys() const {
    std::vector<std::pair<double, std::uint32_t>> out;
    for (const auto& k : project_.camera.keys) out.emplace_back(k.time, k.id);
    for (const auto& k : project_.shake.keys) out.emplace_back(k.time, k.id);
    for (const auto& k : project_.speed.keys) out.emplace_back(k.time, k.id);
    for (const auto& k : project_.look.keys) out.emplace_back(k.time, k.id);
    return out;
}

double StudioScreen::key_time(std::uint32_t id) const {
    if (const auto* k = project_.camera.find(id)) return k->time;
    if (const auto* k = project_.shake.find(id)) return k->time;
    if (const auto* k = project_.speed.find(id)) return k->time;
    if (const auto* k = project_.look.find(id)) return k->time;
    return -1.0;
}

bool StudioScreen::move_key(std::uint32_t id, double t) {
    t = std::clamp(t, 0.0, project_.length);
    const auto put = [&](auto& track) {
        if (auto* k = track.find(id)) { k->time = t; track.sort(); return true; }
        return false;
    };
    return put(project_.camera) || put(project_.shake) || put(project_.speed) || put(project_.look);
}

} // namespace skate3::replay::studio
