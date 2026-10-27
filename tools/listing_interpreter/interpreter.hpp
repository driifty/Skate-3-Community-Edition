#pragma once
// Guest-memory interpreter for ReXGlue-decoded TU3 listings (research only).
// Executes the listing text over a flat big-endian guest memory. Vector and
// single-precision arithmetic go through the same listing::Machine backend as
// the transcriber's generated code; integer, branch and memory semantics are
// exact. Unknown mnemonics, unmapped addresses and missing code are refused.
// Each listing line is decoded once at load (mnemonic -> Op, operands -> ints);
// an unknown mnemonic is only refused when it is executed.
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
    int code{0};                    // decoded Op (0 = unknown, refused when executed)
    std::int64_t x[6]{};            // decoded operands (meaning depends on the op)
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
    std::uint32_t last_base_{1}, last_size_{0};
    std::uint8_t* last_data_{};
};
struct Cr { bool lt{}, gt{}, eq{}, so{}; };
class Interpreter {
public:
    Interpreter(JointBuildOps ops, std::uint32_t (*dot4)(const listing::V&, const listing::V&));
    void load_listing(const std::string& path);
    // Host stubs replace a guest function (bl target or bctrl ctr value).
    void stub(std::uint32_t address, std::function<void(Interpreter&)> fn) { stubs_[address] = std::move(fn); }
    void unstub(std::uint32_t address) { stubs_.erase(address); }
    // Observers run before the guest instruction at an address executes (no replacement).
    void watch(std::uint32_t address, std::function<void(Interpreter&)> fn) { watches_[address] = std::move(fn); }
    void unwatch(std::uint32_t address) { watches_.erase(address); }
    // Call a guest function with r3.. already set; returns when it returns.
    void call(std::uint32_t address);
    bool has_code(std::uint32_t address) const { return code_.contains(address); }
    Memory mem;
    std::uint64_t r[32]{};
    double f[32]{};
    listing::Machine m;
    std::uint64_t ctr{};
    std::uint32_t lr{};
    bool ca{};
    Cr cr[8]{};
    std::uint64_t executed{};
    bool debug_registers{}; // append r0..r31 to fault messages
    // Distinct mnemonics executed so far (for the evidence report).
    std::map<std::string, std::uint64_t> histogram() const;
private:
    void step(const Insn&, std::uint32_t& pc);
    std::unordered_map<std::uint32_t, Insn> code_;
    std::unordered_map<std::uint32_t, std::function<void(Interpreter&)>> stubs_, watches_;
    std::vector<std::uint64_t> op_counts_;
    bool reservation_{};
    std::uint32_t reservation_address_{};
};
}
