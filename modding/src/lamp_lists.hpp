// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Graphics Overhaul's street lamp lists, one per district, compiled into the game from modding/data/lamps/<District>.txt
// (modding/cmake/embed_lamps.cmake writes lamp_lists.cpp in the build folder; a list's lines are the file's lines).

namespace skate3::modding::data {

struct LampList {
    const char* district;       // the file's name without ".txt": the map's name ("University")
    const char* const* lines;
    unsigned count;
};
extern const LampList lamp_lists[];
extern const unsigned lamp_list_count;

} // namespace skate3::modding::data
