#include "interpreter.hpp"
#include <bit>
#include <cmath>
#include <fstream>
#include <sstream>

namespace skate3::research::interp {
using listing::V;
namespace {
constexpr std::uint32_t sentinel = 0xFFFFFFF0u;
[[noreturn]] void refuse(const Insn& i, const std::string& why) {
    throw std::runtime_error("REFUSED at " + i.text + ": " + why);
}
std::int64_t simm(const std::string& s) { return std::stoll(s, nullptr, 0); }
unsigned reg(const std::string& s, char kind) {
    if (s.size() < 2 || s[0] != kind) throw std::runtime_error("bad register " + s);
    return static_cast<unsigned>(std::stoul(s.substr(1)));
}
std::uint64_t mask64(unsigned mb, unsigned me) { // PowerPC MASK(mb, me), bit 0 = MSB
    const auto ones = [](unsigned from) { return from >= 64 ? 0ull : (~0ull >> from); };
    if (mb <= me) return ones(mb) & ~ones(me + 1);
    return ones(mb) | ~ones(me + 1);
}
float fl(double d) { return static_cast<float>(d); }
}

void Memory::map(std::uint32_t base, std::vector<std::uint8_t> bytes) { regions_[base] = std::move(bytes); }
std::uint8_t* Memory::at(std::uint32_t address, std::size_t size) {
    auto it = regions_.upper_bound(address);
    if (it == regions_.begin()) throw std::runtime_error("unmapped guest address " + std::to_string(address));
    --it;
    const std::uint64_t offset = address - it->first;
    if (offset + size > it->second.size()) {
        char text[64]; std::snprintf(text, sizeof text, "unmapped guest address %08X", address);
        throw std::runtime_error(text);
    }
    return it->second.data() + offset;
}

Interpreter::Interpreter(JointBuildOps ops, std::uint32_t (*dot4)(const V&, const V&)) : m{ops} { m.dot4_policy = dot4; }

void Interpreter::load_listing(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open listing " + path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream s(line);
        Insn i; std::string address; s >> address >> i.op;
        i.address = static_cast<std::uint32_t>(std::stoul(address, nullptr, 16));
        std::string rest; std::getline(s, rest);
        std::string token;
        for (char c : rest) {
            if (c == ',') { i.args.push_back(token); token.clear(); }
            else if (c != ' ' && c != '\t') token += c;
        }
        if (!token.empty()) i.args.push_back(token);
        i.text = line;
        code_[i.address] = std::move(i);
    }
}

void Interpreter::call(std::uint32_t address) {
    lr = sentinel;
    std::uint32_t pc = address;
    while (pc != sentinel) {
        if (auto s = stubs_.find(pc); s != stubs_.end()) { s->second(*this); pc = lr; continue; } // tail call into a stub
        const auto it = code_.find(pc);
        if (it == code_.end()) { char t[64]; std::snprintf(t, sizeof t, "no listing for %08X", pc); throw std::runtime_error(t); }
        ++executed;
        step(it->second, pc);
    }
}

void Interpreter::step(const Insn& i, std::uint32_t& pc) {
    const auto& a = i.args;
    const auto& op = i.op;
    const std::uint32_t next = pc + 4;
    pc = next;
    const auto R = [&](std::size_t k) -> std::uint64_t& { return r[reg(a.at(k), 'r')]; };
    const auto Vr = [&](std::size_t k) -> V& { return m.v.at(reg(a.at(k), 'v')); };
    const auto F = [&](std::size_t k) -> double& { return f[reg(a.at(k), 'f')]; };
    const auto low = [](std::uint64_t x) { return static_cast<std::uint32_t>(x); };
    const auto sext32 = [](std::uint32_t x) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(x))); };
    const auto base = [&](std::size_t k) -> std::uint64_t { return reg(a.at(k), 'r') == 0 ? 0 : r[reg(a.at(k), 'r')]; };
    const auto dform = [&](std::size_t k, unsigned* ra = nullptr) -> std::uint32_t { // "disp(rA)"
        const auto& t = a.at(k); const auto open = t.find('(');
        const unsigned n = reg(t.substr(open + 1, t.size() - open - 2), 'r');
        if (ra) *ra = n;
        return low((n == 0 ? 0 : r[n]) + static_cast<std::uint64_t>(simm(t.substr(0, open))));
    };
    const auto xform = [&](std::size_t k) -> std::uint32_t { return low(base(k) + r[reg(a.at(k + 1), 'r')]); };
    const auto record = [&](std::uint64_t v) { const auto s = static_cast<std::int64_t>(v); cr[0] = {s < 0, s > 0, s == 0, false}; };
    const auto target = [&](std::size_t k) { return static_cast<std::uint32_t>(std::stoul(a.at(k), nullptr, 16)); };
    const auto crf = [&](const std::string& t) { return static_cast<unsigned>(t.at(2) - '0'); };
    const auto branch_cond = [&](const std::string& stem, unsigned c) {
        const auto& x = cr[c];
        if (stem == "beq") return x.eq; if (stem == "bne") return !x.eq;
        if (stem == "blt") return x.lt; if (stem == "bge") return !x.lt;
        if (stem == "bgt") return x.gt; if (stem == "ble") return !x.gt;
        throw std::runtime_error("bad branch " + stem);
    };
    std::string stem = op;
    if (!stem.empty() && (stem.back() == '+' || stem.back() == '-')) stem.pop_back();
    // ---- branches ----
    if (stem == "b") { pc = target(0); return; }
    if (stem == "bl") {
        const auto t = target(0);
        if (auto s = stubs_.find(t); s != stubs_.end()) { const auto saved = lr; lr = next; s->second(*this); lr = saved; pc = next; return; }
        lr = next; pc = t; return;
    }
    if (stem == "blr") { pc = lr; return; }
    if (stem == "bctrl") {
        const auto t = low(ctr);
        if (auto s = stubs_.find(t); s != stubs_.end()) { const auto saved = lr; lr = next; s->second(*this); lr = saved; pc = next; return; }
        lr = next; pc = t; return;
    }
    if (stem == "bctr") { pc = low(ctr); return; }
    if (stem == "bdnz" || stem == "bdz") { --ctr; if ((low(ctr) != 0) == (stem == "bdnz")) pc = target(0); return; }
    if (stem == "beqlr" || stem == "bnelr" || stem == "bltlr" || stem == "bgelr" || stem == "bgtlr" || stem == "blelr") {
        const unsigned c = a.empty() ? 0 : crf(a.at(0));
        if (branch_cond(stem.substr(0, 3), c)) pc = lr;
        return;
    }
    if (stem == "beq" || stem == "bne" || stem == "blt" || stem == "bge" || stem == "bgt" || stem == "ble") {
        unsigned c = 0; std::size_t t = 0;
        if (a.size() == 2) { c = crf(a.at(0)); t = 1; }
        if (branch_cond(stem, c)) pc = target(t);
        return;
    }
    // ---- integer ----
    if (op == "li") { R(0) = static_cast<std::uint64_t>(simm(a.at(1))); return; }
    if (op == "lis") { R(0) = static_cast<std::uint64_t>(simm(a.at(1)) * 65536); return; }
    if (op == "mr") { R(0) = R(1); return; }
    if (op == "addi") { R(0) = base(1) + static_cast<std::uint64_t>(simm(a.at(2))); return; }
    if (op == "addis") { R(0) = base(1) + static_cast<std::uint64_t>(simm(a.at(2)) * 65536); return; }
    if (op == "add") { R(0) = R(1) + R(2); return; }
    if (op == "subf") { R(0) = R(2) - R(1); return; }
    if (op == "neg") { R(0) = 0 - R(1); return; }
    if (op == "addic." || op == "addic") { const auto x = R(1), k = static_cast<std::uint64_t>(simm(a.at(2))); R(0) = x + k; ca = R(0) < x; if (op.back() == '.') record(R(0)); return; }
    if (op == "subfic") { const auto x = R(1), k = static_cast<std::uint64_t>(simm(a.at(2))); R(0) = k - x; ca = x <= k; return; }
    if (op == "addze") { const auto x = R(1); R(0) = x + (ca ? 1 : 0); ca = ca && R(0) == 0; return; }
    if (op == "mullw") { R(0) = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(low(R(1)))) * static_cast<std::int32_t>(low(R(2)))); return; }
    if (op == "mulli") { R(0) = R(1) * static_cast<std::uint64_t>(simm(a.at(2))); return; }
    if (op == "or") { R(0) = R(1) | R(2); return; }
    if (op == "ori") { R(0) = R(1) | static_cast<std::uint64_t>(simm(a.at(2)) & 0xFFFF); return; }
    if (op == "cntlzw") { R(0) = static_cast<std::uint64_t>(std::countl_zero(low(R(1)))); return; }
    if (op == "slw") { const auto n = low(R(2)) & 63; R(0) = n & 32 ? 0 : static_cast<std::uint64_t>(low(R(1)) << n); return; }
    if (op == "srawi") {
        const auto n = static_cast<unsigned>(simm(a.at(2))); const auto x = static_cast<std::int32_t>(low(R(1)));
        R(0) = sext32(static_cast<std::uint32_t>(x >> n)); ca = x < 0 && (static_cast<std::uint32_t>(x) & ((1u << n) - 1)) != 0; return;
    }
    if (op == "rlwinm" || op == "rlwinm." || op == "rotlwi" || op == "clrlwi" || op == "rlwimi") {
        unsigned sh, mb, me;
        if (op == "rotlwi") { sh = static_cast<unsigned>(simm(a.at(2))); mb = 0; me = 31; }
        else if (op == "clrlwi") { sh = 0; mb = static_cast<unsigned>(simm(a.at(2))); me = 31; }
        else { sh = static_cast<unsigned>(simm(a.at(2))); mb = static_cast<unsigned>(simm(a.at(3))); me = static_cast<unsigned>(simm(a.at(4))); }
        const auto rot = std::rotl(low(R(1)), static_cast<int>(sh));
        const auto dup = std::uint64_t(rot) << 32 | rot;
        const auto mk = mask64(mb + 32, me + 32);
        R(0) = op == "rlwimi" ? ((dup & mk) | (R(0) & ~mk)) : (dup & mk);
        if (op == "rlwinm.") record(R(0));
        return;
    }
    if (op == "clrldi") { R(0) = R(1) & (~0ull >> static_cast<unsigned>(simm(a.at(2)))); return; }
    if (op == "cmpwi" || op == "cmplwi" || op == "cmpw" || op == "cmplw") {
        std::size_t k = 0; unsigned c = 0;
        if (a.size() == 3) { c = crf(a.at(0)); k = 1; }
        const bool imm = op.back() == 'i';
        const auto x = low(R(k));
        const auto y = imm ? static_cast<std::uint32_t>(simm(a.at(k + 1))) : low(R(k + 1));
        if (op.rfind("cmpl", 0) == 0) cr[c] = {x < y, x > y, x == y, false};
        else { const auto sx = static_cast<std::int32_t>(x), sy = static_cast<std::int32_t>(y); cr[c] = {sx < sy, sx > sy, sx == sy, false}; }
        return;
    }
    if (op == "mflr") { R(0) = lr; return; }
    if (op == "mtlr") { lr = low(R(0)); return; }
    if (op == "mtctr") { ctr = R(0); return; }
    if (op == "dcbt" || op == "dcbtst") return;
    // ---- integer memory ----
    unsigned update = 0;
    if (op == "lwz") { R(0) = mem.u32(dform(1)); return; }
    if (op == "lwzu") { const auto ea = dform(1, &update); R(0) = mem.u32(ea); r[update] = ea; return; }
    if (op == "lwzx") { R(0) = mem.u32(xform(1)); return; }
    if (op == "lhz") { R(0) = mem.u16(dform(1)); return; }
    if (op == "lhzx") { R(0) = mem.u16(xform(1)); return; }
    if (op == "lbz") { R(0) = mem.u8(dform(1)); return; }
    if (op == "lbzx") { R(0) = mem.u8(xform(1)); return; }
    if (op == "lbzu") { const auto ea = dform(1, &update); R(0) = mem.u8(ea); r[update] = ea; return; }
    if (op == "ld") { R(0) = mem.u64(dform(1)); return; }
    if (op == "stw") { mem.put32(dform(1), low(R(0))); return; }
    if (op == "stwu") { const auto ea = dform(1, &update); mem.put32(ea, low(R(0))); r[update] = ea; return; }
    if (op == "std") { mem.put64(dform(1), R(0)); return; }
    if (op == "sth") { mem.put16(dform(1), static_cast<std::uint16_t>(R(0))); return; }
    if (op == "sthx") { mem.put16(xform(1), static_cast<std::uint16_t>(R(0))); return; }
    if (op == "stb") { mem.put8(dform(1), static_cast<std::uint8_t>(R(0))); return; }
    if (op == "stbx") { mem.put8(xform(1), static_cast<std::uint8_t>(R(0))); return; }
    if (op == "stbu") { const auto ea = dform(1, &update); mem.put8(ea, static_cast<std::uint8_t>(R(0))); r[update] = ea; return; }
    // ---- FPU (singles through the Machine scalar backend) ----
    const auto single = [&](double d) { return std::bit_cast<std::uint32_t>(fl(d)); };
    const auto widen = [&](std::uint32_t w) { return static_cast<double>(std::bit_cast<float>(w)); };
    if (op == "lfs") { F(0) = widen(mem.u32(dform(1))); return; }
    if (op == "lfsx") { F(0) = widen(mem.u32(xform(1))); return; }
    if (op == "lfd") { F(0) = std::bit_cast<double>(mem.u64(dform(1))); return; }
    if (op == "stfs") { mem.put32(dform(1), single(F(0))); return; }
    if (op == "stfsu") { const auto ea = dform(1, &update); mem.put32(ea, single(F(0))); r[update] = ea; return; }
    if (op == "stfd") { mem.put64(dform(1), std::bit_cast<std::uint64_t>(F(0))); return; }
    if (op == "fadds") { F(0) = widen(m.fadds(single(F(1)), single(F(2)))); return; }
    if (op == "fsubs") { F(0) = widen(m.fsubs(single(F(1)), single(F(2)))); return; }
    if (op == "fmuls") { F(0) = widen(m.fmuls(single(F(1)), single(F(2)))); return; }
    if (op == "fmadds") { F(0) = widen(m.fmadds(single(F(1)), single(F(2)), single(F(3)))); return; }
    if (op == "frsp") { F(0) = static_cast<double>(fl(F(1))); return; }
    if (op == "fcfid") { F(0) = static_cast<double>(std::bit_cast<std::int64_t>(F(1))); return; }
    if (op == "fmr") { F(0) = F(1); return; }
    // ---- VMX ----
    std::string v = op;
    if (v.size() > 3 && v.ends_with("128")) v.resize(v.size() - 3);
    const auto line16 = [&](std::uint32_t ea) { V out; for (unsigned k = 0; k < 4; ++k) out[k] = mem.u32((ea & ~15u) + 4 * k); return out; };
    if (v == "lvx" || v == "lvewx") { Vr(0) = line16(xform(1)); return; }
    if (v == "stvx") { const auto ea = xform(1) & ~15u; for (unsigned k = 0; k < 4; ++k) mem.put32(ea + 4 * k, Vr(0)[k]); return; }
    if (v == "lvlx") {
        const auto ea = xform(1); std::array<std::uint8_t, 16> b{};
        for (unsigned k = 0; k < 16 - (ea & 15u); ++k) b[k] = mem.u8(ea + k);
        Vr(0) = listing::Machine::from_bytes(b); return;
    }
    if (v == "lvsl" || v == "lvsr") {
        const auto sh = xform(1) & 15u; std::array<std::uint8_t, 16> b{};
        for (unsigned k = 0; k < 16; ++k) b[k] = static_cast<std::uint8_t>(v == "lvsl" ? sh + k : 16 - sh + k);
        Vr(0) = listing::Machine::from_bytes(b); return;
    }
    if (v == "vspltisw") { Vr(0) = m.spltisw(static_cast<int>(simm(a.at(1)))); return; }
    if (v == "vspltisb") { Vr(0) = m.spltisb(static_cast<int>(simm(a.at(1)))); return; }
    if (v == "vspltw") { Vr(0) = m.spltw(Vr(1), static_cast<unsigned>(simm(a.at(2)))); return; }
    if (v == "vspltb") {
        const auto byte = listing::Machine::byte_of(Vr(1), static_cast<unsigned>(simm(a.at(2))));
        std::array<std::uint8_t, 16> b; b.fill(byte); Vr(0) = listing::Machine::from_bytes(b); return;
    }
    if (v == "vor") { Vr(0) = m.bor(Vr(1), Vr(2)); return; }
    if (v == "vandc") { Vr(0) = m.bandc(Vr(1), Vr(2)); return; }
    if (v == "vslw") { Vr(0) = m.slw(Vr(1), Vr(2)); return; }
    if (v == "vmrghw") { Vr(0) = m.mrghw(Vr(1), Vr(2)); return; }
    if (v == "vsel") { Vr(0) = m.sel(Vr(1), Vr(2), Vr(3)); return; }
    if (v == "vperm") { Vr(0) = m.perm(Vr(1), Vr(2), Vr(3)); return; }
    if (v == "vsububm") {
        std::array<std::uint8_t, 16> b; for (unsigned k = 0; k < 16; ++k) b[k] = static_cast<std::uint8_t>(listing::Machine::byte_of(Vr(1), k) - listing::Machine::byte_of(Vr(2), k));
        Vr(0) = listing::Machine::from_bytes(b); return;
    }
    if (v == "vsubuwm") { const V x = Vr(1), y = Vr(2); Vr(0) = listing::Machine::lanes([&](unsigned k) { return x[k] - y[k]; }); return; }
    if (v == "vsl" || v == "vsr") { // whole-vector bit shift by vB's low 3 bits (byte 15)
        const auto n = listing::Machine::byte_of(Vr(2), 15) & 7u; const V x = Vr(1); V out{};
        for (unsigned k = 0; k < 4; ++k) {
            if (v == "vsl") out[k] = n ? (x[k] << n) | (k < 3 ? x[k + 1] >> (32 - n) : 0) : x[k];
            else out[k] = n ? (x[k] >> n) | (k > 0 ? x[k - 1] << (32 - n) : 0) : x[k];
        }
        Vr(0) = out; return;
    }
    if (v == "vaddfp") { Vr(0) = m.add(Vr(1), Vr(2)); return; }
    if (v == "vsubfp") { Vr(0) = m.sub(Vr(1), Vr(2)); return; }
    if (v == "vmulfp") { Vr(0) = m.mul(Vr(1), Vr(2)); return; }
    if (v == "vmaddfp" || v == "vmaddcfp") { Vr(0) = m.madd(Vr(1), Vr(2), Vr(3)); return; }
    if (v == "vnmsubfp") { Vr(0) = m.nmsub(Vr(1), Vr(2), Vr(3)); return; }
    if (v == "vmaxfp") { Vr(0) = m.max(Vr(1), Vr(2)); return; }
    if (v == "vmsum4fp") { Vr(0) = m.dot4(Vr(1), Vr(2)); return; }
    if (v == "vcsxwfp") { Vr(0) = m.csxwfp(Vr(1), static_cast<unsigned>(simm(a.at(2)))); return; }
    if (v == "vcuxwfp") {
        const V x = Vr(1); const auto u = static_cast<unsigned>(simm(a.at(2)));
        Vr(0) = listing::Machine::lanes([&](unsigned k) { const float y = static_cast<float>(x[k]); return listing::w32(u ? m.o.feature.vector.multiply(y, listing::f32((127u - u) << 23)) : y); });
        return;
    }
    if (v == "vrfim" || v == "vrfin") {
        const V x = Vr(1);
        Vr(0) = listing::Machine::lanes([&](unsigned k) { const float y = listing::f32(x[k]); return listing::w32(v == "vrfim" ? std::floor(y) : std::nearbyint(y)); });
        return;
    }
    if (v == "vlogefp") { // estimate; callers here only floor log2 of small integers (82E895A8)
        const V x = Vr(1); Vr(0) = listing::Machine::lanes([&](unsigned k) { return listing::w32(std::log2(listing::f32(x[k]))); }); return;
    }
    if (v == "vupkd3d") {
        if (simm(a.at(2)) != 4 || Vr(1) != V{}) refuse(i, "vupkd3d128 only modelled for type 4 of zero");
        Vr(0) = {0x7FC00001u, 0x7FC00001u, 0x7FC00001u, 0x3F800000u}; // lanes 0..2 poisoned: callers use lane 3
        return;
    }
    if (v == "vrlimi") { Vr(0) = m.rlimi(Vr(0), Vr(1), static_cast<unsigned>(simm(a.at(2))), static_cast<unsigned>(simm(a.at(3)))); return; }
    if (v == "vpermwi") { Vr(0) = m.permwi(Vr(1), static_cast<unsigned>(simm(a.at(2)))); return; }
    if (v == "vsldoi") { Vr(0) = m.sldoi(Vr(1), Vr(2), static_cast<unsigned>(simm(a.at(3)))); return; }
    refuse(i, "unknown mnemonic " + op);
}
}
