// SPDX-License-Identifier: GPL-3.0-only
// Native sides of the pause crossbar's offline submenus (evidence: research/PAUSE_SUBMENUS.md).
#include "skate3/assets/pause_submenus.hpp"
#include "skate3/assets/apt_script.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/save_hooks.hpp"
#include <algorithm>
#include <iostream>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
namespace skate3::assets {
namespace {
std::vector<std::vector<std::string>> read_records(const std::filesystem::path& file) {
    std::vector<std::vector<std::string>> out;
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> fields;
        std::size_t start = 0;
        for (;;) {
            const auto tab = line.find('\t', start);
            fields.push_back(line.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
            if (tab == std::string::npos) break;
            start = tab + 1;
        }
        out.push_back(std::move(fields));
    }
    return out;
}
double arg_number(std::span<const AptValue> args, std::size_t i) { return i < args.size() ? args[i].to_number() : 0.0; }
std::string utf8(const std::u16string& s) {
    std::string out;
    for (char16_t c : s) {
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else if (c < 0x800) { out.push_back(static_cast<char>(0xC0 | (c >> 6))); out.push_back(static_cast<char>(0x80 | (c & 0x3F))); }
        else { out.push_back(static_cast<char>(0xE0 | (c >> 12))); out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (c & 0x3F))); }
    }
    return out;
}
// gFETrickGuideGestures (TU3 0x830273C8): the gesture_item symbol suffix per eSk8ControllerGesture; 58/59 map to "".
constexpr std::array<const char*, 58> kGestures{
    "", "grind_5_0_Grind", "grind_fs_5_0", "grind_fs_bluntslide", "grind_fs_boardslide", "grind_fs_crooks", "grind_fs_lipslide",
    "grind_fs_noseblunt", "grind_fs_overcrooks", "grind_fs_salad", "grind_fs_noseslide", "grind_fs_tailslide", "grind_nose_grind",
    "grind_fs_feeble", "grind_fs_smith", "grind_fs_willie", "grind_fs_overwillie", "nollie", "nollie_360_flip", "nollie_360_hardflip",
    "nollie_360_heelflip", "nollie_360_inward_heel", "nollie_360popshuvit", "nollie_fs_360popshuvit", "nollie_fs_popshuvit",
    "nollie_hardflip", "nollie_heelflip", "nollie_inward_heelflip", "nollie_kickflip", "nollie_popshuvit", "nollie_varial_flip",
    "nollie_varial_heelflip", "nollie_fs_popshuvit_late", "nollie_popshuvit_late", "nollie_underflip_shuv", "nollie_underflip_heelflip",
    "nollie_underflip_kickflip", "ollie", "ollie_360_flip", "ollie_360_hardflip", "ollie_360_heelflip", "ollie_360_inward_heelflip",
    "ollie_360popshuvit", "ollie_fs_360popshuvit", "ollie_fs_popshuvit", "ollie_hardflip", "ollie_heelflip", "ollie_inward_heelflip",
    "ollie_kickflip", "ollie_popshuvit", "ollie_varial_heelflip", "ollie_varial_kickflip", "ollie_underflip_kickflip",
    "ollie_underflip_shuv", "ollie_fs_popshuvit_late", "ollie_popshuvit_late", "ollie_underflip_heelflip", "revert"};
// off_83027350: the button_%s glyph per trick-guide button id (default layout, no swap).
constexpr std::array<const char*, 28> kButtons{
    "", "Back", "Start", "A", "B", "Y", "X", "R_Trigger", "L_Trigger", "L_Bumper", "R_Bumper", "L3_Click", "R3_Click", "Stick_Right_Up",
    "Stick_Right_Down", "Stick_Right_L", "Stick_Right_R", "Stick_Right", "DPad_Up", "DPad_Down", "DPad_Left", "DPad_Right",
    "Stick_Left_Up", "Stick_Left_Down", "Stick_Left_L", "Stick_Left_R", "Stick_Left", "DPad"};
constexpr std::array<const char*, 4> kConnectors{"", "Plus", "Arrow", "Or"};
} // namespace

// ================================================================ Trick Guide
TrickGuideScreen::TrickGuideScreen(std::shared_ptr<const AptMovieContext> movie)
    : RetailScreen(std::move(movie), "TrickGuide", {"FETrickTutorial", "Tricks"}) {}
void TrickGuideScreen::load() {
    for (const auto& r : read_records(data_dir / "trickguide.txt")) {
        if (r.size() < 3) continue;
        Item item{r[1], r[2]};
        auto slots_from = [&](std::size_t first) { for (std::size_t k = 0; k < 12 && first + k < r.size(); ++k) item.slots[k] = std::atoi(r[first + k].c_str()); };
        if (r[0] == "cat") categories_.push_back(std::move(item));
        else if (r[0] == "sub" && !categories_.empty()) { item.has_tricks = r.size() > 3 && r[3] == "1"; slots_from(4); categories_.back().children.push_back(std::move(item)); }
        else if (r[0] == "trick" && !categories_.empty() && !categories_.back().children.empty()) { slots_from(3); categories_.back().children.back().children.push_back(std::move(item)); }
    }
    if (categories_.empty()) events.push_back("TrickGuide: no private/menu/trickguide.txt (run tools/menus/export_menu_data.py)");
}
const std::vector<TrickGuideScreen::Item>* TrickGuideScreen::rows() const {
    if (level_ == 0) return &categories_;
    if (history_[0] < 0 || static_cast<std::size_t>(history_[0]) >= categories_.size()) return nullptr;
    const auto& cat = categories_[static_cast<std::size_t>(history_[0])];
    if (level_ == 1) return &cat.children;
    const auto sub = skipped_level1_ ? 0 : history_[1];
    return sub >= 0 && static_cast<std::size_t>(sub) < cat.children.size() ? &cat.children[static_cast<std::size_t>(sub)].children : nullptr;
}
const TrickGuideScreen::Item* TrickGuideScreen::highlighted() const {
    const auto* r = rows();
    return r && selection_ >= 0 && static_cast<std::size_t>(selection_) < r->size() ? &(*r)[static_cast<std::size_t>(selection_)] : nullptr;
}
bool TrickGuideScreen::has_sub_menu() const {
    if (level_ == 0) return true;
    if (level_ == 1) { const auto* item = highlighted(); return item && item->has_tricks; }
    return false;
}
void TrickGuideScreen::select(int index) { // OnMenuSelect 0x82618D98 -> PopulateMenuLevel 0x82619368
    const int previous_level = level_;
    const auto previous_history = history_;
    const bool previous_skip = skipped_level1_;
    if (level_ == 0) {
        history_[0] = index;
        const auto& cat = categories_.at(static_cast<std::size_t>(index));
        skipped_level1_ = cat.children.size() == 1 && cat.children[0].has_tricks; // manuals: straight to its tricks
        level_ = skipped_level1_ ? 2 : 1;
    } else if (level_ == 1) {
        const auto* item = rows() && static_cast<std::size_t>(index) < rows()->size() ? &(*rows())[static_cast<std::size_t>(index)] : nullptr;
        if (!item || !item->has_tricks) return; // a leaf sub-category shows its own gestures at level 1
        history_[1] = index;
        level_ = 2;
    } else return;
    selection_ = 0;
    if (!rows() || rows()->empty()) { level_ = previous_level; history_ = previous_history; skipped_level1_ = previous_skip; selection_ = index; return; }
    queue_state(1);
}
void TrickGuideScreen::on_open() {
    level_ = 0; selection_ = 0; history_ = {}; skipped_level1_ = false; slots_ = {};
    queue_state(0);
    queue_state(10);
}
bool TrickGuideScreen::on_input(FeInput in) { // ReceiveInput 0x82618F38
    if (in == FeInput::back) {
        if (level_ == 0) return true;
        if (level_ == 2 && !skipped_level1_) { level_ = 1; selection_ = history_[1]; }
        else { level_ = 0; selection_ = history_[0]; }
        queue_state(0);
        return false;
    }
    if (in == FeInput::select && !has_sub_menu()) return false; // a leaf: A is swallowed
    update_input(key_of(in));
    return false;
}
std::optional<AptValue> TrickGuideScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    if (object == "Game") {
        if (method == "GetMenuItems") { std::vector<AptValue> items; if (const auto* r = rows()) for (const auto& i : *r) items.push_back(AptValue::of(i.title)); return array(std::move(items)); }
        if (method == "OnMenuGetItemEnabled") return AptValue::of(rows() && !rows()->empty());
        if (method == "OnMenuSelect") { select(static_cast<int>(arg_number(args, 1))); return AptValue{}; }
        if (method == "OnMenuHilight") { // 0x82618E98
            selection_ = static_cast<int>(arg_number(args, 1));
            const auto* item = highlighted();
            if (item && (level_ == 2 || (level_ == 1 && !item->has_tricks))) { slots_ = item->slots; queue_state(11); }
            else queue_state(10);
            return AptValue{};
        }
    }
    if (object == "FETrickTutorial") {
        if (method == "GetMenuItemData") { const auto* item = highlighted(); return array({AptValue::of(level_), AptValue::of(has_sub_menu()), AptValue::of(item && !item->desc.empty() ? item->desc : std::string("#"))}); }
        if (method == "GetCurrentMenuItem") return AptValue::of(selection_);
        if (method == "IsGoofy") return AptValue::of(false); // 0x825AEBF0 is a stub returning false
        if (method == "GetMenuItemGesturesButtons") { // 0x825AE968
            std::vector<AptValue> out{AptValue::of(0)};
            int count = 0;
            for (int s = 0; s < 4; ++s) {
                const int g = slots_[static_cast<std::size_t>(3 * s)], b = slots_[static_cast<std::size_t>(3 * s + 1)], c = slots_[static_cast<std::size_t>(3 * s + 2)];
                if (g || b) ++count;
                out.push_back(AptValue::of(g >= 0 && g < static_cast<int>(kGestures.size()) ? kGestures[static_cast<std::size_t>(g)] : ""));
                out.push_back(AptValue::of(b >= 0 && b < static_cast<int>(kButtons.size()) ? kButtons[static_cast<std::size_t>(b)] : ""));
                out.push_back(AptValue::of(c >= 0 && c < static_cast<int>(kConnectors.size()) ? kConnectors[static_cast<std::size_t>(c)] : ""));
            }
            out[0] = AptValue::of(count);
            return array(std::move(out));
        }
    }
    if (object == "Tricks" && method == "IsStanceTrickGesturesFlipped") return AptValue::of(false);
    return std::nullopt;
}

// ================================================================ Extras + Credits
namespace {
constexpr std::array<const char*, 7> kExtrasOptions{"ID_EXTRA_CHEAT_CODE", "ID_EXTRA_EMERICA_SHOE_CODE", "ID_EXTRA_ETNIES_SHOE_CODE",
                                                    "ID_EXTRA_PRE_SELL_CODE", "ID_EXTRA_CREDITS", "ID_EXTRA_LICENSES", "ID_SKATE_REEL_VIDEOS"};
constexpr std::array<const char*, 2> kVideos{"ID_ATTRACT_VIDEO", "ID_EXTRA_VIDEO_1"}; // fe_movie entries shown in Extras
// The cheat table at 0x83025F00 (code -> the popup the effect handler 0x82656198 shows, English).
struct Cheat { const char* code; const char* result; };
constexpr std::array<Cheat, 6> kCheats{{
    {"streetsweeper", "All object locations have been reset"},
    {"zombie", "Zombie Mode Enabled"},
    {"miniskaters", "Mini Skater Mode Enabled"},
    {"mcfly", "Hoverboard Mode Enabled"},
    {"deadspacetoo", "Isaac Clarke Unlocked"},
    {"dontbesomayo", "Miracle Whip items unlocked"}}};
} // namespace
ExtrasScreen::ExtrasScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "Extras", {}) {}
bool ExtrasScreen::is_open() const { return RetailScreen::is_open() || (credits_ && credits_->is_open()); }
void ExtrasScreen::update(double seconds) { RetailScreen::update(seconds); if (credits_ && credits_->is_open()) credits_->update(seconds); }
void ExtrasScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const {
    if (credits_ && credits_->is_open()) credits_->render(v, b); // state 25 replaces the extras screen
    else RetailScreen::render(v, b);
}
void ExtrasScreen::show_code() {
    const AptValue args[] = {AptValue::of("#Enter Cheat Code: " + code_ + "_"), AptValue::of("Normal")};
    call_on("mExtras.panel", "SetHeader", args);
}
void ExtrasScreen::type(char c) { if (entering_ && code_.size() < 32) { code_.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c)))); show_code(); } }
void ExtrasScreen::erase() { if (entering_ && !code_.empty()) { code_.pop_back(); show_code(); } }
void ExtrasScreen::submit() { // KeyboardAcceptCallback 0x82655F98 -> the code table compare (0x82656080)
    if (!entering_) return;
    entering_ = false;
    last_result = "Verification failed. Key is invalid. Please check that the code was entered correctly.";
    for (const auto& cheat : kCheats) if (code_ == cheat.code) last_result = cheat.result;
    events.push_back("Extras code '" + code_ + "': " + last_result);
    const AptValue args[] = {AptValue::of("#" + last_result), AptValue::of("Normal")};
    call_on("mExtras.panel", "SetHeader", args);
}
bool ExtrasScreen::input(FeInput in) {
    if (credits_ && credits_->is_open()) { if (credits_->input(in)) credits_->close(); return false; }
    if (!ready()) return false;
    if (entering_) {
        if (in == FeInput::back) { entering_ = false; const AptValue args[] = {AptValue::of("ID_MAIN_MENU_EXTRAS"), AptValue::of("Normal")}; call_on("mExtras.panel", "SetHeader", args); }
        else if (in == FeInput::select) submit();
        return false;
    }
    if (in == FeInput::back && videos_) { videos_ = false; call_on("mExtras.mMenu", "Clear"); queue_state(10); flush_states(); return false; }
    return RetailScreen::input(in);
}
std::optional<AptValue> ExtrasScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    if (object != "Game") return std::nullopt;
    if (method == "Extras_MenuTitle") return AptValue::of(videos_ ? "ID_SKATE_REEL_VIDEOS" : "ID_MAIN_MENU_EXTRAS"); // 0x825A6BD0
    if (method == "Extras_GetNumOptions") return AptValue::of(static_cast<int>(videos_ ? kVideos.size() : kExtrasOptions.size()));
    if (method == "Extras_GetOptionTitle") {
        const auto i = static_cast<std::size_t>(std::max(0.0, arg_number(args, 0)));
        if (videos_) return AptValue::of(i < kVideos.size() ? kVideos[i] : "#");
        return AptValue::of(i < kExtrasOptions.size() ? kExtrasOptions[i] : "#");
    }
    if (method == "OnMenuSelect") { // 0x826557D0 / 0x826558E8
        const int option = static_cast<int>(arg_number(args, 1));
        if (videos_) { events.push_back("Extras video " + std::to_string(option) + ": not played (no VP6 movie player in the port)"); return AptValue{}; }
        switch (option) {
        case 0: entering_ = true; code_.clear(); show_code(); break;
        case 1: case 2: case 3: events.push_back("Extras promo code: validated online in TU3 (Flow 134..136), not available offline"); break;
        case 4: if (credits_) credits_->open(); break;
        case 5: events.push_back("Extras licenses: the TOS text screen is not ported"); break;
        case 6: videos_ = true; call_on("mExtras.mMenu", "Clear"); queue_state(10); break;
        default: break;
        }
        return AptValue{};
    }
    return std::nullopt;
}

CreditsScreen::CreditsScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "Credits", {"FECredits"}) {}
void CreditsScreen::load() { // cCreditsManager::ExtractCreditEntry 0x82D07C40
    lines_.clear();
    std::ifstream in(data_dir / "credits.txt");
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto q0 = line.find('"'), q1 = line.rfind('"');
        if (q0 == std::string::npos || q1 <= q0) continue;
        std::istringstream head(line.substr(0, q0));
        int font = 0, size = 18;
        float spacing = 2.f;
        head >> font >> size >> spacing;
        const auto raw = line.substr(q0 + 1, q1 - q0 - 1);
        std::string text = raw;
        if (raw.size() > 3 && raw.compare(1, 3, "ID_") == 0 && localize) text = "#" + utf8(localize(raw.substr(1)));
        std::size_t start = 0;
        const bool literal = !text.empty() && text[0] == '#';
        for (bool first = true;; first = false) { // split at '\n' or '^'
            const auto cut = text.find_first_of("\n^", start);
            auto piece = text.substr(start, cut == std::string::npos ? std::string::npos : cut - start);
            if (!first && literal) piece = "#" + piece;
            if (!piece.empty()) lines_.push_back({piece, size, spacing});
            if (cut == std::string::npos) break;
            start = cut + 1;
        }
    }
    if (lines_.empty()) events.push_back("Credits: no private/menu/credits.txt (run tools/menus/export_menu_data.py)");
}
void CreditsScreen::on_open() { queue_state(1); } // OnUpdate 0x82608CE8: SetScreenState(1) once loaded
std::optional<AptValue> CreditsScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    if (object != "FECredits") return std::nullopt;
    const auto i = static_cast<std::size_t>(std::max(0.0, arg_number(args, 0)));
    if (method == "GetNumCredits") return AptValue::of(static_cast<int>(lines_.size()));
    if (method == "GetLine") return AptValue::of(i < lines_.size() ? lines_[i].text : std::string("#"));
    if (method == "GetFontSize") return AptValue::of(i < lines_.size() ? lines_[i].size : 18);
    if (method == "GetLineSpacing") return AptValue::of(static_cast<double>(i < lines_.size() ? lines_[i].spacing : 2.f));
    if (method == "GetLineOffset") return AptValue::of(0);
    if (method == "ExitCredits") { close(); return AptValue{}; }
    return std::nullopt;
}

// ================================================================ Profile: Career
ProfileScreen::ProfileScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "SkateProfileOffline", {"Progression", "Stats"}) {}
void ProfileScreen::load() {
    loaded_ = true;
    for (const auto& r : read_records(data_dir / "profile.txt")) {
        if (r.size() < 2) continue;
        (r[0] == "stat" ? stats_ : bests_).push_back(r[1]);
    }
    for (const auto& r : read_records(data_dir / "progression.txt")) {
        if (r[0] == "career" && r.size() >= 3) career_ = {r[1], r[2]};
        else if (r[0] == "challenges" && r.size() >= 4) challenges_ = {r[1], r[2], std::atoi(r[3].c_str())};
        else if (r[0] == "milestone" && r.size() >= 6) milestones_.push_back({r[1], r[2], 0, {r[3] == "1", r[4] == "1", r[5] == "1"}});
        else if (r[0] == "group" && r.size() >= 5) groups_.push_back({r[2], r[3], std::atoi(r[4].c_str())});
    }
    if (milestones_.empty()) events.push_back("Profile: no private/menu/progression.txt (run tools/menus/export_menu_data.py)");
}
void ProfileScreen::on_open() { tab_ = 0; queue_state(5); }
bool ProfileScreen::on_input(FeInput in) { // ReceiveInput 0x8264C608
    if (in == FeInput::back) return true;
    if (in == FeInput::tab_next || in == FeInput::tab_previous) {
        tab_ = std::clamp(tab_ + (in == FeInput::tab_next ? 1 : -1), 0, 2);
        queue_state(30);
        queue_state(tab_ == 0 ? 5 : tab_ == 1 ? 10 : 20);
        return false;
    }
    if (in == FeInput::legend || in == FeInput::option) return false; // gamer card / achievements (Xbox LIVE UI)
    update_input(key_of(in));
    return false;
}
std::optional<AptValue> ProfileScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    static constexpr std::array<std::int64_t, 6> kMilestones{15000, 50000, 100000, 300000, 600000, 1000000}; // progression_action milestone_*
    if (object == "Progression") {
        if (method == "GetSummaryGroupData") { // 0x825B0AC0
            // Milestone row: title, icon, board sales, target, skater / park / challenge icon flags, locked. Challenge row: title,
            // icon, total, completed, killed total, killed (no career save: nothing completed; the killed counter is not traced).
            std::vector<AptValue> milestones, challenges;
            for (std::size_t m = 0; m < milestones_.size() && m < kMilestones.size(); ++m) {
                const auto& row = milestones_[m];
                const bool locked = m > 0 && board_sales < kMilestones[m - 1]; // INFERRED: a milestone opens when the previous one is reached
                milestones.push_back(array({AptValue::of(row.title), AptValue::of(row.icon), AptValue::of(static_cast<double>(board_sales)),
                                            AptValue::of(static_cast<double>(kMilestones[m])), AptValue::of(row.icons[0]), AptValue::of(row.icons[1]),
                                            AptValue::of(row.icons[2]), AptValue::of(locked)}));
            }
            for (const auto& row : groups_)
                challenges.push_back(array({AptValue::of(row.title), AptValue::of(row.icon), AptValue::of(row.total), AptValue::of(0), AptValue::of(0), AptValue::of(0)}));
            return array({array(std::move(milestones)), array(std::move(challenges))});
        }
        if (method == "GetOverallCareerData")
            return array({AptValue::of(career_.title), AptValue::of(career_.icon), AptValue::of(static_cast<double>(board_sales)),
                          AptValue::of(static_cast<double>(kMilestones.back())), AptValue::of(false), AptValue::of(false), AptValue::of(false), AptValue::of(false)});
        if (method == "GetOverallChallengeData") return array({AptValue::of(challenges_.title), AptValue::of(challenges_.icon), AptValue::of(challenges_.total), AptValue::of(0)});
        if (method == "GetMilestoneDotData") {
            std::vector<AptValue> dots;
            for (std::size_t m = 0; m < kMilestones.size(); ++m)
                dots.push_back(array({AptValue::of(static_cast<double>(m + 1) / static_cast<double>(kMilestones.size())), AptValue::of(static_cast<double>(kMilestones[m]))}));
            return array(std::move(dots));
        }
    }
    if (object == "Stats") {
        auto chunk = [&](const std::vector<std::string>& titles) {
            std::vector<AptValue> rows;
            for (const auto& t : titles) rows.push_back(array({AptValue::of(t), AptValue::of("#0")})); // no career save: zero values
            return array(std::move(rows));
        };
        if (method == "GetStatsChunk") return chunk(stats_);
        if (method == "GetPersonalBestChunk") return chunk(bests_);
        if (method == "GetCareerProfileSelectedTab") return AptValue::of(tab_);
    }
    if (object == "ScreenManager" && method == "CalculateFontHeight") return AptValue::of(24);
    if (object == "FELanguage" && method == "GetLocalizedFormatNumberString") return text(format_number(static_cast<std::int64_t>(arg_number(args, 0)))); // the movie prepends '#'
    return std::nullopt;
}

// ================================================================ Music Player
MusicPlayerScreen::MusicPlayerScreen(std::shared_ptr<const AptMovieContext> movie, GameSettings& settings)
    : RetailScreen(std::move(movie), "MusicPlayer", {"MusicPlayer"}), settings_(settings) {}
void MusicPlayerScreen::load() {
    loaded_ = true;
    for (const auto& r : read_records(data_dir / "music.txt"))
        if (r.size() >= 2 && r[0] == "song") songs.push_back(static_cast<std::uint32_t>(std::stoul(r[1], nullptr, 16)));
    enabled.assign(songs.size(), true); // RestorePlaylist 0x825AD160: every song
}
void MusicPlayerScreen::on_open() { // intro-complete hook 0x8260B498
    edit_ = false;
    if (settings_.music_mode == 2) { tab_ = 1; queue_state(1); queue_state(63); }
    else { tab_ = 0; queue_state(0); }
}
bool MusicPlayerScreen::on_input(FeInput in) { // ReceiveInput 0x8260B6F0
    switch (in) {
    case FeInput::back:
        if (edit_) { edit_ = false; queue_state(tab_ == 0 ? 61 : 60); return false; }
        return true;
    case FeInput::tab_previous: edit_ = false; settings_.music_mode = 1; tab_ = 0; queue_state(0); return false;
    case FeInput::tab_next: if (tab_ == 1) return false; edit_ = false; settings_.music_mode = 2; tab_ = 1; queue_state(1); queue_state(63); return false;
    case FeInput::left: case FeInput::right:
        if (edit_) return false;
        settings_.music_volume = std::clamp(settings_.music_volume + (in == FeInput::right ? 0.1f : -0.1f), 0.f, 1.f);
        if (settings_.music_volume < 0.05f) settings_.music_volume = 0.f;
        queue_state(tab_ == 0 ? 61 : 60);
        return false;
    case FeInput::select:
        if (tab_ == 1 && edit_ && highlighted_ >= 0 && static_cast<std::size_t>(highlighted_) < songs.size()) { current = highlighted_; queue_state(63); }
        return false;
    case FeInput::option: // X: ToggleSongInPlayList 0x8260B5D0 (the last enabled song stays on)
        if (tab_ == 1 && edit_ && highlighted_ >= 0 && static_cast<std::size_t>(highlighted_) < enabled.size()) {
            const auto on = std::count(enabled.begin(), enabled.end(), true);
            if (!enabled[static_cast<std::size_t>(highlighted_)] || on > 1) enabled[static_cast<std::size_t>(highlighted_)] = !enabled[static_cast<std::size_t>(highlighted_)];
            update_input(keys("AptMisc")); // the movie refreshes the row's checkbox on AptMisc
            queue_state(63);
        }
        return false;
    default:
        update_input(key_of(in));
        return false;
    }
}
std::optional<AptValue> MusicPlayerScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    auto index_of = [&](double id) { for (std::size_t i = 0; i < songs.size(); ++i) if (static_cast<double>(songs[i]) == id) return static_cast<int>(i); return -1; };
    if (object == "MusicPlayer") {
        if (method == "GetDefaultSongList") { std::vector<AptValue> ids; for (auto s : songs) ids.push_back(AptValue::of(static_cast<double>(s))); return array(std::move(ids)); }
        if (method == "GetSongInfo") { // [artist, title, album]; the names live in audio\music\ipod.mpf, not decoded yet (HOST titles)
            const int i = index_of(arg_number(args, 0));
            char title[32];
            std::snprintf(title, sizeof title, "#Track %d", i + 1);
            return array({AptValue::of("#Unknown Artist"), AptValue::of(title), AptValue::of("#Unknown Album")});
        }
        if (method == "IsSongInPlayList") { const auto i = static_cast<std::size_t>(std::max(0.0, arg_number(args, 0))); return AptValue::of(i < enabled.size() && enabled[i]); }
        if (method == "SetEditMode") { edit_ = args.size() && args[0].to_boolean(); queue_state(edit_ ? 2 : (tab_ == 0 ? 61 : 60)); return AptValue{}; }
        if (method == "GetMusicPlayerSong") return AptValue::of(current >= 0 && static_cast<std::size_t>(current) < songs.size() ? static_cast<double>(songs[static_cast<std::size_t>(current)]) : 0.0);
        if (method == "GetMusicVolume") return AptValue::of(static_cast<double>(settings_.music_volume));
        if (method == "SetMusicVolume") { settings_.music_volume = static_cast<float>(std::clamp(arg_number(args, 0), 0.0, 1.0)); return AptValue{}; }
        if (method == "GetCurrentSongIndex") return AptValue::of(current);
        if (method == "GetPlaylist" || method == "GetPlayList") { std::vector<AptValue> ids; for (std::size_t i = 0; i < songs.size(); ++i) if (enabled[i]) ids.push_back(AptValue::of(static_cast<double>(songs[i]))); return array(std::move(ids)); }
    }
    if (object == "Game" && method == "OnMenuHilight") { highlighted_ = static_cast<int>(arg_number(args, 1)); return AptValue{}; }
    return std::nullopt;
}

// ================================================================ Game Settings
namespace {
// Settings rows by TU3 index (CrossbarTables::settings_rows; research/PAUSE_SUBMENUS.md has the table).
enum SettingsRowId {
    row_difficulty_settings = 2, row_audio_settings = 3, row_video_settings = 4, row_control_settings = 5, row_online_settings = 6,
    row_sfx_volume = 7, row_dialog_volume = 8, row_music_volume = 9, row_sfx_pack = 10, row_camera_angle = 11, row_offboard_y = 12,
    row_offboard_x = 13, row_subtitles = 14, row_minimap = 15, row_hud = 16, row_cameraman = 17, row_vibration = 19, row_auto_sign_in = 21,
    row_units = 24, row_video_calibration = 25, row_transparency = 26, row_difficulty = 28, row_hom_mode = 29,
    row_skatefeed_bootflow = 30, row_skatefeed_status = 34, row_skatefeed_settings = 35};
constexpr std::array<const char*, 5> kDifficulty{"ID_GAMESETTINGS_DIFFICULTY_EASY", "ID_GAMESETTINGS_DIFFICULTY_NORMAL", "ID_GAMESETTINGS_DIFFICULTY_HARDCORE",
                                                 "ID_GAMESETTINGS_DIFFICULTY_MOTORIZED", "ID_GAMESETTINGS_DIFFICULTY_TEST"};
const char* on_off(bool v) { return v ? "ID_COMMON_ON" : "ID_COMMON_OFF"; }
} // namespace

OptionsScreen::OptionsScreen(std::shared_ptr<const AptMovieContext> movie, const CrossbarTables& tables, GameSettings& settings)
    : RetailScreen(std::move(movie), "GameSettings", {}), tables_(tables), settings_(settings) {
    if (tables_.settings_rows.empty() || tables_.settings_screens.empty()) events.push_back("GameSettings: no settings tables in the executable image");
}
bool OptionsScreen::is_open() const { return RetailScreen::is_open() || (calibration_ && calibration_->is_open()); }
void OptionsScreen::update(double seconds) { RetailScreen::update(seconds); if (calibration_ && calibration_->is_open()) calibration_->update(seconds); }
void OptionsScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const {
    if (calibration_ && calibration_->is_open()) calibration_->render(v, b); // state 51 is pushed over Options
    else RetailScreen::render(v, b);
}
bool OptionsScreen::input(FeInput in) {
    if (calibration_ && calibration_->is_open()) { if (calibration_->input(in)) calibration_->close(); return false; }
    return RetailScreen::input(in);
}
int OptionsScreen::row_at(int index) const {
    if (screen_ < 0 || static_cast<std::size_t>(screen_) >= tables_.settings_screens.size()) return -1;
    const auto& rows = tables_.settings_screens[static_cast<std::size_t>(screen_)].rows;
    return index >= 0 && static_cast<std::size_t>(index) < rows.size() ? rows[static_cast<std::size_t>(index)] : -1;
}
void OptionsScreen::on_open() { // OnEnter 0x8260BF58 (+68 = 0) and intro complete 0x8260C010: SetScreenState(1)
    screen_ = 0;
    selection_ = -1;
    queue_state(1);
}
void OptionsScreen::change(int row, int direction) { // ReceiveInput 0x8260C258, left / right on the highlighted row
    auto toggle = [](bool& v) { v = !v; };
    auto slider = [&](float& v) { v = std::clamp(v + 0.1f * static_cast<float>(direction), 0.f, 1.f); if (v < 0.05f) v = 0.f; };
    switch (row) {
    case row_sfx_volume: slider(settings_.sfx_volume); break;
    case row_dialog_volume: slider(settings_.dialog_volume); break;
    case row_music_volume: slider(settings_.music_volume); break;
    case row_camera_angle: settings_.camera_angle = settings_.camera_angle ? 0 : 1; break;
    case row_offboard_y: toggle(settings_.invert_y); break;
    case row_offboard_x: toggle(settings_.invert_x); break;
    case row_subtitles: toggle(settings_.subtitles); break;
    case row_minimap: toggle(settings_.minimap); break;
    case row_hud: toggle(settings_.hud); break; // TU3 also applies it at once (0x825DA2A0): the host's `changed`
    case row_cameraman: toggle(settings_.cameraman); break;
    case row_vibration: toggle(settings_.vibration); break; // TU3 pulses the pad (0.5 / 0.5) when turned on (0x8260DF40)
    case row_auto_sign_in: toggle(settings_.auto_sign_in); break; // off: a warning popup (0x8260E068) not shown here
    case row_units: settings_.units = settings_.units ? 0 : 1; break;
    case row_transparency: toggle(settings_.grind_transparency); break;
    case row_difficulty: settings_.difficulty = ((settings_.difficulty + direction) % 3 + 3) % 3; break; // 0 Easy, 1 Normal, 2 Hardcore
    case row_hom_mode: settings_.hom_mode = settings_.hom_mode ? 0 : 1; break;
    default:
        if (row >= row_skatefeed_bootflow && row <= row_skatefeed_status) toggle(settings_.skatefeed[static_cast<std::size_t>(row - row_skatefeed_bootflow)]);
        else return;
    }
    events.push_back("GameSettings row " + std::to_string(row) + " changed");
    if (changed) changed(row);
    queue_state(50);
}
bool OptionsScreen::on_input(FeInput in) {
    const int row = row_at(selection_);
    switch (in) {
    case FeInput::back:
        if (screen_ >= 2) { screen_ = 1; queue_state(1); return false; } // back to the top list (in game: screen 1)
        return true; // exit path 0x8260D158: the settings already live in GameSettings
    case FeInput::left: case FeInput::right:
        if (row >= 0) change(row, in == FeInput::right ? 1 : -1);
        return false;
    default:
        if (row == row_difficulty && (in == FeInput::select || in == FeInput::up || in == FeInput::down)) return false; // Play Mode swallows them
        update_input(key_of(in));
        return false;
    }
}
std::optional<AptValue> OptionsScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    if (object != "Game") return std::nullopt;
    const int index = static_cast<int>(arg_number(args, method.starts_with("OnMenu") ? 1 : 0));
    const int row = row_at(index);
    const auto& rows = tables_.settings_rows;
    if (method == "GameSettings_GetNumOptions") { // 0x825A6F70: stops before the SFX pack row while SfxPackCount() <= 1
        int n = 0;
        while (row_at(n) >= 0 && row_at(n) != row_sfx_pack) ++n; // aud_sound_sets has one ("default") collection: count 1
        return AptValue::of(n);
    }
    if (method == "GameSettings_GetScreenTitle")
        return AptValue::of(screen_ >= 0 && static_cast<std::size_t>(screen_) < tables_.settings_screens.size() ? tables_.settings_screens[static_cast<std::size_t>(screen_)].title : std::string("#"));
    if (method == "GameSettings_GetOptionType") return AptValue::of(row >= 0 && static_cast<std::size_t>(row) < rows.size() ? rows[static_cast<std::size_t>(row)].widget : std::string("option"));
    if (method == "GameSettings_GetOptionTitle") { // 0x8260D718
        if (row == row_skatefeed_status) return text(u"#Show \u00ABFeed status messages"); // the TU3 literal (no localization id)
        return AptValue::of(row >= 0 && static_cast<std::size_t>(row) < rows.size() ? rows[static_cast<std::size_t>(row)].id : std::string("#"));
    }
    if (method == "GameSettings_GetIntegerValue") { // 0x8260D7E8: volume rows, floor(v * 10 + 0.5)
        const float v = row == row_sfx_volume ? settings_.sfx_volume : row == row_dialog_volume ? settings_.dialog_volume : row == row_music_volume ? settings_.music_volume : 0.f;
        return AptValue::of(static_cast<int>(std::floor(v * 10.f + 0.5f)));
    }
    if (method == "GameSettings_GetStringValue") { // 0x8260D968
        switch (row) {
        case row_camera_angle: return AptValue::of(settings_.camera_angle ? "ID_GAMESETTINGS_CAMERA_HIGH" : "ID_GAMESETTINGS_CAMERA_LOW");
        case row_offboard_y: return AptValue::of(settings_.invert_y ? "ID_GAMESETTINGS_AXIS_INVERTED" : "ID_GAMESETTINGS_AXIS_NORMAL");
        case row_offboard_x: return AptValue::of(settings_.invert_x ? "ID_GAMESETTINGS_AXIS_INVERTED" : "ID_GAMESETTINGS_AXIS_NORMAL");
        case row_subtitles: return AptValue::of(on_off(settings_.subtitles));
        case row_minimap: return AptValue::of(on_off(settings_.minimap));
        case row_hud: return AptValue::of(on_off(settings_.hud));
        case row_cameraman: return AptValue::of(on_off(settings_.cameraman));
        case row_vibration: return AptValue::of(on_off(settings_.vibration));
        case row_auto_sign_in: return AptValue::of(on_off(settings_.auto_sign_in));
        case row_transparency: return AptValue::of(on_off(settings_.grind_transparency));
        case row_hom_mode: return AptValue::of(on_off(settings_.hom_mode != 0));
        case row_difficulty: return AptValue::of(kDifficulty[static_cast<std::size_t>(std::clamp(settings_.difficulty, 0, 4))]);
        default:
            if (row >= row_skatefeed_bootflow && row <= row_skatefeed_status) return AptValue::of(on_off(settings_.skatefeed[static_cast<std::size_t>(row - row_skatefeed_bootflow)]));
            return AptValue::of("#NOT IMPLEMENTED");
        }
    }
    if (method == "GameSettings_GetValueDescription") { // 0x825A6E88: the Play Mode row only
        if (row != row_difficulty) return AptValue::of("#");
        static constexpr std::array<const char*, 5> kDescriptions{"ID_GAMESETTINGS_DIFFICULTY_DESCRIPTION_EASY", "ID_GAMESETTINGS_DIFFICULTY_DESCRIPTION_NORMAL",
            "ID_GAMESETTINGS_DIFFICULTY_DESCRIPTION_HARDCORE", "ID_GAMESETTINGS_DIFFICULTY_DESCRIPTION_MOTORIZED", "ID_GAMESETTINGS_DIFFICULTY_DESCRIPTION_TEST"};
        return AptValue::of(kDescriptions[static_cast<std::size_t>(std::clamp(settings_.difficulty, 0, 4))]);
    }
    if (method == "GameSettings_GetButtonHelpTextA") return AptValue::of(row >= 0 && static_cast<std::size_t>(row) < rows.size() && rows[static_cast<std::size_t>(row)].widget == "option" ? "ID_COMMON_SELECT" : "#");
    if (method == "GameSettings_GetButtonHelpTextB") return AptValue::of("ID_COMMON_BACK");
    if (method == "OnMenuGetItemEnabled") // 0x8260D648 offline: the Difficulty row is on, «Feed Settings needs the online status, no SFX packs
        return AptValue::of(row != row_skatefeed_settings && row != row_sfx_pack);
    if (method == "OnMenuHilight") { selection_ = index; return AptValue{}; } // 0x8260D710
    if (method == "OnMenuSelect") { // 0x8260D290
        int next = -1;
        switch (row) {
        case row_difficulty_settings: next = 2; break;
        case row_audio_settings: next = 3; break;
        case row_video_settings: next = free_play ? 6 : 4; break; // offline: career 4, free skate 6
        case row_control_settings: next = 9; break;
        case row_online_settings: next = 10; break;
        case row_skatefeed_settings: next = 11; break;
        case row_video_calibration:
            if (calibration_) { calibration_->open(); events.push_back("GameSettings push VideoCalibration"); }
            return AptValue{};
        default: return AptValue{};
        }
        screen_ = next;
        queue_state(1);
        return AptValue{};
    }
    return std::nullopt;
}

VideoCalibrationScreen::VideoCalibrationScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "VideoCalibration", {}) {}
void VideoCalibrationScreen::on_open() { step_ = 0; queue_state(step_++); } // intro complete -> ShowNextCalibrationStep 0x8260E950
bool VideoCalibrationScreen::on_input(FeInput in) { // ReceiveInput 0x8260E890 (the movie's UpdateInput only traces)
    if (in == FeInput::select) {
        // Step 3: the "Video calibration complete" Yes / No popup (0x8260EA48); it is not ported, so A finishes as Yes would.
        if (step_ >= 3) return true;
        queue_state(step_++);
        return false;
    }
    if (in == FeInput::back) {
        if (step_ >= 2) { queue_state(step_ - 2); --step_; return false; }
        return true;
    }
    return false;
}

// ================================================================ Replay Editor
namespace {
// replay_editor2 SetState codes (class statics 0x7D53..0x7E82).
enum ReplayState {
    replay_follow = 1, replay_tripod = 2, replay_effects = 4, replay_refresh_effects = 5, replay_effect_values = 6, replay_main_edit = 9,
    replay_game_camera = 10, replay_start_playback = 18, replay_stop_playback = 19, replay_move_playhead = 999};
// The effects rows as the movie lists them (mAdvancedList, all enabled when Game.IsDemo() is false): Follow, Tripod, Game, Free,
// the three advanced cameras, Speed, Shake.
constexpr std::array<int, 9> kEffectRows{0, 1, 2, 3, 4, 5, 6, 7, 8};
constexpr std::array<int, 3> kSpeeds{100, 50, 25};  // HOST: the slow-motion steps are not traced
} // namespace
ReplayEditorScreen::ReplayEditorScreen(std::shared_ptr<const AptMovieContext> movie, ReplayModel& model)
    : RetailScreen(std::move(movie), "ReplayEditor", {"FEReplayMenu"}), model_(model) {}
void ReplayEditorScreen::on_open() { // the movie starts in kScrubMode; InstantDone -> UpdateReplayEditorReady -> kMainEditMode
    model_.mode = 6;
    model_.playing = false;
    model_.start = 0;
    model_.end = std::max(0, model_.frames - 1);
    model_.cursor = 0.0;
    last_cursor_ = -1.0;
    if (model_.frames == 0) events.push_back("ReplayEditor: nothing recorded yet (skate first)");
}
void ReplayEditorScreen::move_playhead() {
    if (model_.cursor == last_cursor_) return;
    last_cursor_ = model_.cursor;
    if (ready()) set_state(replay_move_playhead);
}
void ReplayEditorScreen::update(double seconds) {
    RetailScreen::update(seconds);
    if (!is_open() || model_.frames == 0) return;
    if (model_.playing) { // Play: the take runs at the editor's 30 fps, scaled by the speed effect
        model_.cursor += seconds * 30.0 * model_.speed / 100.0;
        if (model_.cursor >= model_.end) {
            model_.cursor = model_.end;
            model_.playing = false;
            model_.mode = 6;
            if (ready()) set_state(replay_stop_playback);
        }
    } else if (model_.scrub != 0.f && model_.mode == 6) { // L / R trigger scrub (the per-frame update 82610F18)
        model_.cursor = std::clamp(model_.cursor + static_cast<double>(model_.scrub) * seconds * 60.0, static_cast<double>(model_.start), static_cast<double>(model_.end));
    }
    move_playhead();
}
bool ReplayEditorScreen::on_input(FeInput in) { // FrontEndState_Replay2 edit-timeline input 0x82612C28, on the port's FE codes
    if (model_.mode == 6 || model_.mode == 1) {
        switch (in) {
        case FeInput::back: return true; // finished
        case FeInput::tab_next: // RB: play / pause
            if (model_.frames == 0) return false;
            model_.playing = !model_.playing;
            model_.mode = model_.playing ? 1 : 6;
            if (model_.playing && model_.cursor >= model_.end) model_.cursor = model_.start;
            set_state(model_.playing ? replay_start_playback : replay_stop_playback);
            return false;
        case FeInput::left: model_.cursor = model_.start; move_playhead(); return false; // D-pad left / right: the take's start / end (no markers yet)
        case FeInput::right: model_.cursor = model_.end; move_playhead(); return false;
        case FeInput::select: // A: Edit Simple Effects (mode 11)
            model_.playing = false;
            model_.mode = 11;
            set_state(replay_effects);
            return false;
        default: return false;
        }
    }
    if (model_.mode == 11) { // the effects rows
        const auto row = std::find(kEffectRows.begin(), kEffectRows.end(), model_.edit_row);
        const int index = row == kEffectRows.end() ? 0 : static_cast<int>(row - kEffectRows.begin());
        const int n = static_cast<int>(kEffectRows.size());
        switch (in) {
        case FeInput::up: case FeInput::down:
            model_.edit_row = kEffectRows[static_cast<std::size_t>(((index + (in == FeInput::down ? 1 : -1)) % n + n) % n)];
            set_state(replay_refresh_effects);
            return false;
        case FeInput::left: case FeInput::right:
            if (model_.edit_row == 7) {
                const auto at = std::find(kSpeeds.begin(), kSpeeds.end(), model_.speed);
                const int i = at == kSpeeds.end() ? 0 : static_cast<int>(at - kSpeeds.begin());
                model_.speed = kSpeeds[static_cast<std::size_t>(std::clamp(i + (in == FeInput::right ? 1 : -1), 0, static_cast<int>(kSpeeds.size()) - 1))];
                set_state(replay_effect_values);
            } else if (model_.edit_row == 8) { // Shake: Off / Low / Medium / High (the camera jitter itself is not ported)
                model_.shake = std::clamp(model_.shake + (in == FeInput::right ? 1 : -1), 0, 3);
                set_state(replay_effect_values);
            }
            return false;
        case FeInput::select: // a camera row enters its edit mode
            if (model_.edit_row == 0) { model_.mode = 7; set_state(replay_follow); }
            else if (model_.edit_row == 1) { model_.mode = 8; set_state(replay_tripod); }
            else if (model_.edit_row == 2) { model_.mode = 9; set_state(replay_game_camera); }
            else if (model_.edit_row >= 3 && model_.edit_row <= 6) events.push_back("ReplayEditor: free / advanced cameras are not ported");
            return false;
        case FeInput::back:
            model_.mode = 6;
            set_state(replay_main_edit);
            last_cursor_ = -1.0;
            return false;
        default: return false;
        }
    }
    // Camera edit modes: A commits the camera for the take (one interval: markers are not ported), B returns to the effects rows.
    if (in == FeInput::select) {
        model_.camera = model_.mode == 7 ? 0 : model_.mode == 8 ? 1 : 3;
        model_.mode = 6;
        set_state(replay_main_edit);
        last_cursor_ = -1.0;
    } else if (in == FeInput::back) {
        model_.mode = 11;
        set_state(replay_effects);
    }
    return false;
}
std::optional<AptValue> ReplayEditorScreen::native(std::string_view object, std::string_view method, std::span<const AptValue>) {
    if (object == "Game" && method == "IsDemo") return AptValue::of(false);
    if (object != "FEReplayMenu") return std::nullopt;
    const double frames = std::max(1, model_.frames);
    if (method == "CanSaveMedia") return AptValue::of(false); // no photo / export
    if (method == "GetPlayheadPosition") return AptValue::of(model_.cursor / frames);
    if (method == "GetCursorPosition") return AptValue::of(static_cast<int>(model_.cursor));
    if (method == "GetStartHeadPosition") return AptValue::of(model_.start);
    if (method == "GetEndHeadPosition") return AptValue::of(model_.end);
    if (method == "GetFrameCount") return AptValue::of(model_.frames);
    if (method == "GetEncodedLength") { // 825AE488: ID_REPLAY_EDITOR_LENGTH with CalculateFootageLengthInSeconds
        const auto seconds = std::to_string((model_.end - model_.start) / 30);
        const std::u16string values[] = {std::u16string(seconds.begin(), seconds.end())};
        return text(u"#" + format_custom(localize ? localize("ID_REPLAY_EDITOR_LENGTH") : std::u16string(u"{0}"), values));
    }
    if (method == "IsEncodedLengthValid") return AptValue::of((model_.end - model_.start) / 30 <= 60);
    if (method == "IsInstantReplayMode") return AptValue::of(false);
    if (method == "UpdateReplayEditorReady" || method == "Ready" || method == "RefreshCursor") { last_cursor_ = -1.0; return AptValue{}; }
    if (method == "CanDisplayShowHide") return AptValue::of(model_.mode == 1 || model_.mode == 5 || model_.mode == 6);
    if (method == "GetCurrentCameraEditIndex") return AptValue::of(model_.camera == 0 ? 0 : model_.camera == 1 ? 1 : model_.camera == 2 ? 3 : 2);
    if (method == "GetEditIndex") return AptValue::of(model_.edit_row);
    if (method == "GetSimpleSpeedSetting") return AptValue::of(model_.speed);
    if (method == "GetShakeCamType") return AptValue::of(model_.shake);
    if (method == "GetWaterMarkStatus") return AptValue::of(0);
    if (method == "IsFilmDLCInstalled") return AptValue::of(false);
    if (method == "GetCameraZoomString") return AptValue::of("#");
    if (method == "GetHelpMode") return AptValue::of(model_.mode == 11 ? 2 : model_.mode == 7 ? 3 : model_.mode == 8 ? 5 : model_.mode == 9 ? 4 : 1); // sub_82613FE8
    return std::nullopt;
}

// ================================================================ Edit Skaters (team management)
TeamManagementScreen::TeamManagementScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "MyCareerTeam", {"TeamManagement"}) {}
namespace {
constexpr int team_show_teammates = 10, team_update_teammate = 11, team_show_logos = 20, team_update_info = 21; // the movie's State_*
}
void TeamManagementScreen::on_prepare() {
    if (logos_.empty())
        for (const auto& r : read_records(data_dir / "teamlogos.txt"))
            if (r[0] == "logo" && r.size() >= 3) logos_.push_back({r[1], r[2]});
    for (const auto& r : read_records(save_path)) { // the port's team save: name / logo / player
        if (r.size() < 2) continue;
        if (r[0] == "name") team_name_ = r[1];
        else if (r[0] == "logo") logo_asset_ = r[1];
        else if (r[0] == "player") player_name = r[1];
    }
    if (profile) try { // ==== saves ==== the career save's team (Progression::TeamData) and profile name win
        if (const auto team = save_hooks::read_team(*profile)) {
            team_name_ = team->team_name;
            if (!team->player_name.empty()) player_name = team->player_name;
            for (const auto& logo : logos_)
                if (attrib_hash64(logo.name) == team->logo) logo_asset_ = logo.asset;
        }
    } catch (const std::exception& e) {
        events.push_back(std::string("TeamManagement: the profile's team is not used: ") + e.what());
    }
}
void TeamManagementScreen::save() const {
    std::error_code ec;
    std::filesystem::create_directories(save_path.parent_path(), ec);
    std::ofstream out(save_path, std::ios::trunc);
    out << "name\t" << team_name_ << "\nlogo\t" << logo_asset_ << "\nplayer\t" << player_name << '\n';
    if (!profile) return;
    try {
        save_hooks::TeamProfile team{team_name_, player_name, 0};
        for (const auto& logo : logos_)
            if (logo.asset == logo_asset_) team.logo = attrib_hash64(logo.name);
        save_hooks::collect_team(team, *profile);
        profile->write();
    } catch (const std::exception& e) {
        std::cout << "TeamManagement: not written to the profile save: " << e.what() << '\n';
    }
}
void TeamManagementScreen::on_open() { // OnEnter 0x82651900: mode 0, ShowTeammates, then UpdateTeammateInfo
    selected_ = mode_ = 0;
    entry_ = Entry::none;
    queue_state(team_show_teammates);
    queue_state(team_update_teammate);
}
void TeamManagementScreen::refresh_entry() { queue_state(entry_ == Entry::team ? team_update_info : team_update_teammate); }
bool TeamManagementScreen::is_open() const { return RetailScreen::is_open() || (import_ && import_->is_open()); }
void TeamManagementScreen::update(double seconds) { RetailScreen::update(seconds); if (import_ && import_->is_open()) import_->update(seconds); }
void TeamManagementScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const {
    if (import_ && import_->is_open()) import_->render(v, b); // state 68 replaces the team screen
    else RetailScreen::render(v, b);
}
bool TeamManagementScreen::input(FeInput in) {
    if (import_ && import_->is_open()) { if (import_->input(in)) import_->close(); return false; } // PopState back to 63
    return RetailScreen::input(in);
}
void TeamManagementScreen::type(char c) {
    if (entry_ == Entry::none || typed_.size() >= kMaxName || static_cast<unsigned char>(c) < 32) return;
    typed_ += c;
    refresh_entry();
}
void TeamManagementScreen::erase() {
    if (entry_ == Entry::none || typed_.empty()) return;
    typed_.pop_back();
    refresh_entry();
}
void TeamManagementScreen::submit() { // the keyboard's accept: the new name replaces the old one (an empty one is ignored)
    if (entry_ == Entry::none) return;
    const auto entry = std::exchange(entry_, Entry::none);
    if (!typed_.empty()) (entry == Entry::team ? team_name_ : player_name) = typed_;
    save();
    queue_state(entry == Entry::team ? team_update_info : team_update_teammate);
}
void TeamManagementScreen::cancel() {
    if (entry_ == Entry::none) return;
    const auto entry = std::exchange(entry_, Entry::none);
    queue_state(entry == Entry::team ? team_update_info : team_update_teammate);
}
bool TeamManagementScreen::on_input(FeInput in) { // ReceiveInput 0x82651EE0
    if (entry_ != Entry::none) { // the keyboard owns the pad: A accepts, B cancels
        if (in == FeInput::select) submit();
        else if (in == FeInput::back) cancel();
        return false;
    }
    switch (in) {
    case FeInput::back:
        if (mode_ == 1) { mode_ = 0; queue_state(team_show_teammates); queue_state(team_update_teammate); return false; }
        return true;
    case FeInput::legend: // Y: the logo grid
        if (mode_ == 0) { mode_ = 1; queue_state(team_show_logos); }
        return false;
    case FeInput::option: // X: a new team name (0x82652118, ID_TEAM_MANAGEMENT_ENTER_NEW_TEAM_NAME)
        if (mode_ == 0) { entry_ = Entry::team; typed_ = team_name_; refresh_entry(); }
        return false;
    default:
        update_input(key_of(in)); // the cards / Edit Skater menu, or the logo grid (A -> SelectLogo)
        return false;
    }
}
std::optional<AptValue> TeamManagementScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    if (object == "coremenu" && method == "GetIsMarketingDemo") return AptValue::of(false);
    if (object == "Game" && method == "ImageRenderer_LoadAsset") { // logos by asset id, the player card's portrait
        const auto asset = args.empty() ? std::string() : args[0].to_string();
        const AptValue index = args.size() > 1 ? args[1] : AptValue{};
        if (asset == "portrait" && !portrait_image.empty()) return invoke(AptValue::of("Game"), "ImageRenderer_Load", std::array{AptValue::of(portrait_image), index});
        for (const auto& logo : logos_)
            if (logo.asset == asset) return invoke(AptValue::of("Game"), "ImageRenderer_Load", std::array{AptValue::of("teamlogo:" + asset), index});
        return AptValue{};
    }
    if (object == "Game" && method == "OnMenuHilight") { selected_ = static_cast<int>(arg_number(args, 1)) == 0 ? 0 : selected_; return AptValue{}; }
    if (object == "Game" && method == "OnMenuSelect") { // menu 1 = the Edit Skater menu (kEditSkaterMenuId), 0x82651C70
        const auto option = static_cast<int>(arg_number(args, 1));
        if (option == 0 && edit_skater) edit_skater();
        else if (option == 1) { entry_ = Entry::teammate; typed_ = player_name; refresh_entry(); } // ID_TEAM_MANAGEMENT_ENTER_NEW_TEAMMATE_NAME
        else if (option == 2 && import_) import_->open(); // state 68 for the selected slot (+744)
        return AptValue{};
    }
    if (object != "TeamManagement") return std::nullopt;
    const std::string& team = entry_ == Entry::team ? typed_ : team_name_;
    if (method == "GetTeamData") // 825C36B0: [numTeammates, teamName, teamLogoAssetId, assetIds...] (the movie adds '#')
        return array({AptValue::of(1), AptValue::of(team), AptValue::of(logo_asset_.empty() ? std::string("0") : logo_asset_),
                      AptValue::of(portrait_image.empty() ? "0" : "portrait")});
    if (method == "GetSelectedTeammateData") // 825C38F0
        return array({AptValue::of(selected_), AptValue::of(entry_ == Entry::teammate ? typed_ : player_name)});
    if (method == "GetEditSkaterOptions") // 825C39E8: the option ids at 0x83025ECC
        return array({AptValue::of(3), AptValue::of("ID_CAC_EDITSKATER_TITLE"), AptValue::of("ID_TEAM_MANAGEMENT_CHANGE_NAME"), AptValue::of("ID_TEAM_MANAGEMENT_IMPORT_SKATER")});
    if (method == "GetNumTeamLogos") return AptValue::of(static_cast<int>(logos_.size())); // 825C3BA0
    if (method == "GetLogoAssetID") { // 825C3BC0: out of range -> the current logo
        const int i = static_cast<int>(arg_number(args, 0));
        return AptValue::of(i >= 0 && i < static_cast<int>(logos_.size()) ? logos_[static_cast<std::size_t>(i)].asset : logo_asset_);
    }
    if (method == "SelectLogo") { // 825C3C48 -> 0x826524B8: the team takes the logo, UpdateTeamInfo (the grid stays until B)
        const int i = static_cast<int>(arg_number(args, 0));
        if (i >= 0 && i < static_cast<int>(logos_.size())) { logo_asset_ = logos_[static_cast<std::size_t>(i)].asset; save(); queue_state(team_update_info); }
        return AptValue{};
    }
    if (method == "Unlock_GetTeammateToEdit") return AptValue{};
    if (method == "GetNewTeamState" || method == "GetIsUnlockScreenInTransition") return AptValue::of(false);
    return std::nullopt;
}

// ================================================================ Edit Skaters > Import Skater
ImportSkaterScreen::ImportSkaterScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "ImportSkater", {"ImportSkaters"}) {}
void ImportSkaterScreen::on_open() { queue_state(10); } // kState_UpdateSkaters
bool ImportSkaterScreen::on_input(FeInput in) { // ReceiveInput 0x82654270: B pops when nothing is loading
    if (in == FeInput::back) return true;
    update_input(key_of(in));
    return false;
}
std::optional<AptValue> ImportSkaterScreen::native(std::string_view object, std::string_view method, std::span<const AptValue>) {
    if (object != "ImportSkaters") return std::nullopt;
    if (method == "GetSkaters") return array({AptValue::of(0), array({}), array({})}); // [count, names, isHeader]: no other profiles' skaters
    if (method == "IsPreviewPhotoLoaded") return AptValue::of(false);
    if (method == "GetPreviewPhotoAssetId") return AptValue::of("0");
    return std::nullopt;
}

// ================================================================ skate.Park: ParkSetup
ParkSetupScreen::ParkSetupScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "ParkSetup", {"SkatePark"}) {}
void ParkSetupScreen::on_prepare() {
    if (!lots_.empty()) return;
    for (const auto& r : read_records(data_dir / "parks.txt")) {
        if (r[0] == "lot" && r.size() >= 4) lots_.push_back({r[1], r[2], r[3], {}});
        else if (r[0] == "template" && r.size() >= 6 && !lots_.empty()) lots_.back().templates.push_back({r[2], r[3], r[4], r[5]});
    }
    if (lots_.empty()) events.push_back("ParkSetup: no private/menu/parks.txt (run tools/menus/export_menu_data.py)");
}
void ParkSetupScreen::on_open() { bar_ = lot_ = template_ = 0; queue_state(0); } // OnEnter 0x825D1BF8: indices 0, then the refresh
bool ParkSetupScreen::on_input(FeInput in) { // ReceiveInput 0x825D28C0 (the movie has no UpdateInput)
    const int lots = static_cast<int>(lots_.size());
    const int templates = lots ? static_cast<int>(lots_[static_cast<std::size_t>(lot_)].templates.size()) : 0;
    switch (in) {
    case FeInput::back: return true; // PopState
    case FeInput::up: case FeInput::down: bar_ = std::clamp(bar_ + (in == FeInput::down ? 1 : -1), 0, 1); break;
    case FeInput::left: case FeInput::right: {
        const int step = in == FeInput::right ? 1 : -1;
        if (bar_ == 0) { lot_ = std::clamp(lot_ + step, 0, std::max(0, lots - 1)); template_ = 0; } // a lot change resets the template
        else template_ = std::clamp(template_ + step, 0, std::max(0, templates - 1));
        break; // INFERRED: the refresh (vt+52) clamps the indices
    }
    case FeInput::select:
        // IsSelectedParkUnlocked 0x825D2B18 asks the unlock manager for the world's Unlock (type 9); there is no career save, so
        // every park is open (HOST). 0x825D2588 first asks to discard an unsaved park (ID_SKATEPARK_DIRTY_*): none is edited here.
        if (lots && templates && start_park) start_park(lots_[static_cast<std::size_t>(lot_)], lots_[static_cast<std::size_t>(lot_)].templates[static_cast<std::size_t>(template_)]);
        return false;
    default: return false;
    }
    queue_state(0);
    return false;
}
std::optional<AptValue> ParkSetupScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    if (object != "SkatePark") return std::nullopt;
    const Lot* lot = lot_ < static_cast<int>(lots_.size()) ? &lots_[static_cast<std::size_t>(lot_)] : nullptr;
    const Template* tmpl = lot && template_ < static_cast<int>(lot->templates.size()) ? &lot->templates[static_cast<std::size_t>(template_)] : nullptr;
    if (method == "ParkSetup_GetSelectedName") { // 0x825D2D90: 0 the lot, 1 the template (their titles)
        const int which = static_cast<int>(arg_number(args, 0));
        if (which == 0 && lot) return AptValue::of(lot->title);
        if (which == 1 && tmpl) return AptValue::of(tmpl->title);
        return AptValue::of("#");
    }
    if (method == "ParkSetup_GetSelectedThumbnail") return AptValue::of(tmpl ? "fe\\source\\images\\skatepark\\" + tmpl->thumbnail : std::string()); // 0x825D2CC0
    if (method == "ParkSetup_GetSelectedBar") return AptValue::of(bar_);
    if (method == "ParkSetup_IsSelectedParkUnlocked") return AptValue::of(true);
    if (method == "AreWeInSkatePark") return AptValue::of(false);
    return std::nullopt;
}

// ================================================================ Party Play
PartyPlayScreen::PartyPlayScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "PartyPlay", {"FEPartyPlay"}) {}
void PartyPlayScreen::on_prepare() {
    if (!skaters_.empty()) return;
    for (const auto& r : read_records(data_dir / "partyplay.txt")) {
        if (r[0] == "skater" && r.size() >= 3) skaters_.push_back(r[2]);
        else if (r[0] == "location" && r.size() >= 5) {
            const int event = std::atoi(r[1].c_str());
            if (event >= 0 && event < 4) locations_[static_cast<std::size_t>(event)].push_back({r[2], r[3], r[4], r.size() > 5 ? r[5] : std::string()});
        }
    }
    if (skaters_.empty()) events.push_back("PartyPlay: no private/menu/partyplay.txt (run tools/menus/export_menu_data.py)");
}
void PartyPlayScreen::on_open() { // OnEnter 0x8260EAB8: 2 players, editing player 0, every skater index 0, event 0, location 0
    page_ = player_ = event_ = location_ = 0;
    players_ = 2;
    skater_ = {};
    started_ = false;
    queue_state(1); // page 0's setup (0x8260EB78): SelectPlayers
}
bool PartyPlayScreen::on_input(FeInput in) { // ReceiveInput 0x8260F0B8 (the movie's UpdateInput is empty)
    if (started_) return false;
    const auto wrap = [](int value, int count) { return count > 0 ? (value % count + count) % count : 0; };
    const int step = in == FeInput::right || in == FeInput::down ? 1 : -1;
    switch (page_) {
    case 0: // the player count, 2..4 (no wrap)
        if (in == FeInput::select) { page_ = 1; queue_state(3); }
        else if (in == FeInput::back) return true; // restores the saved game mode and pops
        else if ((in == FeInput::left && players_ > 2) || (in == FeInput::right && players_ < 4)) { players_ += step; queue_state(2); }
        break;
    case 1: // each player's skater: up / down the player, left / right the skater (0x8260FBC8 / 0x8260FAB0 skip unusable ones)
        if (in == FeInput::select) { page_ = 2; queue_state(6); }
        else if (in == FeInput::back) { page_ = 0; queue_state(1); }
        else if (in == FeInput::up || in == FeInput::down) { player_ = wrap(player_ + step, players_); queue_state(5); }
        else if (in == FeInput::left || in == FeInput::right) {
            auto& skater = skater_[static_cast<std::size_t>(player_)];
            skater = wrap(skater + step, static_cast<int>(skaters_.size()));
            queue_state(4);
        }
        break;
    case 2: // the event, wrapping over Spot Battle / S.K.A.T.E. / Hall of Meat / 1-Up
        if (in == FeInput::select) { page_ = 3; location_ = 0; queue_state(8); } // 0x82518E50 takes that event's list
        else if (in == FeInput::back) { queue_state(3); page_ = 1; queue_state(3); }
        else if (in == FeInput::left || in == FeInput::right) { event_ = wrap(event_ + step, 4); queue_state(7); }
        break;
    case 3: // the location
        if (in == FeInput::select) {
            // 0x8260EB78 page 4: input stops (+124), the screen fades and 0x8260F838 starts the challenge as GM_PartyPlay.
            if (location_ < static_cast<int>(locations().size())) {
                started_ = true;
                if (start) start(locations()[static_cast<std::size_t>(location_)], players_);
            }
        }
        else if (in == FeInput::back) { page_ = 2; queue_state(6); }
        else if (in == FeInput::left || in == FeInput::right) { location_ = wrap(location_ + step, static_cast<int>(locations().size())); queue_state(9); }
        break;
    default: break;
    }
    return false;
}
std::optional<AptValue> PartyPlayScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    if (object != "FEPartyPlay") return std::nullopt;
    const auto name = [&](int player) -> std::string { // 0x8260FCE0: the marquee's name id, "#" when there are none; -1 = the edited player
        if (skaters_.empty()) return "#";
        const int index = skater_[static_cast<std::size_t>(std::clamp(player < 0 ? player_ : player, 0, 3))];
        return skaters_[static_cast<std::size_t>(std::clamp(index, 0, static_cast<int>(skaters_.size()) - 1))];
    };
    if (method == "GetPlayerCount") return AptValue::of(players_);
    if (method == "GetPlayerIndex") return AptValue::of(player_);
    if (method == "GetPlayerName") return AptValue::of(name(static_cast<int>(arg_number(args, 0))));
    if (method == "GetActivePlayerName") return AptValue::of(name(-1));
    if (method == "GetPartyPlayChallenge") return AptValue::of(event_);
    if (method == "GetPartyPlayLocation") // PartyPlayBackEnd::GetPartyPlayName 0x825BAB78: the challenge's Title
        return AptValue::of(location_ < static_cast<int>(locations().size()) ? locations()[static_cast<std::size_t>(location_)].title : std::string("#Invalid Title"));
    return std::nullopt; // GetPartyPlayLargeImage (SetState 10) is not registered by TU3 and TU3 never sends 10
}

// ================================================================ CommonBrowser: My Parks, skate.Reel My Replays / My Photos
namespace {
constexpr int browser_wait_for_data = 0, browser_update_selected_thumb = 9;
constexpr int browser_window = 8; // MAX_THUMBNAILS (the movie) and the state's window step (0x82621B50)
}
CommonBrowserScreen::CommonBrowserScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "CommonBrowser", {"CommonBrowser"}) {}
AptValue CommonBrowserScreen::global(std::string_view name) {
    static constexpr std::array<std::string_view, 11> kModes{"WaitForData", "OnlineDataReady", "LocalPhotoDataReady", "LocalVideoDataReady",
        "LocalSkateParkDataReady", "SetupFilterTabs", "UpdateSelectedTopTab", "UpdateSelectedBottomTab", "UpdateAvailableSpace",
        "UpdateSelectedMediaThumb", "CareerPhotoDataReady"};
    constexpr std::string_view prefix = "FECommonBrowserMode_";
    if (name.starts_with(prefix))
        for (std::size_t i = 0; i < kModes.size(); ++i) if (name.substr(prefix.size()) == kModes[i]) return AptValue::of(static_cast<int>(i));
    return RetailScreen::global(name);
}
int CommonBrowserScreen::data_ready_mode() const { return content_ == Content::photos ? 2 : content_ == Content::videos ? 3 : 4; }
void CommonBrowserScreen::on_prepare() { // the saved parks, read again on every open (the editor and Save Park write them)
    parks_.clear();
    if (content_ != Content::parks) return; // HOST: the port saves no replays or photos
    for (const auto& r : read_records(data_dir / "parks.txt")) {
        if (r[0] != "lot" || r.size() < 4) continue;
        const auto stem = r[3].starts_with("DIST_") ? r[3].substr(5) : r[3];
        const auto layout = parks_dir / (stem + ".layout"), saved = parks_dir / (stem + ".name");
        std::error_code ec;
        const bool named = std::filesystem::exists(saved, ec);
        if (!named && (!std::filesystem::exists(layout, ec) || std::filesystem::file_size(layout, ec) == 0)) continue;
        // [13] the saved date (0x825B7AF0: gmtime of the save, month / day / year outside Europe)
        const auto& dated = named ? saved : layout;
        const auto written = std::chrono::clock_cast<std::chrono::system_clock>(std::filesystem::last_write_time(dated, ec));
        const std::chrono::year_month_day day{std::chrono::floor<std::chrono::days>(written)};
        char date[32];
        std::snprintf(date, sizeof date, "%u/%u/%d", static_cast<unsigned>(day.month()), static_cast<unsigned>(day.day()), static_cast<int>(day.year()));
        std::string name;
        if (named) std::getline(std::ifstream(saved) >> std::ws, name);
        parks_.push_back({r[1], r[2], r[3], date, name});
    }
}
void CommonBrowserScreen::on_open() { // OnEnter 0x826211F8: selection 0, then the local provider's data arrives
    index_ = window_ = 0;
    queue_state(browser_wait_for_data);
    queue_state(data_ready_mode());
}
bool CommonBrowserScreen::on_input(FeInput in) { // ReceiveInput 0x82621778
    const int count = static_cast<int>(parks_.size());
    int step = 0;
    switch (in) {
    case FeInput::back: return true; // PopState(59)
    case FeInput::up: step = -4; break;
    case FeInput::down: step = 4; break;
    case FeInput::left: step = -1; break;
    case FeInput::right: step = 1; break;
    default: return RetailScreen::on_input(in); // A: the movie's UpdateInput -> OnMediaThumbSelected
    }
    // 0x82621B50 / 0x82621D10: forward stops at the last item, back stays put past the first; a new window of 8 refills the thumbs
    const int next = step > 0 ? std::min(index_ + step, std::max(0, count - 1)) : (index_ + step >= 0 ? index_ + step : index_);
    if (next == index_) return false;
    index_ = next;
    const int window = index_ / browser_window;
    queue_state(window != window_ ? data_ready_mode() : browser_update_selected_thumb);
    window_ = window;
    return false;
}
std::optional<AptValue> CommonBrowserScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    if (object == "Game" && method == "ImageRenderer_MemcardLoad") return AptValue{}; // HOST: no saved screenshots
    if (object != "CommonBrowser") return std::nullopt;
    const int count = static_cast<int>(parks_.size());
    if (method == "GetTitle") // INFERRED: the provider's title (vt+24) is not traced; the crossbar label of the entry
        return AptValue::of(content_ == Content::parks ? "ID_CROSSBAR_MY_PARKS" : content_ == Content::videos ? "ID_CROSSBAR_SKATEREEL_MY_REPLAYS"
                                                                                                                : "ID_CROSSBAR_SKATEREEL_MY_PHOTOS");
    if (method == "GetNumItems" || method == "GetNumItemsForScrollBar") return AptValue::of(count);
    if (method == "GetCurrentMediaThumbIndex") return AptValue::of(index_);
    if (method == "GetCurrentWindowIndex") return AptValue::of(window_);
    if (method == "GetCurrentContentType") return AptValue::of(static_cast<int>(content_)); // 0 photo, 1 video ('reel'), else 'park'
    if (method == "GetMediaThumbData") { // 0x825B7AF0: the fields the movie reads ([2] thumbnail, [5] owner, [9] location, [13] date, [18] park name)
        const int i = static_cast<int>(arg_number(args, 0));
        if (i < 0 || i >= count) return AptValue{};
        const auto& park = parks_[static_cast<std::size_t>(i)];
        const std::string name = !park.name.empty() ? park.name : localize ? utf8(localize(park.title)) : park.title;
        return array({AptValue::of(name), AptValue::of("0.00"), AptValue::of("0"), AptValue::of(0), AptValue::of(false), AptValue::of(""),
                      AptValue::of(0), AptValue::of(""), AptValue::of(0), AptValue::of(park.title), AptValue::of("ID_TAG_NONE"), AptValue::of(""),
                      AptValue::of(""), AptValue::of(park.date), AptValue::of(0), AptValue::of(0), AptValue::of(false), AptValue::of(0.0),
                      AptValue::of(name), AptValue::of(""), AptValue::of(false)});
    }
    if (method == "OnMediaThumbSelected") { // TU3 loads the park (asking first when the current one has unsaved changes)
        const int i = static_cast<int>(arg_number(args, 0));
        if (i >= 0 && i < count && load_park) load_park(parks_[static_cast<std::size_t>(i)]);
        return AptValue{};
    }
    if (method == "GetSelectedTopLevelTabIndex" || method == "GetSelectedBottomLevelTabIndex") return AptValue::of(0);
    if (method == "GetTopLevelTabNames" || method == "GetBottomLevelTabNames" || method == "GetBottomLevelTabIconNames") return array({});
    if (method == "GetSpaceAvailableText") return AptValue::of("");
    if (method == "ShowSelectButton") return AptValue::of(count > 0);
    if (method == "ShouldShowSpaceAvailableText" || method == "ShowDeleteButton" || method == "ShowDeleteBookmarkButton" || method == "ShowBookmarkButton" ||
        method == "ShowUploadButton" || method == "ShowFeatureButton" || method == "ShowPlayerFeatureButton" || method == "IsOnline" ||
        method == "GetIsFromWebKit" || method == "GetHasOnlineContentError")
        return AptValue::of(false); // HOST: no delete (the layout files are the port's saves), nothing online
    if (method == "SignInToOnline" || method == "OnMediaThumbDelete" || method == "OnMediaThumbUpload" || method == "OnMediaThumbBookmark" ||
        method == "OnMediaThumbFeature")
        return AptValue{};
    return std::nullopt;
}

// ================================================================ The keyboard stand-in (popup/sk8popup)
TextEntryPopup::TextEntryPopup(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "Popup", {"Popup"}) {}
void TextEntryPopup::on_open() { // SetState 0: Refresh (the description and the button row)
    text_ = initial_text ? initial_text() : std::string();
    if (text_.size() > max_length) text_.resize(max_length);
    queue_state(0);
    // The movie hides its clip in the constructor; the popup manager shows it with ScreenManager.ShowScreen(id, 'true')
    // (screenmanager.apt 0x678: the loaded clip's _visible), which the port does here.
    if (auto* p = player()) p->root().set_visible(true);
}
void TextEntryPopup::type(char c) {
    if (!entering() || text_.size() >= max_length || !std::isalnum(static_cast<unsigned char>(c)) && c != ' ') return; // eAlphaNumeric
    text_ += c;
    queue_state(1);
}
void TextEntryPopup::erase() {
    if (!entering() || text_.empty()) return;
    text_.pop_back();
    queue_state(1);
}
bool TextEntryPopup::on_input(FeInput in) {
    if (in == FeInput::select) { // the keyboard's accept (an empty name keeps the old one)
        if (accepted && !text_.empty()) accepted(text_);
        return true;
    }
    return in == FeInput::back; // cancel
}
std::optional<AptValue> TextEntryPopup::native(std::string_view object, std::string_view method, std::span<const AptValue>) {
    if (object != "Popup") return std::nullopt;
    if (method == "GetDescription") { // one line: the movie spaces its rows by body.maxscroll, 1 for an autosized field here
        const std::string title = localize ? utf8(localize(title_id)) : title_id;
        return AptValue::of("#" + title + ": " + text_ + "_");
    }
    if (method == "GetNumOptions") return AptValue::of(1); // one option: the A button reads Continue
    if (method == "GetOption") return AptValue::of("ID_COMMON_CONTINUE");
    if (method == "IsPopupCancelable") return AptValue::of(true);
    return std::nullopt;
}

// Create-A-Skater: assets/src/create_skater.cpp.

// ================================================================ skate.Park editor (object dropper)
namespace {
// FEObjectDropperScreenMode_* (registered from the 30-name table at 0x8302C440; INFERRED: value = index).
enum DropperState {
    dropper_free_cam = 0, dropper_catalog = 1, dropper_manipulate = 2, dropper_refresh = 3, dropper_next_category = 4, dropper_previous_category = 5,
    dropper_next_sub = 6, dropper_previous_sub = 7, dropper_next_item = 8, dropper_previous_item = 9, dropper_refresh_info = 27,
    dropper_goto_subs = 28, dropper_goto_items = 29};
std::string upper(std::string s) { for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }
} // namespace
const ParkEditModel::Item* ParkEditModel::current_item() const {
    if (super_index < 0 || static_cast<std::size_t>(super_index) >= supers.size()) return nullptr;
    const auto& subs = supers[static_cast<std::size_t>(super_index)].subs;
    if (sub_index < 0 || static_cast<std::size_t>(sub_index) >= subs.size()) return nullptr;
    const auto& items = subs[static_cast<std::size_t>(sub_index)].items;
    return item_index >= 0 && static_cast<std::size_t>(item_index) < items.size() ? &items[static_cast<std::size_t>(item_index)] : nullptr;
}
ObjectDropperScreen::ObjectDropperScreen(std::shared_ptr<const AptMovieContext> movie, ParkEditModel& model)
    : RetailScreen(std::move(movie), "ObjectDropper", {"SkatePark"}), model_(model) {}
AptValue ObjectDropperScreen::global(std::string_view name) {
    // The state registers its 30 mode names (table 0x8302C440, FrontEnd vt+28 in 0x825C79B0) as globals; INFERRED value = index.
    static constexpr std::array<std::string_view, 30> kModes{"FreeCam", "Catalog", "Manipulate", "Refresh", "NextCategory", "PreviousCategory",
        "NextSubCategory", "PreviousSubCategory", "NextItem", "PreviousItem", "NextType", "PreviousType", "SnapObject", "MoveOnLockedAxis",
        "RotateObject", "GroupSelect", "HideSelection", "ShowSelection", "Delete", "RefreshFengShui", "EnableUI", "DisableUI", "RefreshDuplicate",
        "RefreshFineTune", "RefreshSize", "ShowLockAxis", "ShowRotate", "RefreshInfo", "GotoSubCategories", "GotoItems"};
    constexpr std::string_view prefix = "FEObjectDropperScreenMode_";
    if (name.starts_with(prefix))
        for (std::size_t i = 0; i < kModes.size(); ++i) if (name.substr(prefix.size()) == kModes[i]) return AptValue::of(static_cast<int>(i));
    return RetailScreen::global(name);
}
void ObjectDropperScreen::on_prepare() {
    if (!model_.supers.empty()) return;
    for (const auto& r : read_records(data_dir / "park_catalog.txt")) {
        if (r[0] == "super" && r.size() >= 4) model_.supers.push_back({r[1], r[2], r[3], {}});
        else if (r[0] == "sub" && r.size() >= 5 && !model_.supers.empty()) model_.supers.back().subs.push_back({r[2], r[3], r[4], {}});
        else if (r[0] == "item" && r.size() >= 4)
            for (auto& s : model_.supers) for (auto& sub : s.subs) if (sub.name == r[1]) sub.items.push_back({r[2], r[3]});
    }
    if (model_.supers.empty()) events.push_back("ObjectDropper: no private/menu/park_catalog.txt (run tools/park/convert_park_objects.py, then tools/menus/export_menu_data.py)");
}
void ObjectDropperScreen::on_open() {
    model_.mode = ParkEditModel::Mode::free_cam;
    model_.held.clear();
    model_.cursor.reset();
    queue_state(dropper_free_cam);
}
bool ObjectDropperScreen::on_input(FeInput in) {
    using Mode = ParkEditModel::Mode;
    auto& m = model_;
    const int supers = static_cast<int>(m.supers.size());
    const int subs = supers ? static_cast<int>(m.supers[static_cast<std::size_t>(m.super_index)].subs.size()) : 0;
    const int items = subs ? static_cast<int>(m.supers[static_cast<std::size_t>(m.super_index)].subs[static_cast<std::size_t>(m.sub_index)].items.size()) : 0;
    const auto wrap = [](int v, int n) { return n > 0 ? ((v % n) + n) % n : 0; };
    switch (m.mode) {
    case Mode::free_cam: // the HUD's hints: X / A new object (the catalogue), Y deletes the object nearest the cursor, B leaves
        if (in == FeInput::back) return true;
        if (in == FeInput::select && m.pick_available) { m.pick_request = true; m.mode = Mode::manipulate; queue_state(dropper_manipulate); return false; }
        if (in == FeInput::select || in == FeInput::option) { m.mode = Mode::catalog; m.selecting_sub = true; queue_state(dropper_catalog); }
        if (in == FeInput::legend) m.delete_request = true;
        return false;
    case Mode::catalog:
        if (in == FeInput::tab_next || in == FeInput::tab_previous) { // LB / RB: the super category tabs
            m.super_index = wrap(m.super_index + (in == FeInput::tab_next ? 1 : -1), supers);
            m.sub_index = m.item_index = 0;
            m.selecting_sub = true;
            queue_state(in == FeInput::tab_next ? dropper_next_category : dropper_previous_category);
        } else if (in == FeInput::up || in == FeInput::down) {
            const int step = in == FeInput::down ? 1 : -1;
            if (m.selecting_sub) { m.sub_index = wrap(m.sub_index + step, subs); m.item_index = 0; queue_state(step > 0 ? dropper_next_sub : dropper_previous_sub); }
            else { m.item_index = wrap(m.item_index + step, items); queue_state(step > 0 ? dropper_next_item : dropper_previous_item); }
        } else if (in == FeInput::select) {
            if (m.selecting_sub) { if (items) { m.selecting_sub = false; m.item_index = 0; queue_state(dropper_goto_items); } }
            else if (const auto* item = m.current_item()) { m.held = item->asset; m.yaw = 0.f; m.distance = 4.f; m.mode = Mode::manipulate; queue_state(dropper_manipulate); }
        } else if (in == FeInput::back) {
            if (!m.selecting_sub) { m.selecting_sub = true; queue_state(dropper_goto_subs); }
            else { m.mode = Mode::free_cam; queue_state(dropper_free_cam); }
        }
        return false;
    case Mode::manipulate: // HOST: left / right turn 45 degrees, up / down move it 0.5 m, A places
        if (in == FeInput::left || in == FeInput::right) m.yaw += (in == FeInput::right ? -1.f : 1.f) * 0.785398163f;
        else if (in == FeInput::up || in == FeInput::down) m.distance = std::clamp(m.distance + (in == FeInput::up ? 0.5f : -0.5f), 1.f, 20.f);
        else if (in == FeInput::select) { m.place_request = true; m.mode = Mode::free_cam; queue_state(dropper_free_cam); }
        else if (in == FeInput::back || in == FeInput::option) { m.held.clear(); m.mode = Mode::catalog; queue_state(dropper_catalog); } // B / X: another object
        else if (in == FeInput::legend) { m.held.clear(); m.mode = Mode::free_cam; queue_state(dropper_free_cam); }             // Y: drop it
        return false;
    }
    return false;
}
std::optional<AptValue> ObjectDropperScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    if (object != "SkatePark") return std::nullopt;
    auto& m = model_;
    const auto* super = m.super_index >= 0 && static_cast<std::size_t>(m.super_index) < m.supers.size() ? &m.supers[static_cast<std::size_t>(m.super_index)] : nullptr;
    const auto* sub = super && m.sub_index >= 0 && static_cast<std::size_t>(m.sub_index) < super->subs.size() ? &super->subs[static_cast<std::size_t>(m.sub_index)] : nullptr;
    const auto* item = m.current_item();
    const auto category_id = [](const std::string& label) { return "ID_SKATEPARK_CATEGORY_" + upper(label); };
    const auto item_name = [&](const std::string& name) { // "ID_SKATEPARK_OBJECT_" + name when the table has it, else the recipe name (HOST)
        const auto id = "ID_SKATEPARK_OBJECT_" + upper(name);
        return localize && localize(id) != std::u16string(id.begin(), id.end()) ? id : "#" + name;
    };
    if (method == "IsWorldSpawner" || method == "IsSpawnerPresent" || method == "IsFengShuiShowingWarning" || method == "IsDuplicateModeAllowed" ||
        method == "IsDuplicateModeEnabled" || method == "IsFineTuneModeEnabled" || method == "IsItemSelected" || method == "IsAnyItemHighlightedSelected" ||
        method == "GetCurrentSnapState" || method == "GetCurrentCollisionState" || method == "GetCurrentInvertXAxisState" || method == "GetCurrentInvertYAxisState" ||
        method == "IsCollisionUnlocked" || method == "AreWeInSkatePark")
    {
        if (method == "IsWorldSpawner") return AptValue::of(m.world_spawner);
        if (method == "AreWeInSkatePark") return AptValue::of(!m.world_spawner);
        return AptValue::of(method == "GetCurrentCollisionState");
    }
    if (method == "IsUIEnabled" || method == "IsCursorVisible" || method == "IsObjectDropperEnabled") return AptValue::of(true);
    if (method == "GetSuperCategories" || method == "GetTopLevelIconTabs") {
        std::vector<AptValue> out;
        for (const auto& s : m.supers) out.push_back(AptValue::of(method == "GetTopLevelIconTabs" ? s.icon : category_id(s.label)));
        return array(std::move(out));
    }
    if (method == "GetCurrentSuperCategoryIndex") return AptValue::of(m.super_index);
    if (method == "GetSubCategories" || method == "GetBottomLevelIconTabs") {
        std::vector<AptValue> out;
        if (super) for (const auto& s : super->subs) out.push_back(AptValue::of(method == "GetBottomLevelIconTabs" ? s.icon : category_id(s.label)));
        return array(std::move(out));
    }
    if (method == "GetNumSubCategories") return AptValue::of(super ? static_cast<int>(super->subs.size()) : 0);
    if (method == "GetCurrentSubCategoryIndex") return AptValue::of(m.sub_index);
    if (method == "GetSubCategoryName") {
        const auto i = static_cast<std::size_t>(std::max(0.0, arg_number(args, 0)));
        return AptValue::of(super && i < super->subs.size() ? category_id(super->subs[i].label) : std::string("#"));
    }
    if (method == "GetSubCategoryDescription") return AptValue::of("#");
    if (method == "GetTotalItemsUnlockedForSubCategory") {
        const auto i = static_cast<std::size_t>(std::max(0.0, arg_number(args, 0)));
        return AptValue::of(super && i < super->subs.size() ? static_cast<int>(super->subs[i].items.size()) : 0);
    }
    if (method == "IsSelectingSubCategory") return AptValue::of(m.selecting_sub);
    if (method == "GetItems" || method == "GetItemsUnlocked" || method == "GetItemsNewlyUnlocked") {
        std::vector<AptValue> out;
        if (sub) for (const auto& i : sub->items) {
            if (method == "GetItems") out.push_back(AptValue::of(item_name(i.name)));
            else out.push_back(AptValue::of(method == "GetItemsUnlocked")); // every object open (no career save)
        }
        return array(std::move(out));
    }
    if (method == "GetCurrentItemIndex") return AptValue::of(m.item_index);
    if (method == "GetCurrentItemName") return AptValue::of(item ? item_name(item->name) : std::string("#"));
    if (method == "GetCurrentItemSizeInfo" || method == "GetUnlockString") return AptValue::of("#");
    if (method == "GetSize") return AptValue::of(1);
    if (method == "GetStyle") return AptValue::of("invalid");
    if (method == "GetColour") return array({AptValue::of(1.0), AptValue::of(1.0), AptValue::of(1.0)});
    if (method == "IsCurrentItemTerrain") return AptValue::of(!m.world_spawner && super && super->name != "dmo1");
    if (method == "GetCurrentCursorSpeed") return AptValue::of(5);
    if (method == "ItemSelectionReady") return AptValue{};
    if (method.starts_with("QuickMenu_")) return AptValue::of(false);
    return std::nullopt;
}

// ================================================================ On Screen Help HUDs
ManualMeterHud::ManualMeterHud(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "ManualMeter", {}) { waits_for_intro_ = false; }
void ManualMeterHud::set_enabled(bool on) {
    if (on == enabled_ || !is_open()) return;
    enabled_ = on;
    set_state(on ? 7 : 6);
    sent_ = -1;
}
void ManualMeterHud::feed(float balance, bool in_manual, bool on_ground, double dt) {
    if (!enabled_ || !is_open()) return;
    const float magnitude = std::fabs(balance);
    int state = 0; // producer 0x8255E080
    if (in_manual) {
        if (magnitude < 0.9f) {
            if (state_ == 0 || state_ == 3) { state = 1; timer_ = 0.0; }
            else if (state_ == 1) { timer_ += dt; state = timer_ > 0.2 ? 2 : 1; } // accumulates 1/60 s per tick; > 0.2 s -> 2
            else state = state_;
        }
    } else if (on_ground && magnitude > 0.f && magnitude < 0.9f) state = 3;
    if (state != 1) timer_ = 0.0;
    state_ = state;
    int screen_state = 1; // Tick 0x8266A310
    if (state == 1) screen_state = balance >= 0.f ? 4 : 2;     // TailRollover / NoseRollover
    else if (state >= 2) screen_state = balance >= 0.f ? 5 : 3; // TailOn / NoseOn
    if (screen_state != sent_) { set_state(screen_state); sent_ = screen_state; }
    // _global.MeterForManualing.Update(String(int(balance * 100))) (native call index 56)
    const AptValue value[] = {AptValue::of(std::to_string(static_cast<int>(balance * 100.f)))};
    if (player()) { if (const auto meter = player()->global_member("MeterForManualing"); meter.kind == AptValue::Kind::object) player()->call_method(meter, "Update", value); }
}

TrickAnalyzerHud::TrickAnalyzerHud(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "TrickAnalyzer", {"HUDComponents"}) { waits_for_intro_ = false; }
std::string TrickAnalyzerHud::gesture_name(int input) { return input > 0 && input < static_cast<int>(kGestures.size()) ? kGestures[static_cast<std::size_t>(input)] : ""; }
void TrickAnalyzerHud::set_enabled(bool on) {
    if (on == enabled_ || !is_open()) return;
    enabled_ = on;
    set_state(on ? 1 : 2);
    // mTrickAnalyzer is the native `trickanalyzer` custom control (_type, stream 3728): the component draws the stick trail
    // there (0x82669A08) instead of the clip's placeholder rectangle. The trail is not drawn here, so neither is the placeholder.
    if (auto* control = player() ? player()->root().find("mTrickAnalyzer") : nullptr) control->for_each_child([](AptInstance& c) { c.set_visible(false); });
    if (on && pending_) { set_state(3); pending_ = false; }
}
void TrickAnalyzerHud::show_trick(std::string gesture, bool regular) {
    gesture_ = std::move(gesture);
    regular_ = regular;
    pending_ = true;
    if (enabled_ && is_open()) { set_state(3); pending_ = false; } // the native stick trail (render 0x82669A08) is not drawn: the gesture shows at once
}
std::optional<AptValue> TrickAnalyzerHud::native(std::string_view object, std::string_view method, std::span<const AptValue>) {
    if (object == "HUDComponents" && method == "TrickAnalyzer_GetTrickData") return array({AptValue::of(gesture_), AptValue::of(regular_)}); // 0x82663350
    return std::nullopt;
}

} // namespace skate3::assets
