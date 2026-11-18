// ==== iso playtest ==== ctest playtest_layout: the pack on the end of skate 3.exe (playtest_layout.hpp) is read and unpacked
// into gamedata\cache\files, only what changed is rewritten, files an earlier pack had are removed, files the game wrote are
// kept. `playtest_layout_tests --where` prints what detect() sees for this exe (a diagnostic, run from a playtest folder).
#include "playtest_layout.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace pl = playtest_layout;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    std::cout << (ok ? "PASS " : "FAIL ") << what << "\n";
    if (!ok) ++failures;
}
std::string read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
void write(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary | std::ios::trunc) << s;
}
// An "exe" with files packed onto it the way tools/make_playtest.py does.
void make_exe(const fs::path& exe, const std::vector<std::pair<std::string, std::string>>& files, const std::string& build, const std::string& id) {
    std::string bytes = "MZ fake program";
    std::string index = "S3PACK 1 " + build + " " + id + "\n";
    for (const auto& [path, content] : files) {
        index += std::to_string(bytes.size()) + " " + std::to_string(content.size()) + " " + std::to_string(std::hash<std::string>{}(content)) + " " + path + "\n";
        bytes += content;
    }
    const std::uint64_t index_offset = bytes.size(), index_size = index.size(), zero = 0;
    bytes += index;
    bytes += "S3PLYPK1";
    bytes.append(reinterpret_cast<const char*>(&index_offset), 8);
    bytes.append(reinterpret_cast<const char*>(&index_size), 8);
    bytes.append(reinterpret_cast<const char*>(&zero), 8);
    write(exe, bytes);
}
} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--where") {
        std::cout << "exe " << pl::executable_path().string() << "\n";
        const auto layout = pl::detect(1, argv);
        std::cout << "detect: " << (layout ? "playtest, gamedata " + layout->gamedata.string() : std::string("not a playtest start")) << "\n";
        if (layout) std::cout << "iso: " << pl::find_iso(layout->gamedata).string() << "\n";
        if (layout) { // ==== xex reader ==== the title update the start would take from gamedata\ (DLC\ is checked by the start)
            std::vector<std::string> notes;
            std::error_code ec;
            fs::path tu;
            for (skate3::io::directory_iterator it(layout->gamedata, ec), end; !ec && it != end && tu.empty(); it.increment(ec))
                if (it->is_regular_file()) tu = pl::title_update_xexp(skate3::io::plain_path(it->path()), notes);
            std::cout << "title update: " << (tu.empty() ? std::string("none in gamedata\\") : tu.string()) << "\n";
        }
        const auto pack = pl::read_pack(pl::executable_path());
        std::cout << "pack: " << (pack ? std::to_string(pack->files.size()) + " files, build " + pack->build_id : std::string("none")) << "\n";
        return 0;
    }
    const fs::path tmp = fs::temp_directory_path() / ("skate3-playtest-layout-tests-" + std::to_string(std::random_device{}()));
    try {
        pl::Layout l;
        l.exe = tmp / "skate 3.exe";
        l.gamedata = tmp / "gamedata";
        l.cache = l.gamedata / "cache";
        l.files = l.cache / "files";
        check(!pl::read_pack(tmp / "missing.exe"), "no pack on a missing exe");
        write(tmp / "plain.exe", "MZ just a program");
        check(!pl::read_pack(tmp / "plain.exe"), "no pack on a plain exe");

        make_exe(l.exe, {{"private/a.txt", "alpha"}, {"private/sub/b.bin", std::string("b\0b", 3)}, {"work/c.txt", "gamma"}}, "123456", "p1");
        l.pack = pl::read_pack(l.exe);
        check(l.pack && l.pack->files.size() == 3 && l.pack->build_id == "123456" && l.pack->pack_id == "p1", "read the pack index");
        check(pl::sync_pack(l) == 3, "first start unpacks every file");
        check(read(l.files / "private/a.txt") == "alpha" && read(l.files / "private/sub/b.bin") == std::string("b\0b", 3) &&
                  read(l.files / "work/c.txt") == "gamma", "unpacked bytes");
        check(pl::sync_pack(l) == 0, "a second start with the same pack writes nothing");
        write(l.files / "private/cas/custom.s3skater", "the player's skater");

        make_exe(l.exe, {{"private/a.txt", "alpha"}, {"work/c.txt", "gamma 2"}, {"private/d.txt", "delta"}}, "654321", "p2");
        l.pack = pl::read_pack(l.exe);
        check(pl::sync_pack(l) == 2, "a new build rewrites only the changed and new files");
        check(read(l.files / "work/c.txt") == "gamma 2" && read(l.files / "private/d.txt") == "delta", "changed and new files");
        check(!fs::exists(l.files / "private/sub/b.bin"), "a file the new pack no longer has is removed");
        check(read(l.files / "private/cas/custom.s3skater") == "the player's skater", "a file the game wrote itself is kept");

        make_exe(tmp / "evil.exe", {{"../escape.txt", "no"}}, "1", "x");
        bool refused = false;
        try { pl::read_pack(tmp / "evil.exe"); } catch (const std::exception&) { refused = true; }
        check(refused, "a pack path that leaves the folder is refused");

        // ==== xex reader ==== the title update next to the ISO: a bare default.xexp (any case) is taken, other files are not.
        std::vector<std::string> notes;
        write(tmp / "tu" / "Default.XEXP", "XEX? a patch");
        write(tmp / "tu" / "readme.txt", "not a title update");
        check(pl::title_update_xexp(tmp / "tu" / "Default.XEXP", notes) == tmp / "tu" / "Default.XEXP" && notes.size() == 1,
              "a bare default.xexp is the title update");
        check(pl::title_update_xexp(tmp / "tu" / "readme.txt", notes).empty() && notes.size() == 1, "another file is not");
        check(pl::title_update_xexp(tmp / "none" / "default.xexp", notes).empty() && notes.size() == 1, "a missing default.xexp is not");
    } catch (const std::exception& e) {
        check(false, std::string("exception: ") + e.what());
    }
    std::error_code ec;
    fs::remove_all(tmp, ec);
    std::cout << failures << " failure(s)\n";
    return failures ? 1 : 0;
}
