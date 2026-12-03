// SPDX-License-Identifier: GPL-3.0-only
// ==== TAS ==== tas_lock_tests: the lock (seal.hpp) and the in-memory loader (memory_module.hpp).
//   skate3_tas_lock_tests TEST_CORE.dll                       the public checks (a throwaway key; nothing secret)
//   skate3_tas_lock_tests TEST_CORE.dll KEY SEALED            also: the real sealed core opens with KEY and answers (tas_sealed_core_opens)
#include "skate3/tas/core_loader.hpp"
#include "skate3/tas/seal.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int g_failed = 0;
void check(bool ok, const char* what) {
    std::cout << (ok ? "ok   " : "FAIL ") << what << "\n";
    if (!ok) ++g_failed;
}

std::vector<std::uint8_t> read_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
}

} // namespace

int main(int argc, char** argv) {
    using namespace skate3::tas;
    if (argc < 2) { std::cerr << "usage: skate3_tas_lock_tests TEST_CORE.dll [KEY SEALED]\n"; return 1; }

    // the pieces against known answers
    {
        const auto h = sha256(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>("abc"), 3));
        const std::uint8_t want[4] = {0xba, 0x78, 0x16, 0xbf}; // FIPS 180-2 "abc"
        check(std::memcmp(h.data(), want, 4) == 0, "SHA-256 of \"abc\"");
        const std::string key_text(20, '\x0b'), data = "Hi There";
        const auto m = hmac_sha256(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(key_text.data()), key_text.size()),
                                   std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data.data()), data.size()));
        const std::uint8_t want_mac[4] = {0xb0, 0x34, 0x4c, 0x61}; // RFC 4231 test case 1
        check(std::memcmp(m.data(), want_mac, 4) == 0, "HMAC-SHA256 (RFC 4231 case 1)");
    }

    Key key{}, other{};
    check(random_key(key) && random_key(other) && key != other, "random keys");
    // key files
    {
        const auto text = key_file_text(key);
        const auto back = parse_key_file(text);
        check(back && *back == key, "a key file reads back");
        check(parse_key_file("\xEF\xBB\xBF" + text) == key, "a key file with a UTF-8 mark");
        check(!parse_key_file("S3TASKEY 1\n1234\n"), "a short key is refused");
        check(!parse_key_file("S3TASKEY 2\n" + text.substr(11)), "another key file version is refused");
    }

    const std::vector<std::uint8_t> plain = [] { std::vector<std::uint8_t> v(5000); for (std::size_t i = 0; i < v.size(); ++i) v[i] = static_cast<std::uint8_t>(i * 31 + 7); return v; }();
    const auto sealed = seal(key, plain, S3TAS_ABI_VERSION);
    check(sealed.size() == kSealHeaderBytes + plain.size() + kSealTagBytes, "sealed size");
    check(seal(key, plain, S3TAS_ABI_VERSION) == sealed, "the same bytes seal to the same file");
    {
        auto changed = plain;
        changed[100] ^= 1;
        const auto s2 = seal(key, changed, S3TAS_ABI_VERSION);
        check(std::memcmp(s2.data() + 24, sealed.data() + 24, 12) != 0, "other bytes get another nonce");
    }
    check(std::search(sealed.begin(), sealed.end(), plain.begin(), plain.begin() + 64) == sealed.end(), "the plain bytes are not in the sealed file");
    std::vector<std::uint8_t> out;
    SealedHeader header;
    check(open_sealed(key, sealed, out, &header) == OpenResult::ok && out == plain, "opens with its key");
    check(header.abi == S3TAS_ABI_VERSION && header.key_id == key_id(key), "header: abi and key id");
    check(open_sealed(other, sealed, out) == OpenResult::other_key && out.empty(), "another key: refused, nothing out");
    {
        auto bad = sealed;
        bad[kSealHeaderBytes + 10] ^= 0x40;
        check(open_sealed(key, bad, out) == OpenResult::damaged, "a changed byte of the core: refused");
        bad = sealed;
        bad[12] ^= 1; // the abi in the header (authenticated)
        check(open_sealed(key, bad, out) == OpenResult::damaged, "a changed header: refused");
        bad = sealed;
        bad.back() ^= 1;
        check(open_sealed(key, bad, out) == OpenResult::damaged, "a changed tag: refused");
        bad = sealed;
        bad[0] = 'X';
        check(open_sealed(key, bad, out) == OpenResult::not_sealed, "not a sealed file");
        // a key id forged to match, with the wrong key: the tag still fails
        bad = sealed;
        const auto oid = key_id(other);
        std::copy(oid.begin(), oid.end(), bad.begin() + 16);
        check(open_sealed(other, bad, out) == OpenResult::damaged, "a forged key id with the wrong key: refused");
    }

    // a DLL sealed, opened and mapped from memory
    {
        const auto dll = read_file(argv[1]);
        check(!dll.empty(), "the test core DLL is there");
        const auto sealed_dll = seal(key, dll, S3TAS_ABI_VERSION);
        std::string why;
        check(!Core::open_with(sealed_dll, other, &why) && !why.empty(), "the sealed test core: another key does not open it");
        auto core = Core::open_with(sealed_dll, key, &why);
        check(core != nullptr, ("the sealed test core opens and maps from memory" + (why.empty() ? std::string() : ": " + why)).c_str());
        if (core) {
            check(core->version() == "test-core-1", "its version() runs (its static initializers ran)");
            S3TasInfo info{};
            core->api().info(nullptr, &info);
            core->api().info(nullptr, &info);
            check(info.takes == 2 && std::string(info.name) == "test core 0", "its state and heap work across calls");
        }
        // the key search: a folder with a mod's key file
        const auto dir = std::filesystem::temp_directory_path() / ("s3tas-lock-test-" + std::to_string(GetCurrentProcessId()));
        std::filesystem::create_directories(dir / "my-tas-mod" / "mod");
        { std::ofstream k(dir / "my-tas-mod" / "mod" / "tas.s3taskey", std::ios::binary); k << key_file_text(other); }
        { std::ofstream k(dir / "zz.s3taskey", std::ios::binary); k << key_file_text(key); }
        const auto files = find_key_files({dir});
        check(files.size() == 2, "the key search finds the folder's key and a mod's key");
        auto found = Core::open(sealed_dll, files, &why);
        check(found && found->key_file().filename() == "zz.s3taskey", "the key that fits opens it");
        check(!Core::open(sealed_dll, {dir / "my-tas-mod" / "mod" / "tas.s3taskey"}, &why) && why.find("another version") != std::string::npos,
              "only a key that does not fit: the reason says so");
        check(!Core::open(sealed_dll, {}, &why) && why.find("not installed") != std::string::npos, "no key: \"not installed\"");
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }

    if (argc >= 4) { // the real sealed core
        std::ifstream k(argv[2], std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(k)), {});
        const auto real_key = parse_key_file(text);
        const auto real = read_file(argv[3]);
        std::string why;
        auto core = real_key ? Core::open_with(real, *real_key, &why) : nullptr;
        check(core != nullptr, ("the real sealed core opens" + (why.empty() ? std::string() : ": " + why)).c_str());
        if (core) {
            std::cout << "     core version " << core->version() << "\n";
            Session session(std::shared_ptr<Core>(std::move(core)), [](const std::string& line) { std::cout << "     core: " << line << "\n"; });
            check(session.create("lock test", "build dev\nmap University.skate\n"), "the real core makes a project");
            const auto saved = session.save();
            Session again(std::shared_ptr<Core>(Core::open_with(real, *real_key, &why)), {});
            std::string error;
            check(again.load(saved, &error) && again.start() == "build dev\nmap University.skate\n", "the real core saves and loads a project");
        }
        check(!Core::open_with(real, other, &why), "the real sealed core: a random key does not open it");
    }

    std::cout << (g_failed ? "FAILED " : "all passed ") << g_failed << "\n";
    return g_failed ? 1 : 0;
}
