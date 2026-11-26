// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== menu search ==== HOST (PC addition; the user, 2026-11-25: "a key you press then it brings up the input thing lets you type,
// and then a key to clear the search too"): a list screen whose rows the player can search. PauseMenuHost opens its text entry over
// the screen (Tab), hands the accepted words here and clears them (Backspace). A row is kept when every word is in its shown text
// (case ignored). The screens: the Challenge Map (challenge_map.hpp; a category is kept whole when its own name matches, else with
// the rows under it that match), the Music Player's song list (pause_submenus.hpp) and Edit Skater's item lists (create_skater.hpp).
// The helpers are defined in challenge_map.cpp.
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

class MenuSearch {
public:
    virtual ~MenuSearch() = default;
    virtual const std::string& search() const = 0; // the words in force ("" = none)
    virtual void set_search(std::string words) = 0; // "" clears
    // Whether the screen has a list to search right now (Edit Skater: only on its item lists, with no popup up).
    virtual bool searchable() const { return true; }
};
// The words of a search (lower case, split at spaces) and whether `shown` holds every one of them.
std::vector<std::u16string> search_words(std::string_view words);
bool search_matches(std::u16string_view shown, const std::vector<std::u16string>& words);

} // namespace skate3::assets
