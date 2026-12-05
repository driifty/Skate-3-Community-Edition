// ==== Party Play setup ==== Units for assets::PartyPlaySetupScreen (party_play_setup.hpp): the one settings page after the Challenge
// Map pick. The rows and their order, the cursor (dim players passed over), the values and their limits, what Start hands over, the
// Better Party Play rows (difficulty / cutscenes saved with the mod's keys, a 1-Up's round), B and A on Challenge going back to the
// map, and the picks a later page of the same process gets back (Change Settings).
#include "skate3/assets/party_play_setup.hpp"

#include <algorithm>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

namespace sa = skate3::assets;
using In = sa::FeInput;

namespace {
unsigned checks{};
void require(bool b, const std::string& message) { ++checks; if (!b) throw std::runtime_error(message); }

struct Store { std::map<std::string, std::string> values; };

// A page with two Spot Battles, a S.K.A.T.E. and a 1-Up of 3 rounds, three marquee skaters, the mod's storage in `store`.
void wire(sa::PartyPlaySetupScreen& s, Store& store, std::optional<sa::PartyPlaySetupScreen::Start>& started) {
    s.load_skaters = [] { return std::vector<sa::PartyPlaySetupScreen::Skater>{{"john_rattray", "#John Rattray"}, {"mike_carroll", "#Mike Carroll"}, {"pat_duffy", "#Pat Duffy"}}; };
    s.load_locations = [] {
        std::array<std::vector<sa::PartyPlaySetupScreen::Location>, 4> out;
        out[0] = {{"ots_univ_01_ol", "#Wrong Hole", "DIST_University", "1,2,3", std::nullopt}, {"ots_dwtn_10_ol", "#The Wall", "DIST_DownTown", "4,5,6", std::nullopt}};
        out[1] = {{"skate_dwtn_01", "#Plaza", "DIST_DownTown", "7,8,9", std::nullopt}};
        out[3] = {{"1up_univ_01", "#Pool", "DIST_University", "1,1,1", std::nullopt}};
        return out;
    };
    s.text = [](std::string_view id) {
        if (id == "ID_MAP_FILTER_CHALLENGETYPES_SPOTBATTLE") return std::string("Spot Battle");
        if (id == "ID_MAP_FILTER_CHALLENGETYPES_1UP") return std::string("1-Up");
        if (id == "ID_PARTY_PLAYER_PLAYER") return std::string("Player {0:d}");
        if (id == "ID_PARTY_PLAY_ROUND") return std::string("Round {0:d}");
        return std::string(id);
    };
    s.load_saved = [&store] {
        sa::PartyPlaySetupScreen::Saved out;
        if (const auto it = store.values.find("difficulty"); it != store.values.end()) out.difficulty = std::stoi(it->second.substr(2));
        if (const auto it = store.values.find("cutscenes"); it != store.values.end()) out.cutscenes = it->second == "b:1";
        for (int p = 0; p < 4; ++p) if (const auto it = store.values.find("name" + std::to_string(p + 1)); it != store.values.end()) out.names[static_cast<std::size_t>(p)] = it->second.substr(2);
        return out;
    };
    s.save_number = [&store](const std::string& k, int v) { store.values[k] = "n:" + std::to_string(v); };
    s.save_flag = [&store](const std::string& k, bool v) { store.values[k] = v ? "b:1" : "b:0"; };
    s.save_text = [&store](const std::string& k, const std::string& v) { if (v.empty()) store.values.erase(k); else store.values[k] = "s:" + v; };
    s.round_count = [](const std::string& c) { return c == "1up_univ_01" ? 3 : 0; };
    s.start = [&started](const sa::PartyPlaySetupScreen::Start& st) { started = st; };
}
const sa::SettingsGridCell& cell(const sa::SettingsGrid& g, const std::string& title) {
    for (const auto& c : g.cells) if (c.title == title) return c;
    throw std::runtime_error("no cell " + title);
}
bool has(const sa::SettingsGrid& g, const std::string& title) {
    return std::any_of(g.cells.begin(), g.cells.end(), [&](const auto& c) { return c.title == title; });
}
} // namespace

int main() {
    try {
        // ---- TU3's own Party Play (the mod off): 2..4 players, no mod rows
        {
            sa::PartyPlaySetupScreen::forget();
            sa::PartyPlaySetupScreen s;
            Store store;
            std::optional<sa::PartyPlaySetupScreen::Start> started;
            wire(s, store, started);
            require(!s.choose(2, 0) && !s.choose(0, 5), "an empty event / a row past its list is no pick");
            require(s.choose(0, 1) && s.location() && s.location()->challenge == "ots_dwtn_10_ol", "the map's pick");
            s.open();
            require(s.is_open() && s.players() == 2, "TU3's OnEnter: two players");
            auto g = s.grid();
            require(g.columns == 2 && g.title == "Party Play", "a two-column page");
            require(cell(g, "Challenge").value == "Spot Battle: The Wall", "the challenge row names the event and the spot");
            require(!has(g, "Difficulty") && !has(g, "Cutscenes") && !has(g, "Round"), "no mod rows with the mod off");
            require(cell(g, "Players").selected && s.selected_row() == "players", "the cursor starts on Players");
            require(!cell(g, "Player 1").disabled && !cell(g, "Player 2").disabled && cell(g, "Player 3").disabled && cell(g, "Player 4").disabled,
                    "players past the count are dim");
            require(cell(g, "Player 3").value == "Not playing" && cell(g, "Player 1").value == "John Rattray", "the skater under each player");
            require(cell(g, "Challenge").column == 0 && cell(g, "Start Party Play").column == 0 && cell(g, "Player 1").column == 1 &&
                    cell(g, "Player 4").line == 3, "the party on the left, the players on the right");
            s.input(In::left);
            require(s.players() == 2, "no fewer than two players without the mod");
            s.input(In::right); s.input(In::right); s.input(In::right);
            require(s.players() == 4, "no more than four players");
            s.input(In::left); s.input(In::left);
            require(s.players() == 2, "back to two");
            s.input(In::down);
            require(s.selected_row() == "start", "Start after Players");
            s.input(In::down);
            require(s.selected_row() == "player1", "then down the players' column");
            s.input(In::right);
            require(s.recipes() == std::vector<std::string>({"mike_carroll", "john_rattray"}), "right steps the skater");
            s.input(In::left); s.input(In::left);
            require(s.recipes().front() == "pat_duffy", "the skaters wrap");
            s.input(In::select);
            require(s.recipes().front() == "john_rattray", "A steps on to the next skater without the mod");
            s.input(In::down); s.input(In::down);
            require(s.selected_row() == "player2", "a dim player is passed over (no row after player 2)");
            g = s.grid();
            require(g.hints.size() == 2 && g.hints[0].second == "Change" && g.hints[1].second == "Back", "the buttons on a player row");
            s.input(In::up); s.input(In::up);
            require(s.selected_row() == "start", "up again");
            require(s.grid().hints[0].second == "Start", "A starts on the Start row");
            s.input(In::select);
            require(started && started->location.challenge == "ots_dwtn_10_ol" && started->event == 0 && started->players == 2, "Start hands over the challenge");
            require(started->recipes == std::vector<std::string>({"john_rattray", "john_rattray"}) && started->difficulty == -1 && started->round == 0 &&
                    started->cutscenes == -1, "the skaters, and no mod choices");
            require(!s.input(In::up) && s.input(In::back), "B goes back to the map");
            s.input(In::up);
            require(s.selected_row() == "challenge" && s.input(In::select), "A on Challenge goes back to the map too");
            s.close();
            require(!s.is_open(), "closed");

            // ---- the same process later (Change Settings at a party's end): the picks come back on a new page
            sa::PartyPlaySetupScreen again;
            std::optional<sa::PartyPlaySetupScreen::Start> started_again;
            wire(again, store, started_again);
            again.prepare();
            require(again.chosen() && again.chosen()->first == 0 && again.location()->challenge == "ots_dwtn_10_ol", "the challenge is kept");
            again.open();
            require(again.players() == 2 && again.recipes() == std::vector<std::string>({"john_rattray", "john_rattray"}) && again.selected_row() == "challenge",
                    "the players, their skaters and the row are kept");
        }
        // ---- Better Party Play: 1 to 4 players, The Legend first, the mod's settings on the page
        {
            sa::PartyPlaySetupScreen::forget();
            sa::PartyPlaySetupScreen s;
            Store store;
            store.values["difficulty"] = "n:1";
            store.values["cutscenes"] = "b:0";
            store.values["name2"] = "s:Alex";
            std::optional<sa::PartyPlaySetupScreen::Start> started;
            wire(s, store, started);
            s.party_plus = true;
            require(s.choose(3, 0), "a 1-Up");
            s.open();
            auto g = s.grid();
            require(s.players() == 1 && cell(g, "Player 1").value == "The Legend", "one player, The Legend first");
            require(has(g, "Alex") && cell(g, "Alex").line == 1 && cell(g, "Player 3").disabled, "a saved name stands for Player 2");
            require(cell(g, "Difficulty").value == "Normal" && cell(g, "Cutscenes").value == "Off" && cell(g, "Round").value == "All Rounds",
                    "the saved difficulty and cutscenes, the 1-Up's round");
            require(cell(g, "Challenge").value == "1-Up: Pool", "the 1-Up's row");
            s.input(In::left);
            require(s.players() == 1, "no fewer than one player with the mod");
            s.input(In::down);
            require(s.selected_row() == "difficulty", "Difficulty after Players");
            s.input(In::right); s.input(In::right);
            require(store.values["difficulty"] == "n:0" && s.grid().cells[2].value == "Easy", "Hardcore wraps to Easy, saved as the mod's number");
            s.input(In::down);
            require(s.selected_row() == "round", "Round after Difficulty");
            s.input(In::left);
            require(cell(s.grid(), "Round").value == "Round 3", "the round wraps back to the last");
            s.input(In::down);
            s.input(In::select);
            require(store.values["cutscenes"] == "b:1" && cell(s.grid(), "Cutscenes").value == "On", "A switches the cutscenes, saved as the mod's flag");
            // ==== Better Party Play ==== the 3-2-1 (off by default) and the ready screen (on by default), saved as the mod's flags
            require(cell(s.grid(), "3-2-1 Countdown").value == "Off" && cell(s.grid(), "Press A to Start").value == "On", "the 3-2-1 off, Press A on by default");
            s.input(In::down);
            require(s.selected_row() == "countdown", "3-2-1 Countdown after Cutscenes");
            s.input(In::select);
            require(store.values["countdown"] == "b:1" && cell(s.grid(), "3-2-1 Countdown").value == "On", "A keeps the 3-2-1, saved as the mod's flag");
            s.input(In::down);
            require(s.selected_row() == "press_a", "Press A to Start after the 3-2-1");
            s.input(In::right);
            require(store.values["press_a"] == "b:0" && cell(s.grid(), "Press A to Start").value == "Off", "right switches the ready screen off, saved");
            s.input(In::down); s.input(In::down);
            require(s.selected_row() == "player1" && s.grid().hints[0].second == "Rename", "A renames a player with the mod");
            s.input(In::select); // no popup movie in a unit test: nothing opens
            require(std::find(s.events.begin(), s.events.end(), "PartyPlaySetup: no popup/sk8popup movie, the name cannot be typed") != s.events.end(),
                    "the name needs the entry popup");
            s.input(In::up); s.input(In::select);
            require(started && started->players == 1 && started->recipes == std::vector<std::string>({"player"}) && started->difficulty == 0 &&
                    started->round == 3 && started->cutscenes == 1, "Start hands over the mod's choices");
            s.close();
            // a Spot Battle with the mod: Infinite Rounds (no Round row), Start hands over round -1 when it is on
            require(s.choose(0, 0), "a Spot Battle");
            s.open();
            g = s.grid();
            require(has(g, "Infinite Rounds") && !has(g, "Round") && cell(g, "Infinite Rounds").value == "Off", "a Spot Battle's Infinite Rounds row, off at first");
            for (int k = 0; k < 8; ++k) s.input(In::up);
            for (int k = 0; k < 8 && s.selected_row() != "endless"; ++k) s.input(In::down);
            require(s.selected_row() == "endless", "Infinite Rounds after Difficulty");
            s.input(In::select);
            require(cell(s.grid(), "Infinite Rounds").value == "On", "A switches Infinite Rounds");
            s.input(In::down); s.input(In::down); s.input(In::down); s.input(In::down); // Cutscenes, 3-2-1 Countdown, Press A to Start
            require(s.selected_row() == "start", "Start after Press A to Start");
            started.reset();
            s.input(In::select);
            require(started && started->event == 0 && started->round == -1, "Start hands over Infinite Rounds as round -1");
            s.close();
            // a Spot Battle has no Round row, and the mod switched off drops The Legend and the mod rows
            require(s.choose(0, 0), "another pick");
            s.party_plus = false;
            s.open();
            g = s.grid();
            require(!has(g, "Round") && !has(g, "Difficulty") && !has(g, "Infinite Rounds") && s.players() == 2 && cell(g, "Player 1").value == "John Rattray", "the mod off again");
        }
        std::cout << "party_play_setup: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "party_play_setup FAILED after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
