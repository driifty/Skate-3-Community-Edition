#pragma once
#include "skate3/modding/mod_manager.hpp"
#include "skate3/assets/host_graphics.hpp"
#include "skate3/assets/memcard_save.hpp"
#include "skate3/io/long_path.hpp"
#include "skate3/render/host_glow_paint.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cctype>

namespace skate3::modding {

// A local emissive mask for each selected texture. The file contains no retail bytes.
class GlowPainter {
    using Rect = assets::LampEditorRect;
    using Kind = assets::LampEditorWidgetKind;
    using Layer = std::shared_ptr<const render::GlowMask>;
    struct Undo { std::string texture; Layer previous; };

    static constexpr std::array<char,8> magic{'S','3','G','L','O','W','2','\0'};
    static constexpr std::array<char,8> legacy_magic{'S','3','G','L','O','W','1','\0'};
    static_assert(std::endian::native == std::endian::little);
    static constexpr Rect panel_size{26.f,496.f,464.f,34.f}, panel_power{26.f,534.f,464.f,34.f};
    static constexpr Rect colour_button{498.f,496.f,108.f,34.f}, colour_preview{498.f,534.f,108.f,34.f};
    static constexpr Rect description{26.f,575.f,468.f,66.f};
    static constexpr std::array<Rect,4> toolbar{{
        {26.f,651.f,139.f,42.f},{173.f,651.f,139.f,42.f},{320.f,651.f,139.f,42.f},{467.f,651.f,139.f,42.f}
    }};
    static constexpr std::array<Rect,3> colour_sliders{{
        {42.f,154.f,336.f,44.f}, {42.f,215.f,336.f,44.f}, {42.f,276.f,336.f,44.f}
    }};
    static constexpr Rect colour_done{42.f,424.f,156.f,42.f};
    static constexpr std::array<std::array<float,3>,8> colours{{
        {0.f,0.f,1.f},{.55f,.90f,1.f},{.75f,.86f,1.f},{.90f,.84f,1.f},
        {0.f,.96f,1.f},{.075f,.94f,1.f},{.17f,.88f,1.f},{.34f,.91f,1.f}
    }};
    std::filesystem::path file_;
    render::GlowPaintLayers layers_;
    std::optional<Undo> undo_;
    std::shared_ptr<render::GlowMask> stroke_;
    std::optional<std::array<float,2>> last_uv_;
    std::string selected_, note_;
    float radius_ = 4.f, strength_ = .85f;
    std::array<float,3> hsv_ = colours[1];
    std::optional<std::size_t> colour_drag_;
    bool choosing_colour_ = false;
    bool erase_ = false, pointer_down_ = false, changed_ = false, failed_save_ = false;

    Layer prior() const {
        const auto found = layers_.find(selected_);
        return found == layers_.end() ? nullptr : found->second;
    }

    void save() {
        if (file_.empty()) return;
        std::vector<std::uint8_t> bytes(magic.begin(),magic.end());
        bytes.push_back(static_cast<std::uint8_t>(layers_.size()));
        bytes.reserve(bytes.size() + layers_.size()*(sizeof(render::GlowMask)+32));
        for (const auto& [name,mask] : layers_) {
            const auto size = static_cast<std::uint16_t>(name.size());
            bytes.push_back(static_cast<std::uint8_t>(size));
            bytes.push_back(static_cast<std::uint8_t>(size >> 8));
            bytes.insert(bytes.end(),name.begin(),name.end());
            const auto* first = reinterpret_cast<const std::uint8_t*>(mask->data());
            bytes.insert(bytes.end(),first,first+sizeof(render::GlowMask));
        }
        try { assets::write_file_atomic(file_,bytes); failed_save_ = false; }
        catch (const std::exception&) { failed_save_ = true; }
    }

    void finish_stroke() {
        if (stroke_ && changed_) {
            undo_ = Undo{selected_,prior()};
            if (std::any_of(stroke_->begin(),stroke_->end(),[](std::uint32_t v) { return v != 0; }))
                layers_[selected_] = stroke_;
            else
                layers_.erase(selected_);
            save();
            render::publish_glow_paint(layers_);
        }
        stroke_.reset();
        last_uv_.reset();
        changed_ = false;
    }

    void undo_stroke() {
        if (!undo_) return;
        if (undo_->previous) layers_[undo_->texture] = undo_->previous;
        else layers_.erase(undo_->texture);
        undo_.reset();
        save();
        render::publish_glow_paint(layers_);
    }

    bool over(const ModPad& pad, Rect rect) const {
        return pad.pointer && rect.contains((*pad.pointer)[0],(*pad.pointer)[1]);
    }

    std::array<float,3> colour() const { return assets::lamp_editor_rgb(hsv_[0],hsv_[1],hsv_[2]); }

    static Rect swatch_rect(std::size_t i) { return {42.f+static_cast<float>(i)*42.f,356.f,37.f,32.f}; }

    void draw_colour_picker(const ModPad& pad) const {
        assets::LampEditorPanel panel;
        panel.title = "Glow colour";
        panel.detail = "Choose a swatch or drag the sliders";
        panel.modal = panel.pointer = panel.paint_mode = true;
        panel.widgets.push_back({{334.f,70.f,44.f,29.f},Kind::swatch,{}, {}, {},colour(),0.f,true,true});
        constexpr std::array<const char*,3> names{"Hue","Saturation","Brightness"};
        for (std::size_t i = 0; i < colour_sliders.size(); ++i) {
            const auto r = colour_sliders[i];
            const auto value = std::to_string(static_cast<int>(std::lround(hsv_[i]*(i == 0 ? 360.f : 100.f)))) +
                (i == 0 ? " deg" : "%");
            panel.widgets.push_back({r,Kind::slider,names[i],value,{}, {},hsv_[i],
                                     over(pad,r) || colour_drag_ == i,true});
        }
        for (std::size_t i = 0; i < colours.size(); ++i) {
            const auto r = swatch_rect(i);
            const auto c = colours[i];
            panel.widgets.push_back({r,Kind::swatch,{}, {}, {},assets::lamp_editor_rgb(c[0],c[1],c[2]),
                                     0.f,over(pad,r) || hsv_ == c,true});
        }
        panel.widgets.push_back({colour_done,Kind::button,"Done",{},"B",{},0.f,over(pad,colour_done),true});
        assets::set_lamp_editor_panel(std::move(panel));
    }

    void tick_colour_picker(const ModPad& pad, bool clicked) {
        if (!pad.pointer_down) colour_drag_.reset();
        if (clicked) {
            for (std::size_t i = 0; i < colour_sliders.size(); ++i)
                if (over(pad,colour_sliders[i])) colour_drag_ = i;
            for (std::size_t i = 0; i < colours.size(); ++i)
                if (over(pad,swatch_rect(i))) hsv_ = colours[i];
        }
        if (pad.pointer && colour_drag_) {
            const auto r = colour_sliders[*colour_drag_];
            hsv_[*colour_drag_] = std::clamp(((*pad.pointer)[0]-r.x-12.f)/(r.width-24.f),0.f,1.f);
        }
        draw_colour_picker(pad);
    }

    void dab(const ModPaintPick& hit) {
        if (last_uv_ && *last_uv_ == hit.uv) return;
        bool painted = false;
        const auto rgb = colour();
        const auto component = [&](std::size_t i) { return static_cast<std::uint32_t>(std::lround(rgb[i]*255.f)); };
        const auto ink = component(0) | (component(1) << 8) | (component(2) << 16);
        const auto application = [&](std::array<float,2> uv) {
            painted |= render::paint_glow(*stroke_,uv,radius_,erase_ ? 1.f : strength_,erase_,hit.clamp_uv,ink);
        };
        if (last_uv_) {
            float du = hit.uv[0]-(*last_uv_)[0], dv = hit.uv[1]-(*last_uv_)[1];
            if (!hit.clamp_uv) { du = std::remainder(du,1.f); dv = std::remainder(dv,1.f); }
            const float travel = std::hypot(du,dv);
            if (travel > 0.f && travel < .25f) {
                const auto steps = std::clamp(static_cast<int>(std::ceil(travel*render::glow_mask_size/(radius_*.4f))),1,48);
                for (int i = 1; i < steps; ++i) {
                    const float p = static_cast<float>(i)/steps;
                    application({(*last_uv_)[0]+du*p,(*last_uv_)[1]+dv*p});
                }
            }
        }
        application(hit.uv);
        last_uv_ = hit.uv;
        if (painted) {
            changed_ = true;
            auto preview = layers_;
            // The renderer takes immutable snapshots since two GPU frames may be in flight.
            preview[selected_] = std::make_shared<const render::GlowMask>(*stroke_);
            render::publish_glow_paint(preview);
        }
    }

    void draw_panel(const ModPad& pad, bool over_controls) const {
        assets::LampEditorPanel panel;
        panel.title = "Glow Painter";
        panel.paint_mode = panel.pointer = true;
        panel.grabbing = stroke_ != nullptr;
        if (!over_controls) panel.marker = pad.pointer;
        panel.brush_radius = std::max(radius_*.55f,2.5f);
        panel.detail = failed_save_ ? "Could not save the glow mask" : !note_.empty() ? note_ :
            selected_.empty() ? "Click the sign or surface you want to paint" :
            std::string(erase_ ? "Drag to erase  " : "Drag to paint  ")+selected_.substr(0,31);
        const auto slider = [&](Rect where, const char* name, std::string value, float f) {
            panel.widgets.push_back({where,Kind::slider,name,std::move(value),{}, {},f,over(pad,where),true});
        };
        // Both sliders use the full editor row since the value label is right aligned.
        slider(panel_size,"Brush radius",std::to_string(static_cast<int>(radius_))+" px",std::sqrt((radius_-1.f)/47.f));
        slider(panel_power,"Glow",std::to_string(static_cast<int>(std::lround(strength_*100.f)))+"%",(strength_-.1f)/.9f);
        panel.widgets.push_back({colour_button,Kind::button,"Colour",{}, {},{},0.f,over(pad,colour_button),true});
        panel.widgets.push_back({colour_preview,Kind::swatch,{}, {}, {},colour(),0.f,over(pad,colour_preview),true});
        constexpr std::array<const char*,4> glyphs{"Y","X","", "B"};
        const std::array<const char*,4> labels{"Pick texture",erase_ ? "Paint" : "Erase","Undo","Done"};
        for (std::size_t i = 0; i < toolbar.size(); ++i)
            panel.widgets.push_back({toolbar[i],Kind::button,labels[i],{},glyphs[i],{},0.f,over(pad,toolbar[i]),i != 2 || undo_.has_value()});
        assets::set_lamp_editor_panel(std::move(panel));
    }

public:
    void district(const std::filesystem::path& folder, std::string name) {
        finish_stroke();
        layers_.clear();
        close_session();
        file_.clear();
        failed_save_ = false;
        if (!name.empty()) {
            for (char& c : name)
                if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') c = '_';
            file_ = folder / (name + ".s3glow");
            io::ifstream input(file_,std::ios::binary);
            std::array<char,magic.size()> header{};
            if (input.read(header.data(),header.size()) && (header == magic || header == legacy_magic)) {
                const int count = input.get();
                render::GlowPaintLayers read;
                for (int i = 0; i < count && count <= static_cast<int>(render::glow_mask_limit); ++i) {
                    const int low = input.get(), high = input.get();
                    if (low < 0 || high < 0) break;
                    const int length = low + high*256;
                    if (length < 1 || length > 512) break;
                    std::string key(static_cast<std::size_t>(length),'\0');
                    auto mask = std::make_shared<render::GlowMask>();
                    if (!input.read(key.data(),length)) break;
                    if (header == legacy_magic) {
                        std::vector<std::uint8_t> opacity(mask->size());
                        if (!input.read(reinterpret_cast<char*>(opacity.data()),opacity.size())) break;
                        for (std::size_t p = 0; p < opacity.size(); ++p)
                            (*mask)[p] = opacity[p] ? (std::uint32_t{opacity[p]} << 24) | 0x00ffb55du : 0u;
                    } else if (!input.read(reinterpret_cast<char*>(mask->data()),sizeof(render::GlowMask))) break;
                    read.emplace(std::move(key),std::move(mask));
                }
                if (count >= 0 && read.size() == static_cast<std::size_t>(count)) layers_ = std::move(read);
            }
        }
        render::publish_glow_paint(layers_);
    }

    void close_session() {
        finish_stroke();
        selected_.clear();
        note_.clear();
        undo_.reset();
        pointer_down_ = false;
        erase_ = false;
        choosing_colour_ = false;
        colour_drag_.reset();
    }

    bool tick(const ModPad& pad, const ModHost& host, bool repick, bool erase, bool close) {
        const bool clicked = pad.pointer_down && !pointer_down_;
        pointer_down_ = pad.pointer_down;
        if (choosing_colour_) {
            if (close || (clicked && over(pad,colour_done))) {
                choosing_colour_ = false;
                colour_drag_.reset();
                draw_panel(pad,true);
            } else tick_colour_picker(pad,clicked);
            return true;
        }
        if (!pad.pointer_down || repick || erase || close) finish_stroke();
        if (close) return false;
        if (repick) { selected_.clear(); note_.clear(); }
        if (erase) erase_ = !erase_;
        const bool over_colour = over(pad,colour_button) || over(pad,colour_preview);
        if (clicked && over_colour) {
            finish_stroke();
            choosing_colour_ = true;
            draw_colour_picker(pad);
            return true;
        }
        bool controls = over(pad,description) || over(pad,panel_size) || over(pad,panel_power) || over_colour;
        if (clicked && over(pad,panel_size)) {
            const float position = std::clamp(((*pad.pointer)[0]-panel_size.x-12.f)/(panel_size.width-24.f),0.f,1.f);
            radius_ = std::round(1.f+47.f*position*position);
        }
        if (clicked && over(pad,panel_power)) strength_ = .1f+.9f*std::clamp(((*pad.pointer)[0]-panel_power.x)/panel_power.width,0.f,1.f);
        for (std::size_t i = 0; i < toolbar.size(); ++i) {
            if (!over(pad,toolbar[i])) continue;
            controls = true;
            if (!clicked) break;
            finish_stroke();
            if (i == 0) { selected_.clear(); note_.clear(); }
            else if (i == 1) erase_ = !erase_;
            else if (i == 2) undo_stroke();
            else return false;
            break;
        }
        if (!controls && pad.pointer && host.paint_pick && (clicked || (stroke_ && pad.pointer_down))) {
            const auto hit = host.paint_pick((*pad.pointer)[0],(*pad.pointer)[1],pad.view_width);
            if (clicked) {
                if (!hit) note_ = "No world texture here";
                else if (selected_.empty()) {
                    if (hit->texture.size() > 512) note_ = "This texture cannot be saved";
                    else { selected_ = hit->texture; note_.clear(); }
                } else if (hit->texture != selected_) note_ = "Pick texture to switch to a different surface";
                else if (!prior() && layers_.size() >= render::glow_mask_limit) note_ = "This district has 64 painted textures";
                else {
                    note_.clear();
                    const auto base = prior();
                    stroke_ = base ? std::make_shared<render::GlowMask>(*base) : std::make_shared<render::GlowMask>();
                }
            }
            if (stroke_ && hit && hit->texture == selected_) dab(*hit);
            else last_uv_.reset();
        } else if (controls || !pad.pointer) last_uv_.reset();
        draw_panel(pad,controls);
        return true;
    }
};

} // namespace skate3::modding
