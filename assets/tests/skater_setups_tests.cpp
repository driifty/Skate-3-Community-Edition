// SPDX-License-Identifier: GPL-3.0-only
// ==== skater setups ==== the setup files and their folder (skater_setups.hpp), on records made here: no game data needed.
#include "skate3/assets/skater_setups.hpp"
#include "skate3/assets/foreign_cosmetics.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

using namespace skate3::assets;

namespace {

int failures = 0;
#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            ++failures;                                                                        \
            std::cerr << __FILE__ << ':' << __LINE__ << ": CHECK failed: " #condition << '\n'; \
        }                                                                                      \
    } while (false)

CacRecordData record(bool male, std::uint32_t style, float truck) {
    auto r = CacRecordData::fresh(male);
    r.style = style;
    r.truck = truck;
    r.gestures = {18, 7, 12, 10};
    r.recipe = {1, 2, 3, 4, 5};
    r.set_body("slim");
    return r;
}

void file_tests() {
    SkaterSetupData setup{"Night Look", record(false, 2, 0.3f), std::nullopt};
    const auto bytes = encode_skater_setup(setup);
    const auto back = decode_skater_setup(bytes);
    CHECK(back.name == "Night Look" && !back.portrait);
    CHECK(encode_cac_record(back.record) == encode_cac_record(setup.record)); // the record byte for byte
    CHECK(!back.record.male && back.record.style == 2 && back.record.body() == "slim" && back.record.gestures[0] == 18);

    // ==== foreign cosmetics ==== a setup wearing a Skate 2 cap and a Skate 1 tee keeps the marked model ids (foreign_model_id): Swap Skater
    // builds it like the saved skater (CasSession::record_text, the live builder)
    auto foreign = setup;
    foreign.record.installed[0] = {foreign_model_id(CosmeticSource::skate2, 0x0000c4c03e38817ull), 0x2c7f3817001715dcull};
    foreign.record.installed[1] = {foreign_model_id(CosmeticSource::skate1, 0x0000129b03e38817ull), 0x2c7f38170017199cull};
    const auto foreign_back = decode_skater_setup(encode_skater_setup(foreign));
    CHECK(foreign_back.record.installed[0] == foreign.record.installed[0] && foreign_back.record.installed[1] == foreign.record.installed[1]);
    CHECK(foreign_model_source(foreign_back.record.installed[0].model) == CosmeticSource::skate2 &&
          foreign_model_source(foreign_back.record.installed[1].model) == CosmeticSource::skate1);

    SaveTeamData::Slot photo;
    photo.width = 128;
    photo.height = 256;
    photo.format = 0x18280086u;
    photo.mips = 1;
    photo.bytes.assign(128 * 256 * 4, 0x7F);
    setup.portrait = photo;
    const auto with_photo = decode_skater_setup(encode_skater_setup(setup));
    CHECK(with_photo.portrait && with_photo.portrait->width == 128 && with_photo.portrait->format == 0x18280086u &&
          with_photo.portrait->bytes == photo.bytes);

    const auto throws = [](std::vector<std::uint8_t> bytes, std::string_view needle) {
        try {
            (void)decode_skater_setup(bytes);
        } catch (const std::runtime_error& e) {
            return std::string_view(e.what()).find(needle) != std::string_view::npos;
        }
        return false;
    };
    CHECK(throws({'n', 'o', 'p', 'e'}, "not a setup file"));
    auto cut = bytes;
    cut.resize(cut.size() - 10);
    CHECK(throws(cut, "cut short"));
    auto later = bytes;
    later[8] = 9; // version 9
    CHECK(throws(later, "version 9"));
}

void folder_tests() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("skate3_setups_" + std::to_string(std::rand())) / "Skater Setups";
    std::error_code ec;
    fs::remove_all(dir.parent_path(), ec);
    const SkaterSetups setups(dir);
    CHECK(setups.list().empty() && SkaterSetups::next_name({}) == "Skater 1"); // no folder yet: nothing, no error

    const auto a = setups.add({"Skater 1", record(true, 3, 0.7f), std::nullopt});
    const auto b = setups.add({"Vert Fit", record(true, 1, 0.5f), std::nullopt});
    CHECK(a == "setup_001" && b == "setup_002");
    auto listed = setups.list();
    CHECK(listed.size() == 2 && listed[0].id == a && listed[0].name == "Skater 1" && listed[1].name == "Vert Fit");
    CHECK(SkaterSetups::next_name(listed) == "Skater 2");

    // overwrite keeps the id and the order; the record is the new one
    CHECK(setups.write(a, {"Skater 1", record(false, 0, 0.2f), std::nullopt}));
    const auto loaded = setups.load(a);
    CHECK(loaded && !loaded->record.male && loaded->record.style == 0);
    CHECK(setups.find_record(record(false, 0, 0.2f)) == a && !setups.find_record(record(true, 2, 0.9f)));

    // removing one leaves the others; a new one takes the next number, never a removed one's
    CHECK(setups.remove(a) && !setups.load(a));
    const auto c = setups.add({"Third", record(true, 2, 0.6f), std::nullopt});
    CHECK(c == "setup_003");
    listed = setups.list();
    CHECK(listed.size() == 2 && listed[0].id == b && listed[1].id == c);

    // a broken file is skipped and named; ids that are not setups are refused
    { std::ofstream(dir / "setup_009.s3setup", std::ios::binary) << "garbage"; }
    std::vector<std::string> problems;
    CHECK(setups.list(&problems).size() == 2 && problems.size() == 1 && problems[0].find("setup_009") != std::string::npos);
    CHECK(!setups.load("../SKATER") && !setups.remove("SKATER") && !setups.write("x", {}));
    CHECK(setups.add({"Fourth", record(true, 2, 0.6f), std::nullopt}) == "setup_010"); // after the highest file, even a broken one
    fs::remove_all(dir.parent_path(), ec);
}

} // namespace

int main() {
    file_tests();
    folder_tests();
    if (failures) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "skater setups tests passed\n";
    return 0;
}
