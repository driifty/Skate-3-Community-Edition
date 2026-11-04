#include "../../viewer/src/mixmap_runtime.hpp"

#include <cstdio>
#include <cstdlib>

using namespace skate3::viewer::audio;

static MixMapFile tiny() {
    const auto owner = mixmap_keys::obj(0, 0);
    MixMapSection section;
    section.slot = 0;
    section.products.push_back({owner, static_cast<std::uint16_t>(-10000), {}});
    section.sums.push_back({0xD0010000u, 0, -10000, {0x00000000u}});
    section.outputs.push_back({0xC0020000u, -600, owner, {0x30000000u, 0xA0000000u}, 0, {{0, 31, false, 0}}});
    MixMapEnvelope env;
    env.word0 = 0x01000100u;
    env.kind = 1; env.gated = true; env.linear = false; env.retrigger = false;
    env.swing = static_cast<std::uint16_t>(-1000);
    env.trigger = owner | 1u;
    env.attack = {6, 9}; env.decay = {0, 9}; env.hold = 5; env.release = {6, 9}; env.sustain = 32767;
    section.envelopes.push_back(env);
    MixMapFile file;
    file.slots.emplace_back(std::move(section));
    return file;
}

int main() {
    auto check = [](bool ok, const char* message) {
        if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
    };
    const auto owner = mixmap_keys::obj(0, 0);
    MixMapRuntime m(tiny(), {1});
    m.tick(1.0f / 60.0f);
    const auto full = m.level(owner, 0);
    check(full == m.tables().mb_to_lin(-601), "idle AHR and cut-product output");
    m.set_input(owner, 0, 32767);
    m.tick(1.0f / 60.0f);
    check(m.level(owner, 0) <= 1, "full-scale input drives the product to silence");
    m.set_input(owner, 0, 0);
    m.set_input(owner, 1, 1);
    std::int32_t previous = full;
    for (int i = 0; i < 12; ++i) {
        m.tick(1.0f / 60.0f);
        const auto current = m.level(owner, 0);
        check(current <= previous, "AHR attack reduces output monotonically");
        previous = current;
    }
    const auto target = m.tables().mb_to_lin(-601 - 1000);
    check(std::abs(previous - target) <= 40, "AHR reaches the authored sustain level");
    m.set_input(owner, 1, 0);
    for (int i = 0; i < 20; ++i) m.tick(1.0f / 60.0f);
    check(m.level(owner, 0) == full, "AHR release restores the dry output");

    MixMapRuntime held(tiny(), {1});
    check(held.hold_input(owner, 1), "known controller input can be held across a tick");
    held.tick(1.0f / 30.0f);
    const auto idle = held.level(owner, 0);
    held.set_input(owner, 1, 1);
    held.set_input(owner, 1, 0);
    held.tick(1.0f / 30.0f);
    check(held.level(owner, 0) < idle && held.input(owner, 1) == 0, "held one-step trigger is evaluated then restored");

    MixMapRuntime disabled(tiny(), {1});
    disabled.set_enabled(owner, false);
    disabled.tick(1.0f / 60.0f);
    check(disabled.level(owner, 0) == 22768, "disabled block writes the retail silent word");
    std::puts("PASS: MixMap products, sums, output blocks, envelopes, and held input");
}
