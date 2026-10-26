#pragma once
// Guest-memory interpreter for ReXGlue-decoded TU3 listings (research only).
// Executes the listing text over a flat big-endian guest memory. Vector and
// single-precision arithmetic go through the same listing::Machine backend as
// the transcriber's generated code; integer, branch and memory semantics are
// exact. Unknown mnemonics, unmapped addresses and missing code are refused.
#include "../../src/listing_machine.hpp"
#include <cstdint>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace skate3::research::interp {
struct Insn {
    std::uint32_t address{};
    std::string op;
    std::vector<std::string> args;
    std::string text;
};
class Memory {
public:
    void map(std::uint32_t base, std::vector<std::uint8_t> bytes);
    std::uint8_t* at(std::uint32_t address, std::size_t size);
    std::uint32_t u32(std::uint32_t a) { const auto* p = at(a, 4); return std::uint32_t(p[0]) << 24 | std::uint32_t(p[1]) << 16 | std::uint32_t(p[2]) << 8 | p[3]; }
    std::uint64_t u64(std::uint32_t a) { return std::uint64_t(u32(a)) << 32 | u32(a + 4); }
    std::uint16_t u16(std::uint32_t a) { const auto* p = at(a, 2); return static_cast<std::uint16_t>(p[0] << 8 | p[1]); }
    std::uint8_t u8(std::uint32_t a) { return *at(a, 1); }
    void put32(std::uint32_t a, std::uint32_t v) { auto* p = at(a, 4); p[0] = std::uint8_t(v >> 24); p[1] = std::uint8_t(v >> 16); p[2] = std::uint8_t(v >> 8); p[3] = std::uint8_t(v); }
    void put64(std::uint32_t a, std::uint64_t v) { put32(a, std::uint32_t(v >> 32)); put32(a + 4, std::uint32_t(v)); }
    void put16(std::uint32_t a, std::uint16_t v) { auto* p = at(a, 2); p[0] = std::uint8_t(v >> 8); p[1] = std::uint8_t(v); }
    void put8(std::uint32_t a, std::uint8_t v) { *at(a, 1) = v; }
private:
    std::map<std::uint32_t, std::vector<std::uint8_t>> regions_;
};
struct Cr { bool lt{}, gt{}, eq{}, so{}; };
class Interpreter {
public:
    Interpreter(JointBuildOps ops, std::uint32_t (*dot4)(const listing::V&, const listing::V&));
    void load_listing(const std::string& path);
    // Host stubs replace a guest function (bl target or bctrl ctr value).
    void stub(std::uint32_t address, std::function<void(Interpreter&)> fn) { stubs_[address] = std::move(fn); }
    // Call a guest function with r3.. already set; returns when it returns.
    void call(std::uint32_t address);
    Memory mem;
    std::uint64_t r[32]{};
    double f[32]{};
    listing::Machine m;
    std::uint64_t ctr{};
    std::uint32_t lr{};
    bool ca{};
    Cr cr[8]{};
    std::uint64_t executed{};
private:
    void step(const Insn&, std::uint32_t& pc);
    std::unordered_map<std::uint32_t, Insn> code_;
    std::unordered_map<std::uint32_t, std::function<void(Interpreter&)>> stubs_;
};
}
