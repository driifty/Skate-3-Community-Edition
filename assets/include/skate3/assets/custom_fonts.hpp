// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== Custom Font ==== (the Custom Font mod; research/modding/CUSTOM_FONT.md) what the mod asks for and the fonts the game built from
// it. User, 2026-12-08: "allow the user to swap in any font and font size they want ... ttf otf or any other common standards"; from
// the questions: every text (menus, HUD, popups, labels), fonts from a fonts folder or dropped on the game, a body font and a title
// font, a size for the HUD and one for the menus.
//
// The mod sets the request; the front end host (PauseMenuHost::update_custom_fonts) draws the fonts (font_raster.hpp) into atlases of
// its UI texture table and publishes a set of bindings, one for each of the game's font names, for HUD movies and for menus; the APT
// renderer (AptInstance::font) and the host's own text drawers use a published binding in place of the game's of that name. Every
// size is the game's at 100 %: a custom font's capitals stand as tall as Futura's, its ascent and line spacing are the game's (so
// text sits where it did), only the letters' shapes and widths are its own.
#include "skate3/assets/apt_renderer.hpp"
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace skate3::assets {

struct CustomFontRequest {
    std::filesystem::path body;  // the body font file ("" = the game's Futura): the game's body text and its glow / shadow styles
    std::filesystem::path title; // the title font file ("" = the body's choice)
    bool title_game = false;     // titles in the game's Futura Overprint whatever the body is
    float hud_size = 1.f, menu_size = 1.f; // 0.5 .. 1.5
    std::uint64_t revision = 0;  // bumped on each change
    bool changes_anything() const { return !body.empty() || !title.empty() || title_game || hud_size != 1.f || menu_size != 1.f; }
};
const CustomFontRequest& custom_font_request();
void set_custom_font_request(CustomFontRequest); // the revision is set here

// The published bindings by the game's font names (Futura Std Medium, Futura Overprint, Futura Glow, Futura Shadow, FuturaOuterGlow and
// the fe_fonts AptName aliases). Their atlas slots are in the host's UI texture table.
struct CustomFontSet {
    std::map<std::string, AptFontBinding, std::less<>> hud, menu;
    bool body = false; // a font of the player's for the body text (not only a size): the trick display's pictures of words follow it
};
void set_custom_fonts(std::shared_ptr<const CustomFontSet>);    // null: the game's fonts
std::shared_ptr<const CustomFontSet> custom_fonts();
const AptFontBinding* custom_font(std::string_view name, bool hud); // nullptr: the game's binding of that name
// The world labels (online name tags, the park editor's ribbon labels: park_editor::append_label) scale the font's glyphs by the game's
// fe_fonts scale: with a custom body font that scale times this (the game font's capital height over the custom font's); 1 otherwise.
void set_custom_label_scale(float);
float custom_label_scale();
// A HUD movie (its text takes the HUD size): screens/hud2, screens/challenge, hudComponents (by the .apt path, any slash).
bool hud_text_movie(std::string_view source);

// The fonts folder the mod lists (the playtest: gamedata\fonts, main.cpp --fonts-dir; a checkout's run: local\fonts).
void set_fonts_dir(std::filesystem::path);
const std::filesystem::path& fonts_dir();
// What the host made of the last request: "" (fine) or why a font was not used ("Comic.ttf: not a font file DirectWrite reads").
void set_custom_font_status(std::string);
const std::string& custom_font_status();

} // namespace skate3::assets
