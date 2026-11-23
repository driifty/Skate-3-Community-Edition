#include "patch_parser.h"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void require(bool value, const char* message) {
    if (!value) {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(1);
    }
}

} // namespace

int main() {
    const std::string valid = R"(
// Multiple writes in one mod file.
[ENABLE]
assert(skate3.exe+0x100, 11 22 33 44)
assert(skate3.exe+250, AA BB)

skate3.exe+0x100:
    db FF FF
    db FF FF
skate3.exe+250:
    db 90 90

[DISABLE]
skate3.exe+100:
    db 11 22 33 44
skate3.exe+0x250:
    db AA BB
)";
    const sce::ParseResult parsed = sce::parse_patch_text(valid, "valid.cea");
    require(parsed.ok, parsed.error.c_str());
    require(parsed.script.enable.writes.size() == 2, "expected two enabled writes");
    require(parsed.script.enable.writes[0].bytes.size() == 4, "consecutive db lines should combine");

    const std::string missing_assert = R"(
[ENABLE]
skate3.exe+100:
db 90
[DISABLE]
skate3.exe+100:
db 74
)";
    require(!sce::parse_patch_text(missing_assert, "missing.cea").ok, "missing assert must fail");

    const std::string wrong_restore = R"(
[ENABLE]
assert(skate3.exe+100, 74)
skate3.exe+100:
db 90
[DISABLE]
skate3.exe+100:
db 75
)";
    require(!sce::parse_patch_text(wrong_restore, "restore.cea").ok, "incorrect disable bytes must fail");

    const std::string unsupported = R"(
[ENABLE]
alloc(code, 100)
)";
    require(!sce::parse_patch_text(unsupported, "unsupported.cea").ok, "unsupported CE directives must fail");

    const std::string disable_assert = R"(
[ENABLE]
assert(skate3.exe+100, 74)
skate3.exe+100:
db 90
[DISABLE]
assert(skate3.exe+100, 90)
skate3.exe+100:
db 74
)";
    require(!sce::parse_patch_text(disable_assert, "disable-assert.cea").ok, "disable assertions must fail");
    return 0;
}
