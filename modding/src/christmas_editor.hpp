// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== christmas ==== The Decoration Editor (docs/MODDING.md "Christmas"): places Christmas trees and strings of hanging lights in the
// world, like the Graphics Overhaul's Lamp Editor (the same free camera, crosshair, toolbar panel and keys). Two modes:
//  - Christmas Trees: A (or a click on the world) stands a tree where the crosshair (or the mouse) points; LB picks its size.
//  - Hanging Lights: A (or a click) puts a pin there; from the second pin of a string on, a wire of lights hangs from the pin before,
//    with a natural catenary dip worked out when it is placed and never moved again. LB picks how far the next wire dips, X ends the
//    string (the next pin starts a new one), Back (C) changes the string's colours.
// Y undoes, the right stick click (Delete) removes the decoration the crosshair points at, RB switches the mode, B leaves.
// The Christmas mod (builtin_mods.cpp) owns the placements, saves each change and draws them (ModHost::show_decorations).
#include "skate3/modding/christmas.hpp"
#include "skate3/modding/mod_manager.hpp"
#include "skate3/assets/host_graphics.hpp"
#include "skate3/render/camera.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace skate3::modding {

class DecorationEditor {
public:
    enum class Mode { trees, lights };
    struct Sizes { float scale; const char* name; };
    static constexpr std::array<Sizes, 5> kTreeSizes{{{.5f, "Small"}, {1.f, "Medium"}, {1.5f, "Large"}, {2.2f, "Huge"}, {3.2f, "Giant"}}};
    static constexpr std::array<Sizes, 5> kSags{{{1.004f, "Tight"}, {1.01f, "Slight"}, {christmas::kDefaultSlack, "Natural"}, {1.04f, "Loose"}, {1.08f, "Deep"}}};
    static constexpr float kMaxSpan = 40.f; // a wire longer than this is a click on something far behind, not a span of lights

    bool is_open() const { return open_; }
    Mode mode() const { return mode_; }

    void open() {
        if (open_) return;
        open_ = true;
        was_flying_ = false;
        pointer_mode_ = false;
        current_.reset();
        undo_.clear();
        owns_camera_ = !assets::debug_camera_active();
        want_camera(true);
        assets::request_debug_camera_state(true);
    }
    void close() {
        if (!open_) return;
        open_ = false;
        if (owns_camera_) assets::request_debug_camera_state(false);
        owns_camera_ = false;
        want_camera(false);
        assets::set_lamp_editor_panel({});
        if (host_ && host_->glow_lines) host_->glow_lines({});
    }

    // One frame of the open editor over `world` (the decorations of the district the player is in). Returns true when it changed them.
    // `saving` is shown in the panel ("Saved", "Retrying save" ...). The editor closes itself on B, or when the free camera is closed.
    bool tick(const ModPad& pad, const ModPad& previous, const ModHost& host, christmas::World& world, const std::string& district,
              const std::string& saving) {
        host_ = &host;
        if (!open_) return false;
        if (!assets::debug_camera_active()) {
            if (was_flying_) close();
            else want_camera(true); // the camera opens on the next frame (main.cpp takes the request)
            return false;
        }
        was_flying_ = true;
        want_camera(true);
        pad_ = &pad;
        previous_ = &previous;
        const auto view = editor_view();
        if (!view) return false;
        const bool clicked = pad.pointer && pad.pointer_down && !previous.pointer_down;
        if (pad.pointer != previous.pointer || clicked) pointer_mode_ = pad.pointer.has_value();
        if (pad.buttons || std::abs(pad.look_x) > .24f || std::abs(pad.move_x) > .24f || std::abs(pad.move_y) > .24f) pointer_mode_ = false;
        if (current_ && *current_ >= world.strings.size()) current_.reset();

        bool changed = false;
        std::optional<Action> act;
        if (clicked) for (std::size_t i = 0; i < toolbar().size(); ++i) if (over(toolbar_rect(i))) { act = toolbar()[i]; break; }
        const bool click_world = clicked && !act;
        if (!act) {
            if (pressed(kB)) act = Action::exit;
            else if (pressed(kA) || click_world) act = Action::place;
            else if (pressed(kRightBumper)) act = Action::mode;
            else if (pressed(kLeftBumper)) act = Action::option;
            else if (pressed(kY)) act = Action::undo;
            else if (pressed(kRightStick)) act = Action::remove;
            else if (mode_ == Mode::lights && pressed(kX)) act = Action::end_string;
            else if (mode_ == Mode::lights && pressed(kBack)) act = Action::colours;
        }
        const auto aim = pointer_mode_ || click_world ? pointer_ray(*view) : view->forward;
        const auto target = placement_target(*view, aim);
        if (act) switch (*act) {
        case Action::exit:
            close();
            return false;
        case Action::mode:
            mode_ = mode_ == Mode::trees ? Mode::lights : Mode::trees;
            current_.reset();
            note_.clear();
            break;
        case Action::option:
            if (mode_ == Mode::trees) size_ = (size_ + 1) % kTreeSizes.size();
            else sag_ = (sag_ + 1) % kSags.size();
            break;
        case Action::colours:
            colours_ = static_cast<christmas::Colours>((static_cast<std::size_t>(colours_) + 1) % christmas::kColourNames.size());
            if (current_) { remember(world); world.strings[*current_].colours = colours_; changed = true; }
            break;
        case Action::end_string:
            current_.reset();
            note_ = "String ended";
            break;
        case Action::undo:
            if (!undo_.empty()) {
                world = std::move(undo_.back());
                undo_.pop_back();
                if (current_ && *current_ >= world.strings.size()) current_.reset();
                note_ = "Undone";
                changed = true;
            } else note_ = "Nothing to undo";
            break;
        case Action::remove:
            changed = remove_aimed(*view, aim, world);
            break;
        case Action::place:
            if (!target) { note_ = "Point at a surface first"; break; }
            if (mode_ == Mode::lights && current_ && !world.strings[*current_].pins.empty()) {
                const auto& last = world.strings[*current_].pins.back().at;
                const auto at = target->pin();
                const float dx = at.x - last[0], dy = at.y - last[1], dz = at.z - last[2];
                if (dx * dx + dy * dy + dz * dz > kMaxSpan * kMaxSpan) { note_ = "Too far from the last pin (40 m at most)"; break; }
            }
            remember(world);
            if (mode_ == Mode::trees) {
                // each tree a turn of its own (from where it stands), so a row of them does not look stamped
                const float yaw = std::fmod(std::abs(target->point.x * 37.1f + target->point.z * 11.7f), 360.f);
                world.trees.push_back({{target->point.x, target->point.y, target->point.z}, std::round(yaw), kTreeSizes[size_].scale});
                note_ = "Tree placed";
            } else {
                const auto at = target->pin();
                if (!current_) {
                    world.strings.push_back({colours_, {}});
                    current_ = world.strings.size() - 1;
                }
                world.strings[*current_].pins.push_back({{at.x, at.y, at.z}, kSags[sag_].scale});
                note_ = world.strings[*current_].pins.size() == 1 ? "First pin placed" : "Wire hung";
            }
            changed = true;
            break;
        }
        guides(*view, target, world);
        panel(*view, target, world, district, saving);
        return changed;
    }

private:
    enum class Action { place, mode, option, colours, end_string, undo, remove, exit };
    using Vec3 = skate3::Vec3;
    using Rect = assets::LampEditorRect;
    using Kind = assets::LampEditorWidgetKind;
    struct View { Vec3 origin, forward, right, up; float units_per_pixel; };
    struct Target {
        Vec3 point;
        std::optional<Vec3> normal;
        Vec3 pin() const { return normal ? render::operator+(point, render::operator*(*normal, .02f)) : point; }
    };
    static constexpr std::uint16_t kBack = 0x0020, kRightStick = 0x0080, kLeftBumper = 0x0100, kRightBumper = 0x0200, kA = 0x1000,
                                   kB = 0x2000, kX = 0x4000, kY = 0x8000;

    bool open_ = false, was_flying_ = false, owns_camera_ = false, pointer_mode_ = false;
    Mode mode_ = Mode::trees;
    std::size_t size_ = 1, sag_ = 2;
    christmas::Colours colours_ = christmas::Colours::multi;
    std::optional<std::size_t> current_; // the string the next pin joins
    std::vector<christmas::World> undo_;
    std::string note_;
    const ModPad* pad_ = nullptr;
    const ModPad* previous_ = nullptr;
    const ModHost* host_ = nullptr;

    bool pressed(std::uint16_t bit) const { return (pad_->buttons & bit) && !(previous_->buttons & bit); }
    void remember(const christmas::World& world) {
        undo_.push_back(world);
        if (undo_.size() > 64) undo_.erase(undo_.begin());
    }
    // the debug camera flies for a mod's editor whatever Control Settings > Debug Camera says (main.cpp: host_graphics().debug_camera)
    static void want_camera(bool on) {
        auto g = assets::host_graphics();
        if (g.debug_camera == on) return;
        g.debug_camera = on;
        assets::set_host_graphics(g);
    }

    std::optional<View> editor_view() const {
        const auto ray = host_->camera_view ? host_->camera_view() : std::nullopt;
        if (!ray) return std::nullopt;
        const auto [x, y, z, dx, dy, dz] = *ray;
        const auto forward = render::normalize({dx, dy, dz});
        if (const auto lens = host_->camera_lens ? host_->camera_lens() : std::nullopt; lens) {
            const auto [rx, ry, rz, ux, uy, uz, tan_half_fov] = *lens;
            return View{{x, y, z}, forward, {rx, ry, rz}, {ux, uy, uz}, tan_half_fov / 360.f};
        }
        const auto basis = std::abs(forward.y) < .98f ? Vec3{0, 1, 0} : Vec3{0, 0, 1};
        const auto right = render::normalize(render::cross(forward, basis));
        return View{{x, y, z}, forward, right, render::cross(right, forward), .57735f / 360.f};
    }
    Vec3 pointer_ray(const View& view) const {
        const auto& pointer = pad_->pointer;
        if (!pointer) return view.forward;
        using render::operator+;
        using render::operator*;
        return render::normalize(view.forward + view.right * (((*pointer)[0] - pad_->view_width / 2) * view.units_per_pixel)
                                 + view.up * ((360.f - (*pointer)[1]) * view.units_per_pixel));
    }
    std::optional<Target> placement_target(const View& view, Vec3 dir) const {
        if (!host_->raycast) return std::nullopt;
        const auto ray = host_->raycast({view.origin.x, view.origin.y, view.origin.z}, {dir.x, dir.y, dir.z}, 250.f);
        if (!ray) return std::nullopt;
        const Vec3 at{(*ray)[0], (*ray)[1], (*ray)[2]};
        const auto normal = render::normalize({(*ray)[3], (*ray)[4], (*ray)[5]});
        if (render::length(normal) < .5f) return Target{at, std::nullopt};
        return Target{at, render::dot(dir, normal) > 0.f ? render::operator*(normal, -1.f) : normal};
    }
    std::optional<std::array<float, 2>> project(const View& view, Vec3 at) const {
        const auto offset = render::operator-(at, view.origin);
        const float depth = render::dot(view.forward, offset);
        if (depth < .15f) return std::nullopt;
        const float px = depth * view.units_per_pixel;
        return std::array<float, 2>{pad_->view_width / 2 + render::dot(view.right, offset) / px, 360.f - render::dot(view.up, offset) / px};
    }

    // The decoration the aim points at (within about 3 degrees of a pin, or of a tree's trunk), removed.
    bool remove_aimed(const View& view, Vec3 dir, christmas::World& world) {
        float best = .055f * .055f;
        enum { none, tree, pin } kind = none;
        std::size_t a = 0, b = 0;
        const auto score = [&](Vec3 p) {
            const auto offset = render::operator-(p, view.origin);
            const float depth = render::dot(dir, offset);
            if (depth < .3f || depth > 250.f) return 1e9f;
            return render::dot(offset, offset) / (depth * depth) - 1.f;
        };
        for (std::size_t i = 0; i < world.trees.size(); ++i) {
            const auto& t = world.trees[i];
            for (const float h : {.15f, .5f, .85f}) { // along the tree's height
                const float s = score({t.at[0], t.at[1] + 2.9f * t.scale * h, t.at[2]});
                if (s < best) { best = s; kind = tree; a = i; }
            }
        }
        for (std::size_t i = 0; i < world.strings.size(); ++i)
            for (std::size_t k = 0; k < world.strings[i].pins.size(); ++k) {
                const auto& p = world.strings[i].pins[k].at;
                const float s = score({p[0], p[1], p[2]});
                if (s < best * .6f) { best = s; kind = pin; a = i; b = k; }
            }
        if (kind == none) { note_ = "Point at a tree or pin first"; return false; }
        remember(world);
        if (kind == tree) {
            world.trees.erase(world.trees.begin() + static_cast<std::ptrdiff_t>(a));
            note_ = "Tree removed";
        } else {
            auto& pins = world.strings[a].pins;
            pins.erase(pins.begin() + static_cast<std::ptrdiff_t>(b));
            if (pins.empty()) {
                world.strings.erase(world.strings.begin() + static_cast<std::ptrdiff_t>(a));
                if (current_ && *current_ == a) current_.reset();
                else if (current_ && *current_ > a) --*current_;
            }
            note_ = "Pin removed";
        }
        return true;
    }

    // The editor's guides in the world (glow lines, drawn only while it is open): every pin, the wire the next pin would hang, the tree
    // the next A would stand.
    void guides(const View& view, const std::optional<Target>& target, const christmas::World& world) const {
        if (!host_->glow_lines) return;
        std::vector<ModGlowLine> lines;
        const auto close_to = [&](const christmas::Point& p) {
            const float dx = p[0] - view.origin.x, dy = p[1] - view.origin.y, dz = p[2] - view.origin.z;
            return dx * dx + dy * dy + dz * dz < 120.f * 120.f;
        };
        for (std::size_t i = 0; i < world.strings.size() && lines.size() < 400; ++i)
            for (const auto& pin : world.strings[i].pins) {
                if (!close_to(pin.at)) continue;
                const bool building = current_ && *current_ == i;
                lines.push_back({{{pin.at[0], pin.at[1] - .06f, pin.at[2]}, {pin.at[0], pin.at[1] + .06f, pin.at[2]}},
                                 building ? std::array<float, 4>{1.f, .85f, .2f, 1.f} : std::array<float, 4>{.9f, .9f, .9f, 1.f}, .025f});
            }
        if (target) {
            if (mode_ == Mode::trees) {
                const float h = 2.9f * kTreeSizes[size_].scale;
                const auto& p = target->point;
                lines.push_back({{{p.x, p.y, p.z}, {p.x, p.y + h, p.z}}, {.3f, 1.f, .4f, 1.f}, .03f});
                const float r = .45f * kTreeSizes[size_].scale;
                lines.push_back({{{p.x - r, p.y + .03f, p.z}, {p.x + r, p.y + .03f, p.z}}, {.3f, 1.f, .4f, 1.f}, .02f});
                lines.push_back({{{p.x, p.y + .03f, p.z - r}, {p.x, p.y + .03f, p.z + r}}, {.3f, 1.f, .4f, 1.f}, .02f});
            } else {
                const auto at = target->pin();
                if (current_ && !world.strings[*current_].pins.empty()) {
                    const auto& from = world.strings[*current_].pins.back().at;
                    auto wire = christmas::catenary(from, {at.x, at.y, at.z}, kSags[sag_].scale, 48);
                    lines.push_back({std::move(wire), {1.f, .85f, .3f, 1.f}, .012f});
                }
                lines.push_back({{{at.x, at.y - .08f, at.z}, {at.x, at.y + .08f, at.z}}, {1.f, .85f, .2f, 1.f}, .03f});
            }
        }
        host_->glow_lines(std::move(lines));
    }

    std::vector<Action> toolbar() const {
        if (mode_ == Mode::trees) return {Action::place, Action::option, Action::undo, Action::remove, Action::mode, Action::exit};
        return {Action::place, Action::end_string, Action::option, Action::colours, Action::undo, Action::remove, Action::mode, Action::exit};
    }
    Rect toolbar_rect(std::size_t slot) const {
        constexpr float kButtonWidth = 139.f, kButtonStep = 147.f, kToolbarY = 651.f;
        const float step = std::min(kButtonStep, (pad_->view_width - 44.f) / static_cast<float>(toolbar().size()));
        return {26.f + step * static_cast<float>(slot), kToolbarY, step - (kButtonStep - kButtonWidth), 42.f};
    }
    bool over(Rect rect) const { return pad_->pointer && rect.contains((*pad_->pointer)[0], (*pad_->pointer)[1]); }

    void panel(const View& view, const std::optional<Target>& target, const christmas::World& world, const std::string& district,
               const std::string& saving) {
        assets::LampEditorPanel panel;
        panel.pointer = pad_->pointer.has_value() && pointer_mode_;
        panel.title = mode_ == Mode::trees ? "Decoration Editor: Christmas Trees" : "Decoration Editor: Hanging Lights";
        // one short line (the panel is 468 wide): what is here, what just happened, the save
        std::string detail;
        if (mode_ == Mode::trees)
            detail = std::to_string(world.trees.size()) + (world.trees.size() == 1 ? " tree in " : " trees in ") + district;
        else
            detail = current_ ? "String " + std::to_string(*current_ + 1) + ": " + std::to_string(world.strings[*current_].pins.size()) + " pins"
                              : std::to_string(world.strings.size()) + (world.strings.size() == 1 ? " string" : " strings") + ", the next pin starts one";
        if (!note_.empty()) detail += "  /  " + note_;
        if (!saving.empty()) detail += "  /  " + saving;
        panel.detail = std::move(detail);
        if (target) panel.marker = project(view, target->point);
        const auto button = [&](std::size_t slot, std::string label, const char* glyph) {
            const auto rect = toolbar_rect(slot);
            const bool hover = panel.pointer && over(rect);
            panel.widgets.push_back({rect, Kind::button, std::move(label), {}, glyph, {}, 0.f, hover, true});
        };
        const auto colour_title = std::string(christmas::kColourTitles[static_cast<std::size_t>(colours_)]);
        if (mode_ == Mode::trees) {
            button(0, "Place tree", "A");
            button(1, std::string("Size: ") + kTreeSizes[size_].name, "L_Bumper");
            button(2, "Undo", "Y");
            button(3, "Remove", "R3_Click");
            button(4, "Hanging lights", "RB");
            button(5, "Exit", "B");
        } else {
            button(0, "Place pin", "A");
            button(1, "End string", "X");
            button(2, std::string("Dip: ") + kSags[sag_].name, "L_Bumper");
            button(3, colour_title, "Back");
            button(4, "Undo", "Y");
            button(5, "Remove", "R3_Click");
            button(6, "Trees", "RB");
            button(7, "Exit", "B");
        }
        assets::set_lamp_editor_panel(std::move(panel));
    }
};

} // namespace skate3::modding
