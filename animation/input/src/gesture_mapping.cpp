// Gesture catalog and trick mapping: skate-game input/{gesture_catalog,
// gesture_mapping,gesture_mapping_data}.rs. Provenance: RECOVERED per
// reference. The table below is a mechanical transcription of
// gesture_mapping_data.rs (TU3 82B98F70 records, all 270 map inserts);
// each row is (gesture key, normal intent, mirrored intent, dark-catch category).
#include "skate3/anim/input/gesture.hpp"
#include <stdexcept>

namespace skate3::anim::input {

namespace {
// TABLES[0] (Group::Square), 30 rows.
constexpr GestureMappingRow table_0[] = {
    {"Ollie", "Ollie", "Ollie", 1},
    {"PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"FSPopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"VarialKickflip", "VarialKickflip", "VarialHeelflip", 1},
    {"VarialHeelflip", "VarialHeelflip", "VarialKickflip", 2},
    {"Hardflip", "Hardflip", "InwardHeelflip", 1},
    {"InwardHeelflip", "InwardHeelflip", "Hardflip", 2},
    {"360PopShuvit", "360PopShuvit", "FS360PopShuvit", 1},
    {"FS360PopShuvit", "FS360PopShuvit", "360PopShuvit", 2},
    {"360Flip", "360Flip", "Laserflip", 0},
    {"Laserflip", "Laserflip", "360Flip", 0},
    {"360Hardflip", "360Hardflip", "360InwardHeelflip", 0},
    {"360InwardHeelflip", "360InwardHeelflip", "360Hardflip", 0},
    {"Kickflip", "Kickflip", "Heelflip", 0},
    {"Heelflip", "Heelflip", "Kickflip", 0},
    {"Nollie", "Nollie", "Nollie", 3},
    {"N_PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"N_FSPopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"N_VarialKickflip", "N_VarialKickflip", "N_VarialHeelflip", 3},
    {"N_VarialHeelflip", "N_VarialHeelflip", "N_VarialKickflip", 4},
    {"N_Hardflip", "N_Hardflip", "N_InwardHeelflip", 3},
    {"N_InwardHeelflip", "N_InwardHeelflip", "N_Hardflip", 4},
    {"N_360PopShuvit", "N_360PopShuvit", "N_FS360PopShuvit", 3},
    {"N_FS360PopShuvit", "N_FS360PopShuvit", "N_360PopShuvit", 4},
    {"N_360Flip", "N_360Flip", "N_Laserflip", 0},
    {"N_Laserflip", "N_Laserflip", "N_360Flip", 0},
    {"N_360Hardflip", "N_360Hardflip", "N_360InwardHeelflip", 0},
    {"N_360InwardHeelflip", "N_360InwardHeelflip", "N_360Hardflip", 0},
    {"N_Kickflip", "N_Kickflip", "N_Heelflip", 0},
    {"N_Heelflip", "N_Heelflip", "N_Kickflip", 0},
};
// TABLES[1] (Group::Nose), 30 rows.
constexpr GestureMappingRow table_1[] = {
    {"Nollie", "Nollie", "Nollie", 3},
    {"N_PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"N_FSPopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"N_VarialKickflip", "N_VarialKickflip", "N_VarialHeelflip", 3},
    {"N_VarialHeelflip", "N_VarialHeelflip", "N_VarialKickflip", 4},
    {"N_Hardflip", "N_Hardflip", "N_InwardHeelflip", 3},
    {"N_InwardHeelflip", "N_InwardHeelflip", "N_Hardflip", 4},
    {"N_360PopShuvit", "N_360PopShuvit", "N_FS360PopShuvit", 3},
    {"N_FS360PopShuvit", "N_FS360PopShuvit", "N_360PopShuvit", 4},
    {"N_360Flip", "N_360Flip", "N_Laserflip", 0},
    {"N_Laserflip", "N_Laserflip", "N_360Flip", 0},
    {"N_360Hardflip", "N_360Hardflip", "N_360InwardHeelflip", 0},
    {"N_360InwardHeelflip", "N_360InwardHeelflip", "N_360Hardflip", 0},
    {"N_Kickflip", "N_Kickflip", "N_Heelflip", 0},
    {"N_Heelflip", "N_Heelflip", "N_Kickflip", 0},
    {"Ollie", "Nollie", "Nollie", 3},
    {"PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"FSPopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"VarialKickflip", "Nollie", "Nollie", 3},
    {"VarialHeelflip", "Nollie", "Nollie", 4},
    {"Hardflip", "Nollie", "Nollie", 3},
    {"InwardHeelflip", "Nollie", "Nollie", 4},
    {"360PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"FS360PopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"360Flip", "Nollie", "Nollie", 3},
    {"Laserflip", "Nollie", "Nollie", 4},
    {"360Hardflip", "Nollie", "Nollie", 3},
    {"360InwardHeelflip", "Nollie", "Nollie", 4},
    {"Kickflip", "Nollie", "Nollie", 3},
    {"Heelflip", "Nollie", "Nollie", 4},
};
// TABLES[2] (Group::Tail), 30 rows.
constexpr GestureMappingRow table_2[] = {
    {"Ollie", "Ollie", "Ollie", 1},
    {"PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"FSPopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"VarialKickflip", "VarialKickflip", "VarialHeelflip", 1},
    {"VarialHeelflip", "VarialHeelflip", "VarialKickflip", 2},
    {"Hardflip", "Hardflip", "InwardHeelflip", 1},
    {"InwardHeelflip", "InwardHeelflip", "Hardflip", 2},
    {"360PopShuvit", "360PopShuvit", "FS360PopShuvit", 1},
    {"FS360PopShuvit", "FS360PopShuvit", "360PopShuvit", 2},
    {"360Flip", "360Flip", "Laserflip", 0},
    {"Laserflip", "Laserflip", "360Flip", 0},
    {"360Hardflip", "360Hardflip", "360InwardHeelflip", 0},
    {"360InwardHeelflip", "360InwardHeelflip", "360Hardflip", 0},
    {"Kickflip", "Kickflip", "Heelflip", 0},
    {"Heelflip", "Heelflip", "Kickflip", 0},
    {"Nollie", "Ollie", "Ollie", 1},
    {"N_PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"N_FSPopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"N_VarialKickflip", "Ollie", "Ollie", 1},
    {"N_VarialHeelflip", "Ollie", "Ollie", 2},
    {"N_Hardflip", "Ollie", "Ollie", 1},
    {"N_InwardHeelflip", "Ollie", "Ollie", 2},
    {"N_360PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"N_FS360PopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"N_360Flip", "Ollie", "Ollie", 1},
    {"N_Laserflip", "Ollie", "Ollie", 2},
    {"N_360Hardflip", "Ollie", "Ollie", 1},
    {"N_360InwardHeelflip", "Ollie", "Ollie", 2},
    {"N_Kickflip", "Ollie", "Ollie", 1},
    {"N_Heelflip", "Ollie", "Ollie", 2},
};
// TABLES[3] (Group::Nose90), 45 rows.
constexpr GestureMappingRow table_3[] = {
    {"90_Nollie", "Nollie", "Nollie", 3},
    {"90_N_PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"90_N_FSPopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"90_N_VarialKickflip", "N_VarialKickflip", "N_VarialHeelflip", 3},
    {"90_N_VarialHeelflip", "N_VarialHeelflip", "N_VarialKickflip", 4},
    {"90_N_Hardflip", "N_Hardflip", "N_InwardHeelflip", 3},
    {"90_N_InwardHeelflip", "N_InwardHeelflip", "N_Hardflip", 4},
    {"90_N_360PopShuvit", "N_360PopShuvit", "N_FS360PopShuvit", 3},
    {"90_N_FS360PopShuvit", "N_FS360PopShuvit", "N_360PopShuvit", 4},
    {"90_N_360Flip", "N_360Flip", "N_Laserflip", 0},
    {"90_N_Laserflip", "N_Laserflip", "N_360Flip", 0},
    {"90_N_360Hardflip", "N_360Hardflip", "N_360InwardHeelflip", 0},
    {"90_N_360InwardHeelflip", "N_360InwardHeelflip", "N_360Hardflip", 0},
    {"90_N_Kickflip", "N_Kickflip", "N_Heelflip", 0},
    {"90_N_Heelflip", "N_Heelflip", "N_Kickflip", 0},
    {"Nollie", "Nollie", "Nollie", 3},
    {"N_PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"N_FSPopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"N_VarialKickflip", "N_VarialKickflip", "N_VarialHeelflip", 3},
    {"N_VarialHeelflip", "N_VarialHeelflip", "N_VarialKickflip", 4},
    {"N_Hardflip", "N_Hardflip", "N_InwardHeelflip", 3},
    {"N_InwardHeelflip", "N_InwardHeelflip", "N_Hardflip", 4},
    {"N_360PopShuvit", "N_360PopShuvit", "N_FS360PopShuvit", 3},
    {"N_FS360PopShuvit", "N_FS360PopShuvit", "N_360PopShuvit", 4},
    {"N_360Flip", "N_360Flip", "N_Laserflip", 0},
    {"N_Laserflip", "N_Laserflip", "N_360Flip", 0},
    {"N_360Hardflip", "N_360Hardflip", "N_360InwardHeelflip", 0},
    {"N_360InwardHeelflip", "N_360InwardHeelflip", "N_360Hardflip", 0},
    {"N_Kickflip", "N_Kickflip", "N_Heelflip", 0},
    {"N_Heelflip", "N_Heelflip", "N_Kickflip", 0},
    {"Ollie", "Nollie", "Nollie", 3},
    {"PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"FSPopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"VarialKickflip", "Nollie", "Nollie", 3},
    {"VarialHeelflip", "Nollie", "Nollie", 4},
    {"Hardflip", "Nollie", "Nollie", 3},
    {"InwardHeelflip", "Nollie", "Nollie", 4},
    {"360PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"FS360PopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"360Flip", "Nollie", "Nollie", 3},
    {"Laserflip", "Nollie", "Nollie", 4},
    {"360Hardflip", "Nollie", "Nollie", 3},
    {"360InwardHeelflip", "Nollie", "Nollie", 4},
    {"Kickflip", "Nollie", "Nollie", 3},
    {"Heelflip", "Nollie", "Nollie", 4},
};
// TABLES[4] (Group::Tail90), 45 rows.
constexpr GestureMappingRow table_4[] = {
    {"90_Ollie", "Ollie", "Ollie", 1},
    {"90_PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"90_FSPopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"90_VarialKickflip", "VarialKickflip", "VarialHeelflip", 1},
    {"90_VarialHeelflip", "VarialHeelflip", "VarialKickflip", 2},
    {"90_Hardflip", "Hardflip", "InwardHeelflip", 1},
    {"90_InwardHeelflip", "InwardHeelflip", "Hardflip", 2},
    {"90_360PopShuvit", "360PopShuvit", "FS360PopShuvit", 1},
    {"90_FS360PopShuvit", "FS360PopShuvit", "360PopShuvit", 2},
    {"90_360Flip", "360Flip", "Laserflip", 0},
    {"90_Laserflip", "Laserflip", "360Flip", 0},
    {"90_360Hardflip", "360Hardflip", "360InwardHeelflip", 0},
    {"90_360InwardHeelflip", "360InwardHeelflip", "360Hardflip", 0},
    {"90_Kickflip", "Kickflip", "Heelflip", 0},
    {"90_Heelflip", "Heelflip", "Kickflip", 0},
    {"Ollie", "Ollie", "Ollie", 1},
    {"PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"FSPopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"VarialKickflip", "VarialKickflip", "VarialHeelflip", 1},
    {"VarialHeelflip", "VarialHeelflip", "VarialKickflip", 2},
    {"Hardflip", "Hardflip", "InwardHeelflip", 1},
    {"InwardHeelflip", "InwardHeelflip", "Hardflip", 2},
    {"360PopShuvit", "360PopShuvit", "FS360PopShuvit", 1},
    {"FS360PopShuvit", "FS360PopShuvit", "360PopShuvit", 2},
    {"360Flip", "360Flip", "Laserflip", 0},
    {"Laserflip", "Laserflip", "360Flip", 0},
    {"360Hardflip", "360Hardflip", "360InwardHeelflip", 0},
    {"360InwardHeelflip", "360InwardHeelflip", "360Hardflip", 0},
    {"Kickflip", "Kickflip", "Heelflip", 0},
    {"Heelflip", "Heelflip", "Kickflip", 0},
    {"Nollie", "Ollie", "Ollie", 1},
    {"N_PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"N_FSPopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"N_VarialKickflip", "Ollie", "Ollie", 1},
    {"N_VarialHeelflip", "Ollie", "Ollie", 2},
    {"N_Hardflip", "Ollie", "Ollie", 1},
    {"N_InwardHeelflip", "Ollie", "Ollie", 2},
    {"N_360PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"N_FS360PopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"N_360Flip", "Ollie", "Ollie", 1},
    {"N_Laserflip", "Ollie", "Ollie", 2},
    {"N_360Hardflip", "Ollie", "Ollie", 1},
    {"N_360InwardHeelflip", "Ollie", "Ollie", 2},
    {"N_Kickflip", "Ollie", "Ollie", 1},
    {"N_Heelflip", "Ollie", "Ollie", 2},
};
// TABLES[5] (Group::NoseN90), 45 rows.
constexpr GestureMappingRow table_5[] = {
    {"N90_Nollie", "Nollie", "Nollie", 3},
    {"N90_N_PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"N90_N_FSPopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"N90_N_VarialKickflip", "N_VarialKickflip", "N_VarialHeelflip", 3},
    {"N90_N_VarialHeelflip", "N_VarialHeelflip", "N_VarialKickflip", 4},
    {"N90_N_Hardflip", "N_Hardflip", "N_InwardHeelflip", 3},
    {"N90_N_InwardHeelflip", "N_InwardHeelflip", "N_Hardflip", 4},
    {"N90_N_360PopShuvit", "N_360PopShuvit", "N_FS360PopShuvit", 3},
    {"N90_N_FS360PopShuvit", "N_FS360PopShuvit", "N_360PopShuvit", 4},
    {"N90_N_360Flip", "N_360Flip", "N_Laserflip", 0},
    {"N90_N_Laserflip", "N_Laserflip", "N_360Flip", 0},
    {"N90_N_360Hardflip", "N_360Hardflip", "N_360InwardHeelflip", 0},
    {"N90_N_360InwardHeelflip", "N_360InwardHeelflip", "N_360Hardflip", 0},
    {"N90_N_Kickflip", "N_Kickflip", "N_Heelflip", 0},
    {"N90_N_Heelflip", "N_Heelflip", "N_Kickflip", 0},
    {"Nollie", "Nollie", "Nollie", 3},
    {"N_PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"N_FSPopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"N_VarialKickflip", "N_VarialKickflip", "N_VarialHeelflip", 3},
    {"N_VarialHeelflip", "N_VarialHeelflip", "N_VarialKickflip", 4},
    {"N_Hardflip", "N_Hardflip", "N_InwardHeelflip", 3},
    {"N_InwardHeelflip", "N_InwardHeelflip", "N_Hardflip", 4},
    {"N_360PopShuvit", "N_360PopShuvit", "N_FS360PopShuvit", 3},
    {"N_FS360PopShuvit", "N_FS360PopShuvit", "N_360PopShuvit", 4},
    {"N_360Flip", "N_360Flip", "N_Laserflip", 0},
    {"N_Laserflip", "N_Laserflip", "N_360Flip", 0},
    {"N_360Hardflip", "N_360Hardflip", "N_360InwardHeelflip", 0},
    {"N_360InwardHeelflip", "N_360InwardHeelflip", "N_360Hardflip", 0},
    {"N_Kickflip", "N_Kickflip", "N_Heelflip", 0},
    {"N_Heelflip", "N_Heelflip", "N_Kickflip", 0},
    {"Ollie", "Nollie", "Nollie", 3},
    {"PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"FSPopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"VarialKickflip", "Nollie", "Nollie", 3},
    {"VarialHeelflip", "Nollie", "Nollie", 4},
    {"Hardflip", "Nollie", "Nollie", 3},
    {"InwardHeelflip", "Nollie", "Nollie", 4},
    {"360PopShuvit", "N_PopShuvit", "N_FSPopShuvit", 3},
    {"FS360PopShuvit", "N_FSPopShuvit", "N_PopShuvit", 4},
    {"360Flip", "Nollie", "Nollie", 3},
    {"Laserflip", "Nollie", "Nollie", 4},
    {"360Hardflip", "Nollie", "Nollie", 3},
    {"360InwardHeelflip", "Nollie", "Nollie", 4},
    {"Kickflip", "Nollie", "Nollie", 3},
    {"Heelflip", "Nollie", "Nollie", 4},
};
// TABLES[6] (Group::TailN90), 45 rows.
constexpr GestureMappingRow table_6[] = {
    {"N90_Ollie", "Ollie", "Ollie", 1},
    {"N90_PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"N90_FSPopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"N90_VarialKickflip", "VarialKickflip", "VarialHeelflip", 1},
    {"N90_VarialHeelflip", "VarialHeelflip", "VarialKickflip", 2},
    {"N90_Hardflip", "Hardflip", "InwardHeelflip", 1},
    {"N90_InwardHeelflip", "InwardHeelflip", "Hardflip", 2},
    {"N90_360PopShuvit", "360PopShuvit", "FS360PopShuvit", 1},
    {"N90_FS360PopShuvit", "FS360PopShuvit", "360PopShuvit", 2},
    {"N90_360Flip", "360Flip", "Laserflip", 0},
    {"N90_Laserflip", "Laserflip", "360Flip", 0},
    {"N90_360Hardflip", "360Hardflip", "360InwardHeelflip", 0},
    {"N90_360InwardHeelflip", "360InwardHeelflip", "360Hardflip", 0},
    {"N90_Kickflip", "Kickflip", "Heelflip", 0},
    {"N90_Heelflip", "Heelflip", "Kickflip", 0},
    {"Ollie", "Ollie", "Ollie", 1},
    {"PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"FSPopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"VarialKickflip", "VarialKickflip", "VarialHeelflip", 1},
    {"VarialHeelflip", "VarialHeelflip", "VarialKickflip", 2},
    {"Hardflip", "Hardflip", "InwardHeelflip", 1},
    {"InwardHeelflip", "InwardHeelflip", "Hardflip", 2},
    {"360PopShuvit", "360PopShuvit", "FS360PopShuvit", 1},
    {"FS360PopShuvit", "FS360PopShuvit", "360PopShuvit", 2},
    {"360Flip", "360Flip", "Laserflip", 0},
    {"Laserflip", "Laserflip", "360Flip", 0},
    {"360Hardflip", "360Hardflip", "360InwardHeelflip", 0},
    {"360InwardHeelflip", "360InwardHeelflip", "360Hardflip", 0},
    {"Kickflip", "Kickflip", "Heelflip", 0},
    {"Heelflip", "Heelflip", "Kickflip", 0},
    {"Nollie", "Ollie", "Ollie", 1},
    {"N_PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"N_FSPopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"N_VarialKickflip", "Ollie", "Ollie", 1},
    {"N_VarialHeelflip", "Ollie", "Ollie", 2},
    {"N_Hardflip", "Ollie", "Ollie", 1},
    {"N_InwardHeelflip", "Ollie", "Ollie", 2},
    {"N_360PopShuvit", "PopShuvit", "FSPopShuvit", 1},
    {"N_FS360PopShuvit", "FSPopShuvit", "PopShuvit", 2},
    {"N_360Flip", "Ollie", "Ollie", 1},
    {"N_Laserflip", "Ollie", "Ollie", 2},
    {"N_360Hardflip", "Ollie", "Ollie", 1},
    {"N_360InwardHeelflip", "Ollie", "Ollie", 2},
    {"N_Kickflip", "Ollie", "Ollie", 1},
    {"N_Heelflip", "Ollie", "Ollie", 2},
};

constexpr std::array<std::span<const GestureMappingRow>, 7> tables{
    std::span<const GestureMappingRow>(table_0), std::span<const GestureMappingRow>(table_1),
    std::span<const GestureMappingRow>(table_2), std::span<const GestureMappingRow>(table_3),
    std::span<const GestureMappingRow>(table_4), std::span<const GestureMappingRow>(table_5),
    std::span<const GestureMappingRow>(table_6)};

// gesture_catalog.rs. Square 82B99060..99DAC; Tail 82B99E20..9AAD0; Nose
// 82B9AB40..9B7F0.
constexpr std::array<std::string_view, 30> common_keys{
    "Ollie", "PopShuvit", "FSPopShuvit", "VarialKickflip", "VarialHeelflip", "Hardflip", "InwardHeelflip",
    "360PopShuvit", "FS360PopShuvit", "360Flip", "Laserflip", "360Hardflip", "360InwardHeelflip", "Kickflip",
    "Heelflip", "Nollie", "N_PopShuvit", "N_FSPopShuvit", "N_VarialKickflip", "N_VarialHeelflip", "N_Hardflip",
    "N_InwardHeelflip", "N_360PopShuvit", "N_FS360PopShuvit", "N_360Flip", "N_Laserflip", "N_360Hardflip",
    "N_360InwardHeelflip", "N_Kickflip", "N_Heelflip"};
// Tail90 map 5676, 82B9B864..9BE84.
constexpr std::array<std::string_view, 15> tail_90_keys{
    "90_Ollie", "90_PopShuvit", "90_FSPopShuvit", "90_VarialKickflip", "90_VarialHeelflip", "90_Hardflip",
    "90_InwardHeelflip", "90_360PopShuvit", "90_FS360PopShuvit", "90_360Flip", "90_Laserflip", "90_360Hardflip",
    "90_360InwardHeelflip", "90_Kickflip", "90_Heelflip"};
// TailN90 map 9460, 82B9CC18..9D238.
constexpr std::array<std::string_view, 15> tail_n90_keys{
    "N90_Ollie", "N90_PopShuvit", "N90_FSPopShuvit", "N90_VarialKickflip", "N90_VarialHeelflip", "N90_Hardflip",
    "N90_InwardHeelflip", "N90_360PopShuvit", "N90_FS360PopShuvit", "N90_360Flip", "N90_Laserflip",
    "N90_360Hardflip", "N90_360InwardHeelflip", "N90_Kickflip", "N90_Heelflip"};
// Nose90 map 3784, 82B9DFCC..9E5EC.
constexpr std::array<std::string_view, 15> nose_90_keys{
    "90_Nollie", "90_N_PopShuvit", "90_N_FSPopShuvit", "90_N_VarialKickflip", "90_N_VarialHeelflip",
    "90_N_Hardflip", "90_N_InwardHeelflip", "90_N_360PopShuvit", "90_N_FS360PopShuvit", "90_N_360Flip",
    "90_N_Laserflip", "90_N_360Hardflip", "90_N_360InwardHeelflip", "90_N_Kickflip", "90_N_Heelflip"};
// NoseN90 map 7568, 82B9F380..9F9A0.
constexpr std::array<std::string_view, 15> nose_n90_keys{
    "N90_Nollie", "N90_N_PopShuvit", "N90_N_FSPopShuvit", "N90_N_VarialKickflip", "N90_N_VarialHeelflip",
    "N90_N_Hardflip", "N90_N_InwardHeelflip", "N90_N_360PopShuvit", "N90_N_FS360PopShuvit", "N90_N_360Flip",
    "N90_N_Laserflip", "N90_N_360Hardflip", "N90_N_360InwardHeelflip", "N90_N_Kickflip", "N90_N_Heelflip"};
} // namespace

GestureGroup parse_gesture_group(std::string_view name) {
    if (name == "Square") return GestureGroup::Square;
    if (name == "Nose") return GestureGroup::Nose;
    if (name == "Tail") return GestureGroup::Tail;
    if (name == "90Nose") return GestureGroup::Nose90;
    if (name == "90Tail") return GestureGroup::Tail90;
    if (name == "N90Nose") return GestureGroup::NoseN90;
    if (name == "N90Tail") return GestureGroup::TailN90;
    throw std::invalid_argument("HasGestureIntent has undefined group `" + std::string(name) + "`");
}

bool gesture_group_has_intent(GestureGroup group, const IntentMap& action_intents) {
    for (const auto key : common_keys)
        if (action_intents.contains(key)) return true;
    std::span<const std::string_view> additional;
    switch (group) {
    case GestureGroup::Square:
    case GestureGroup::Nose:
    case GestureGroup::Tail: break;
    case GestureGroup::Nose90: additional = nose_90_keys; break;
    case GestureGroup::Tail90: additional = tail_90_keys; break;
    case GestureGroup::NoseN90: additional = nose_n90_keys; break;
    case GestureGroup::TailN90: additional = tail_n90_keys; break;
    }
    for (const auto key : additional)
        if (action_intents.contains(key)) return true;
    return false;
}

std::span<const GestureMappingRow> gesture_mapping_table(GestureGroup group) {
    return tables.at(static_cast<std::size_t>(group));
}

std::optional<std::string_view> select_trick(GestureGroup group, const IntentMap& intents, bool mirrored) {
    const auto rows = gesture_mapping_table(group);
    const GestureMappingRow* selected = nullptr;
    std::size_t bucket = SIZE_MAX;
    for (auto row = rows.rbegin(); row != rows.rend(); ++row) {
        std::uint32_t sum = 0;
        for (const std::uint32_t w : intent_key(row->gesture)) sum += w; // wrapping
        const std::size_t current = static_cast<std::size_t>(sum) % 43;
        if (current < bucket && intents.contains(row->gesture)) {
            selected = &*row;
            bucket = current;
        }
    }
    if (!selected) return std::nullopt;
    const bool mirror = mirrored && !intents.contains("DontMirrorTrick");
    if (intents.contains("DarkCatch") && selected->dark_catch_category != 0) {
        const std::uint32_t category = selected->dark_catch_category;
        if ((category == 2 && !mirror) || (category == 1 && mirror)) return "Heelflip";
        if ((category == 3 && mirror) || (category == 4 && !mirror)) return "N_Heelflip";
        if ((category == 3 && !mirror) || (category == 4 && mirror)) return "N_Kickflip";
        return "Kickflip";
    }
    return mirror ? selected->mirrored : selected->normal;
}

std::optional<std::string_view> random_flip_trick(std::string_view chosen, std::uint32_t random) { // HOST (CE): shxsta
    static constexpr std::array<std::string_view, 10> flips{"Kickflip", "Heelflip", "VarialKickflip", "VarialHeelflip", "Hardflip",
                                                            "InwardHeelflip", "360Flip", "Laserflip", "360Hardflip", "360InwardHeelflip"};
    static constexpr std::array<std::string_view, 10> nollie_flips{"N_Kickflip", "N_Heelflip", "N_VarialKickflip", "N_VarialHeelflip",
                                                                   "N_Hardflip", "N_InwardHeelflip", "N_360Flip", "N_Laserflip",
                                                                   "N_360Hardflip", "N_360InwardHeelflip"};
    for (const auto* set : {&flips, &nollie_flips})
        for (const auto name : *set)
            if (name == chosen) return (*set)[random % set->size()];
    return std::nullopt;
}

std::vector<MotionIntentWrite> TrickFromGesture::begin(GestureGroup group, std::optional<std::string_view> override_name,
                                                       const IntentMap& action_intents, bool mirrored) {
    const auto chosen = select_trick(group, action_intents, mirrored);
    if (!chosen) return {};
    std::string name(override_name ? *override_name : *chosen);
    if (action_intents.contains("Underflip")) name = "U_" + name;
    if (name == "Kickflip") successor_ = "KickflipHold";
    else if (name == "Heelflip") successor_ = "HeelflipHold";
    else if (name == "N_Kickflip") successor_ = "N_KickflipHold";
    else if (name == "N_Heelflip") successor_ = "N_HeelflipHold";
    else successor_.reset();
    selected_ = name;
    return {{MotionIntentWrite::Kind::Set, name, 0.0f}};
}

std::vector<MotionIntentWrite> TrickFromGesture::update() {
    std::vector<MotionIntentWrite> writes;
    if (!first_update_ && selected_ && successor_) {
        writes.push_back({MotionIntentWrite::Kind::Remove, *selected_, 0.0f});
        writes.push_back({MotionIntentWrite::Kind::Set, std::string(*successor_), 0.0f});
    }
    first_update_ = false;
    return writes;
}

std::vector<MotionIntentWrite> TrickFromGesture::end() const {
    std::vector<MotionIntentWrite> writes{{MotionIntentWrite::Kind::Remove, "DarkCatch", 0.0f}};
    if (selected_) {
        if (successor_) writes.push_back({MotionIntentWrite::Kind::Remove, std::string(*successor_), 0.0f});
        writes.push_back({MotionIntentWrite::Kind::Remove, *selected_, 0.0f});
    }
    return writes;
}

} // namespace skate3::anim::input
