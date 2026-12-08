// SPDX-License-Identifier: GPL-3.0-only
// ==== Custom Font ==== the request and the published font set (custom_fonts.hpp).
#include "skate3/assets/custom_fonts.hpp"
#include <cctype>

namespace skate3::assets {
namespace {
struct State {
    CustomFontRequest request;
    std::shared_ptr<const CustomFontSet> set;
    std::filesystem::path dir = std::filesystem::path("local") / "fonts";
    std::string status;
    float label_scale = 1.f;
};
State& state() { static State s; return s; }

bool contains_nocase(std::string_view text, std::string_view part) {
    if (part.size() > text.size()) return false;
    for (std::size_t i = 0; i + part.size() <= text.size(); ++i) {
        bool same = true;
        for (std::size_t k = 0; k < part.size() && same; ++k) {
            char c = text[i + k];
            if (c == '\\') c = '/';
            same = std::tolower(static_cast<unsigned char>(c)) == part[k];
        }
        if (same) return true;
    }
    return false;
}
} // namespace

const CustomFontRequest& custom_font_request() { return state().request; }
void set_custom_font_request(CustomFontRequest request) {
    auto& s = state();
    request.revision = s.request.revision + 1;
    s.request = std::move(request);
}

void set_custom_fonts(std::shared_ptr<const CustomFontSet> set) { state().set = std::move(set); }
std::shared_ptr<const CustomFontSet> custom_fonts() { return state().set; }
const AptFontBinding* custom_font(std::string_view name, bool hud) {
    const auto& set = state().set;
    if (!set) return nullptr;
    const auto& fonts = hud ? set->hud : set->menu;
    const auto it = fonts.find(name);
    return it == fonts.end() ? nullptr : &it->second;
}
void set_custom_label_scale(float scale) { state().label_scale = scale > 0.f ? scale : 1.f; }
float custom_label_scale() { return state().set ? state().label_scale : 1.f; }
bool hud_text_movie(std::string_view source) {
    return contains_nocase(source, "screens/hud2/") || contains_nocase(source, "screens/challenge/") || contains_nocase(source, "hudcomponents/");
}

void set_fonts_dir(std::filesystem::path dir) { state().dir = std::move(dir); }
const std::filesystem::path& fonts_dir() { return state().dir; }
void set_custom_font_status(std::string status) { state().status = std::move(status); }
const std::string& custom_font_status() { return state().status; }

} // namespace skate3::assets
