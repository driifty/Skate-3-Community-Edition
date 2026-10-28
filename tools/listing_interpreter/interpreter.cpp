#include "interpreter.hpp"
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>

// Instruction semantics follow the PowerPC (64-bit, Xenon) and VMX128
// definitions; every mnemonic below is listed with its definition. Single and
// vector floating point go through listing::Machine (the injected arithmetic
// policy); doubles (floor 82F4DE80, fcfid) use host IEEE-754 binary64, which is
// the PowerPC double definition (round to nearest).
namespace skate3::research::interp {
using listing::V;
namespace {
constexpr std::uint32_t sentinel = 0xFFFFFFF0u;
[[noreturn]] void refuse(const Insn& i, const std::string& why) {
    throw std::runtime_error("REFUSED at " + i.text + ": " + why);
}

// X-macro of every supported mnemonic (vector names without the 128 suffix).
#define SKATE3_OPS(X) \
    X(b) X(bl) X(blr) X(bctrl) X(bctr) X(bdnz) X(bdz) X(bdnzf) X(bdzf) X(bdzlr) X(bdnzlr) \
    X(beq) X(bne) X(blt) X(bge) X(bgt) X(ble) X(beqlr) X(bnelr) X(bltlr) X(bgelr) X(bgtlr) X(blelr) \
    X(li) X(lis) X(mr) X(mr_) X(addi) X(addis) X(add) X(add_) X(subf) X(subf_) X(neg) X(addic) X(addic_) X(subfic) \
    X(addze) X(subfe) X(subfc) X(subfc_) X(mullw) X(mulli) X(mulld) X(divw) X(divw_) X(divwu) \
    X(or_) X(or__) X(ori) X(oris) X(xor_) X(xori) X(and_) X(and__) X(andc) X(andi_) X(nor) X(not_) \
    X(cntlzw) X(slw) X(srw) X(sraw) X(srawi) X(srawi_) X(sradi) X(extsb) X(extsh) X(extsw) \
    X(rlwinm) X(rlwinm_) X(rotlwi) X(clrlwi) X(clrlwi_) X(rlwimi) X(clrldi) X(rldicl) X(rldicr) X(rldimi) \
    X(cmpwi) X(cmplwi) X(cmpw) X(cmplw) X(cmpdi) X(cmpldi) X(cmpd) X(cmpld) \
    X(mflr) X(mtlr) X(mtctr) X(dcbt) X(dcbtst) X(dcbf) X(dcbzl) X(nop) X(twllei) \
    X(lwz) X(lwzu) X(lwzx) X(lhz) X(lhzu) X(lhzx) X(lbz) X(lbzu) X(lbzx) X(ld) X(ldu) \
    X(stw) X(stwu) X(stwx) X(std) X(stdu) X(sth) X(sthu) X(sthx) X(stb) X(stbu) X(stbx) X(lwarx) X(stwcx_) \
    X(lfs) X(lfsu) X(lfsx) X(lfd) X(stfs) X(stfsu) X(stfsx) X(stfd) X(stfiwx) \
    X(fadds) X(fsubs) X(fmuls) X(fdivs) X(fmadds) X(fmsubs) X(fnmsubs) X(fnmadds) X(frsp) X(fcfid) X(fctidz) X(fctiwz) \
    X(fmr) X(fneg) X(fabs) X(fsel) X(fcmpu) X(fadd) X(fsub) \
    X(lvx) X(lvewx) X(stvx) X(lvlx) X(stvlx) X(stvrx) X(lvsl) X(lvsr) X(vspltisw) X(vspltisb) X(vspltw) X(vspltb) \
    X(vor) X(vand) X(vandc) X(vxor) X(vnor) X(vslw) X(vmrghw) X(vmrglw) X(vsel) X(vperm) X(vsububm) X(vsubuwm) X(vsl) X(vsr) \
    X(vaddfp) X(vsubfp) X(vmulfp) X(vmaddfp) X(vmaddcfp) X(vnmsubfp) X(vmaxfp) X(vminfp) X(vmsum3fp) X(vmsum4fp) \
    X(vcsxwfp) X(vcuxwfp) X(vrfim) X(vrfin) X(vlogefp) X(vupkd3d) X(vrlimi) X(vpermwi) X(vsldoi) \
    X(vcmpgtfp) X(vcmpgtfp_) X(vrsqrtefp) X(vrefp) X(mfocrf)
enum Op : int {
    unknown = 0,
#define SKATE3_ENUM(n) op_##n,
    SKATE3_OPS(SKATE3_ENUM)
#undef SKATE3_ENUM
    op_count
};
const char* op_names[] = {"<unknown>",
#define SKATE3_NAME(n) #n,
    SKATE3_OPS(SKATE3_NAME)
#undef SKATE3_NAME
};
// Listing mnemonic -> Op name: '.' becomes '_', reserved words get '_'.
std::string canonical(std::string op) {
    if (!op.empty() && (op.back() == '+' || op.back() == '-')) op.pop_back(); // branch prediction hints
    bool record = false;
    if (!op.empty() && op.back() == '.') { record = true; op.pop_back(); }
    if (op.size() > 4 && op.ends_with("128")) op.resize(op.size() - 3);
    if (op == "or" || op == "xor" || op == "and" || op == "not") op += "_";
    if (record) op += "_";
    return op;
}

std::int64_t number(const std::string& s) { return std::stoll(s, nullptr, 0); }
std::int64_t regnum(const std::string& s) {
    if (s.size() < 2 || (s[0] != 'r' && s[0] != 'f' && s[0] != 'v')) throw std::runtime_error("bad register " + s);
    return std::stoll(s.substr(1));
}
std::int64_t crfield(const std::string& s) {
    if (s.size() != 3 || s.rfind("cr", 0) != 0) throw std::runtime_error("bad cr field " + s);
    return s[2] - '0';
}
std::int64_t crbit(const std::string& s) { // "4*crN+eq" or "eq" (cr0)
    const auto star = s.find("*cr");
    unsigned field = 0; std::string name = s;
    if (star != std::string::npos) { field = static_cast<unsigned>(s.at(star + 3) - '0'); name = s.substr(s.find('+') + 1); }
    const unsigned bit = name == "lt" ? 0 : name == "gt" ? 1 : name == "eq" ? 2 : name == "so" ? 3 : 99;
    if (bit == 99) throw std::runtime_error("bad cr bit " + s);
    return field * 4 + bit;
}
void displacement(const std::string& t, std::int64_t& disp, std::int64_t& base) {
    const auto open = t.find('(');
    if (open == std::string::npos || t.back() != ')') throw std::runtime_error("bad displacement " + t);
    disp = number(t.substr(0, open));
    base = regnum(t.substr(open + 1, t.size() - open - 2));
}
std::uint64_t mask64(unsigned mb, unsigned me) { // PowerPC MASK(mb, me), bit 0 = MSB
    const auto ones = [](unsigned from) { return from >= 64 ? 0ull : (~0ull >> from); };
    if (mb <= me) return ones(mb) & ~ones(me + 1);
    return ones(mb) | ~ones(me + 1);
}
float fl(double d) { return static_cast<float>(d); }
std::uint64_t sext32(std::uint32_t x) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(x))); }
std::uint32_t low(std::uint64_t x) { return static_cast<std::uint32_t>(x); }

// Decode operands into x[] (registers as numbers, displacements as disp+base).
void decode(Insn& i) {
    static const std::unordered_map<std::string, int> table = [] {
        std::unordered_map<std::string, int> t;
        for (int k = 1; k < op_count; ++k) t[op_names[k]] = k;
        return t;
    }();
    const auto it = table.find(canonical(i.op));
    i.code = it == table.end() ? unknown : it->second;
    const auto& a = i.args;
    const auto reg = [&](std::size_t k) { return regnum(a.at(k)); };
    const auto imm = [&](std::size_t k) { return number(a.at(k)); };
    switch (i.code) {
    case unknown: case op_blr: case op_bctrl: case op_bctr: case op_bdzlr: case op_bdnzlr: case op_nop: return;
    case op_b: case op_bl: case op_bdnz: case op_bdz: i.x[0] = number(a.at(0)); return;
    case op_bdnzf: case op_bdzf: i.x[0] = crbit(a.at(0)); i.x[1] = number(a.at(1)); return;
    case op_beq: case op_bne: case op_blt: case op_bge: case op_bgt: case op_ble:
        if (a.size() == 2) { i.x[0] = crfield(a[0]); i.x[1] = number(a[1]); } else { i.x[0] = 0; i.x[1] = number(a.at(0)); }
        return;
    case op_beqlr: case op_bnelr: case op_bltlr: case op_bgelr: case op_bgtlr: case op_blelr:
        i.x[0] = a.empty() ? 0 : crfield(a[0]); return;
    case op_cmpwi: case op_cmplwi: case op_cmpw: case op_cmplw: case op_cmpdi: case op_cmpldi: case op_cmpd: case op_cmpld: {
        std::size_t k = 0;
        if (a.size() == 3) { i.x[0] = crfield(a[0]); k = 1; }
        i.x[1] = reg(k);
        const bool immediate = i.code == op_cmpwi || i.code == op_cmplwi || i.code == op_cmpdi || i.code == op_cmpldi;
        i.x[2] = immediate ? imm(k + 1) : reg(k + 1);
        return;
    }
    case op_mflr: case op_mtlr: case op_mtctr: i.x[0] = reg(0); return;
    case op_fcmpu: i.x[0] = crfield(a.at(0)); i.x[1] = reg(1); i.x[2] = reg(2); return;
    case op_dcbt: case op_dcbtst: case op_dcbf: case op_dcbzl: i.x[0] = reg(0); i.x[1] = reg(1); return;
    case op_twllei: i.x[0] = reg(0); i.x[1] = imm(1); return;
    case op_lwz: case op_lwzu: case op_lhz: case op_lhzu: case op_lbz: case op_lbzu: case op_ld: case op_ldu:
    case op_stw: case op_stwu: case op_std: case op_stdu: case op_sth: case op_sthu: case op_stb: case op_stbu:
    case op_lfs: case op_lfsu: case op_lfd: case op_stfs: case op_stfsu: case op_stfd:
        i.x[0] = reg(0); displacement(a.at(1), i.x[1], i.x[2]); return;
    default: break;
    }
    // Remaining forms: every operand is a register or an immediate, in order.
    for (std::size_t k = 0; k < a.size() && k < 6; ++k) {
        const auto& t = a[k];
        i.x[k] = (t.size() >= 2 && (t[0] == 'r' || t[0] == 'f' || t[0] == 'v') && std::isdigit(static_cast<unsigned char>(t[1]))) ? regnum(t) : number(t);
    }
}
} // namespace

void Memory::map(std::uint32_t base, std::vector<std::uint8_t> bytes) { regions_[base] = std::move(bytes); last_size_ = 0; }
std::uint8_t* Memory::at(std::uint32_t address, std::size_t size) {
    if (address - last_base_ < last_size_ && address - last_base_ + size <= last_size_) return last_data_ + (address - last_base_);
    auto it = regions_.upper_bound(address);
    if (it == regions_.begin()) { char t[64]; std::snprintf(t, sizeof t, "unmapped guest address %08X", address); throw std::runtime_error(t); }
    --it;
    const std::uint64_t offset = address - it->first;
    if (offset + size > it->second.size()) {
        char text[64]; std::snprintf(text, sizeof text, "unmapped guest address %08X", address);
        throw std::runtime_error(text);
    }
    last_base_ = it->first; last_size_ = static_cast<std::uint32_t>(it->second.size()); last_data_ = it->second.data();
    return it->second.data() + offset;
}

Interpreter::Interpreter(JointBuildOps ops, std::uint32_t (*dot4)(const V&, const V&)) : m{ops}, op_counts_(op_count, 0) { m.dot4_policy = dot4; }

void Interpreter::load_listing(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open listing " + path);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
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
        try { decode(i); } catch (const std::exception&) { i.code = unknown; } // refused if executed
        code_[i.address] = std::move(i);
    }
}

std::map<std::string, std::uint64_t> Interpreter::histogram() const {
    std::map<std::string, std::uint64_t> out;
    for (int k = 1; k < op_count; ++k) if (op_counts_[k]) out[op_names[k]] = op_counts_[k];
    return out;
}

void Interpreter::call(std::uint32_t address) {
    lr = sentinel;
    std::uint32_t pc = address;
    while (pc != sentinel) {
        if (auto s = stubs_.find(pc); s != stubs_.end()) { s->second(*this); pc = lr; continue; } // tail call into a stub
        const auto it = code_.find(pc);
        if (it == code_.end()) { char t[64]; std::snprintf(t, sizeof t, "no listing for %08X", pc); throw std::runtime_error(t); }
        ++executed;
        if (!watches_.empty())
            if (auto w = watches_.find(pc); w != watches_.end()) w->second(*this);
        try {
            step(it->second, pc);
        } catch (const std::runtime_error& e) {
            const std::string what = e.what();
            if (what.rfind("REFUSED", 0) == 0 || what.find(" [at ") != std::string::npos) throw;
            std::string regs;
            if (debug_registers)
                for (int k = 0; k < 32; ++k) { char t[32]; std::snprintf(t, sizeof t, " r%d=%llx", k, static_cast<unsigned long long>(r[k])); regs += t; }
            throw std::runtime_error(what + " [at " + it->second.text + "]" + regs);
        }
    }
}

void Interpreter::step(const Insn& i, std::uint32_t& pc) {
    const auto* x = i.x;
    const std::uint32_t next = pc + 4;
    pc = next;
    ++op_counts_[static_cast<std::size_t>(i.code)];
    auto& v = m.v;
    const auto R = [&](int k) -> std::uint64_t& { return r[x[k]]; };
    const auto F = [&](int k) -> double& { return f[x[k]]; };
    const auto Vr = [&](int k) -> V& { return v.at(static_cast<std::size_t>(x[k])); };
    const auto base = [&](int k) -> std::uint64_t { return x[k] == 0 ? 0 : r[x[k]]; };
    const auto ea_d = [&]() { return low(base(2) + static_cast<std::uint64_t>(x[1])); };        // disp(rA), rA=0 -> 0
    const auto ea_x = [&]() { return low(base(1) + r[x[2]]); };                                 // rA|0 + rB
    const auto record = [&](std::uint64_t value) { const auto s = static_cast<std::int64_t>(value); cr[0] = {s < 0, s > 0, s == 0, false}; };
    const auto cond = [&](int code, unsigned field) {
        const auto& c = cr[field];
        switch (code) {
        case op_beq: case op_beqlr: return c.eq;
        case op_bne: case op_bnelr: return !c.eq;
        case op_blt: case op_bltlr: return c.lt;
        case op_bge: case op_bgelr: return !c.lt;
        case op_bgt: case op_bgtlr: return c.gt;
        default: return !c.gt; // ble, blelr
        }
    };
    const auto crbit_value = [&](std::int64_t bit) {
        const auto& c = cr[bit / 4];
        switch (bit % 4) { case 0: return c.lt; case 1: return c.gt; case 2: return c.eq; default: return c.so; }
    };
    const auto call_or_stub = [&](std::uint32_t target) {
        if (auto s = stubs_.find(target); s != stubs_.end()) { const auto saved = lr; lr = next; s->second(*this); lr = saved; pc = next; return; }
        lr = next; pc = target;
    };
    const auto single = [&](double d) { return std::bit_cast<std::uint32_t>(fl(d)); };
    const auto widen = [&](std::uint32_t w) { return static_cast<double>(std::bit_cast<float>(w)); };
    const auto line16 = [&](std::uint32_t ea) { V out; for (unsigned k = 0; k < 4; ++k) out[k] = mem.u32((ea & ~15u) + 4 * k); return out; };
    const auto rotate_mask32 = [&](std::uint32_t value, unsigned sh, unsigned mb, unsigned me) {
        const auto rot = std::rotl(value, static_cast<int>(sh));
        return (std::uint64_t(rot) << 32 | rot) & mask64(mb + 32, me + 32); // ROTL32 replicated, MASK(mb+32, me+32)
    };
    switch (i.code) {
    // ---- branches (PowerPC B / BC / BCLR / BCCTR forms) ----
    case op_b: pc = static_cast<std::uint32_t>(x[0]); return;
    case op_bl: call_or_stub(static_cast<std::uint32_t>(x[0])); return;
    case op_blr: pc = lr; return;
    case op_bctrl: call_or_stub(low(ctr)); return;
    case op_bctr: pc = low(ctr); return;
    case op_bdnz: case op_bdz: --ctr; if ((low(ctr) != 0) == (i.code == op_bdnz)) pc = static_cast<std::uint32_t>(x[0]); return;
    case op_bdzlr: case op_bdnzlr: --ctr; if ((low(ctr) != 0) == (i.code == op_bdnzlr)) pc = lr; return;
    // bdnzf/bdzf BI,target: CTR -= 1; branch if (CTR != 0 / CTR == 0) AND CR[BI] == 0 (BO = 0b0000x / 0b0001x).
    case op_bdnzf: case op_bdzf: --ctr; if ((low(ctr) != 0) == (i.code == op_bdnzf) && !crbit_value(x[0])) pc = static_cast<std::uint32_t>(x[1]); return;
    case op_beq: case op_bne: case op_blt: case op_bge: case op_bgt: case op_ble: if (cond(i.code, static_cast<unsigned>(x[0]))) pc = static_cast<std::uint32_t>(x[1]); return;
    case op_beqlr: case op_bnelr: case op_bltlr: case op_bgelr: case op_bgtlr: case op_blelr: if (cond(i.code, static_cast<unsigned>(x[0]))) pc = lr; return;
    // ---- integer ----
    case op_li: R(0) = static_cast<std::uint64_t>(x[1]); return;
    case op_lis: R(0) = static_cast<std::uint64_t>(x[1] * 65536); return;
    case op_mr: R(0) = R(1); return;
    case op_mr_: R(0) = R(1); record(R(0)); return;           // or. rA,rS,rS
    case op_addi: R(0) = base(1) + static_cast<std::uint64_t>(x[2]); return;
    case op_addis: R(0) = base(1) + static_cast<std::uint64_t>(x[2] * 65536); return;
    case op_add: R(0) = R(1) + R(2); return;
    case op_add_: R(0) = R(1) + R(2); record(R(0)); return;
    case op_subf: R(0) = R(2) - R(1); return;
    case op_subf_: R(0) = R(2) - R(1); record(R(0)); return;
    case op_neg: R(0) = 0 - R(1); return;
    case op_addic: case op_addic_: { const auto a = R(1), k = static_cast<std::uint64_t>(x[2]); R(0) = a + k; ca = R(0) < a; if (i.code == op_addic_) record(R(0)); return; }
    case op_subfic: { const auto a = R(1), k = static_cast<std::uint64_t>(x[2]); R(0) = k - a; ca = a <= k; return; }
    case op_addze: { const auto a = R(1); R(0) = a + (ca ? 1 : 0); ca = ca && R(0) == 0; return; }
    // subfe rD,rA,rB: rD = ~rA + rB + CA, CA = carry out of the 64-bit sum.
    case op_subfe: { const auto a = ~R(1), b = R(2); const auto t = a + b; const bool c1 = t < a; const auto s = t + (ca ? 1 : 0); ca = c1 || s < t; R(0) = s; return; }
    // subfc rD,rA,rB: rD = rB - rA (= ~rA + rB + 1), CA = (rB >= rA) unsigned 64-bit.
    case op_subfc: case op_subfc_: { const auto a = R(1), b = R(2); R(0) = b - a; ca = b >= a; if (i.code == op_subfc_) record(R(0)); return; }
    case op_mullw: R(0) = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(low(R(1)))) * static_cast<std::int32_t>(low(R(2)))); return;
    case op_mulli: R(0) = R(1) * static_cast<std::uint64_t>(x[2]); return;
    case op_mulld: R(0) = R(1) * R(2); return;                // low 64 bits of the product
    // divw: signed 32-bit quotient (low word; high word undefined in the ISA, sign-extended here);
    // division by zero and INT_MIN/-1 are undefined: refused.
    case op_divw: case op_divw_: {
        const auto a = static_cast<std::int32_t>(low(R(1))), b = static_cast<std::int32_t>(low(R(2)));
        if (b == 0 || (a == std::numeric_limits<std::int32_t>::min() && b == -1)) refuse(i, "undefined divw operands");
        const auto q = a / b; R(0) = sext32(static_cast<std::uint32_t>(q));
        if (i.code == op_divw_) cr[0] = {q < 0, q > 0, q == 0, false}; // CR0 from the defined 32-bit quotient
        return;
    }
    case op_divwu: { const auto a = low(R(1)), b = low(R(2)); if (b == 0) refuse(i, "divwu by zero"); R(0) = a / b; return; }
    case op_or_: R(0) = R(1) | R(2); return;
    case op_or__: R(0) = R(1) | R(2); record(R(0)); return;
    case op_ori: R(0) = R(1) | static_cast<std::uint64_t>(x[2] & 0xFFFF); return;
    case op_oris: R(0) = R(1) | (static_cast<std::uint64_t>(x[2] & 0xFFFF) << 16); return;
    case op_xor_: R(0) = R(1) ^ R(2); return;
    case op_xori: R(0) = R(1) ^ static_cast<std::uint64_t>(x[2] & 0xFFFF); return;
    case op_and_: R(0) = R(1) & R(2); return;
    case op_and__: R(0) = R(1) & R(2); record(R(0)); return;
    case op_andc: R(0) = R(1) & ~R(2); return;
    case op_andi_: R(0) = R(1) & static_cast<std::uint64_t>(x[2] & 0xFFFF); record(R(0)); return; // andi. always records
    case op_nor: R(0) = ~(R(1) | R(2)); return;
    case op_not_: R(0) = ~R(1); return;                        // nor rA,rS,rS
    case op_cntlzw: R(0) = static_cast<std::uint64_t>(std::countl_zero(low(R(1)))); return;
    case op_slw: { const auto n = low(R(2)) & 63; R(0) = n & 32 ? 0 : static_cast<std::uint64_t>(low(R(1)) << n); return; }
    case op_srw: { const auto n = low(R(2)) & 63; R(0) = n & 32 ? 0 : static_cast<std::uint64_t>(low(R(1)) >> n); return; }
    case op_sraw: { // arithmetic shift of the low word by rB[58:63]; CA = negative and 1-bits lost
        const auto n = low(R(2)) & 63; const auto s = static_cast<std::int32_t>(low(R(1)));
        const std::int32_t out = n >= 32 ? (s < 0 ? -1 : 0) : (s >> n);
        ca = s < 0 && (n >= 32 ? true : (static_cast<std::uint32_t>(s) & ((1u << n) - 1)) != 0);
        R(0) = sext32(static_cast<std::uint32_t>(out)); return;
    }
    case op_srawi: case op_srawi_: { // srawi[.]: arithmetic shift of the low word, sign-extended; CA = negative and 1-bits lost
        const auto n = static_cast<unsigned>(x[2]); const auto s = static_cast<std::int32_t>(low(R(1)));
        R(0) = sext32(static_cast<std::uint32_t>(s >> n)); ca = s < 0 && (static_cast<std::uint32_t>(s) & ((1u << n) - 1)) != 0;
        if (i.code == op_srawi_) record(R(0));
        return;
    }
    case op_sradi: { // 64-bit arithmetic shift; CA = negative and 1-bits lost
        const auto n = static_cast<unsigned>(x[2]); const auto s = static_cast<std::int64_t>(R(1));
        R(0) = static_cast<std::uint64_t>(n ? s >> n : s); ca = s < 0 && n && (static_cast<std::uint64_t>(s) & ((1ull << n) - 1)) != 0; return;
    }
    case op_extsb: R(0) = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int8_t>(R(1)))); return;
    case op_extsh: R(0) = static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int16_t>(R(1)))); return;
    case op_extsw: R(0) = sext32(low(R(1))); return;
    case op_rlwinm: case op_rlwinm_: R(0) = rotate_mask32(low(R(1)), static_cast<unsigned>(x[2]), static_cast<unsigned>(x[3]), static_cast<unsigned>(x[4])); if (i.code == op_rlwinm_) record(R(0)); return;
    case op_rotlwi: R(0) = rotate_mask32(low(R(1)), static_cast<unsigned>(x[2]), 0, 31); return;
    case op_clrlwi: case op_clrlwi_: R(0) = rotate_mask32(low(R(1)), 0, static_cast<unsigned>(x[2]), 31); if (i.code == op_clrlwi_) record(R(0)); return;
    case op_rlwimi: { // insert ROTL32(rS, SH) (replicated) under MASK(MB+32, ME+32)
        const auto rot = std::rotl(low(R(1)), static_cast<int>(x[2]));
        const auto mk = mask64(static_cast<unsigned>(x[3]) + 32, static_cast<unsigned>(x[4]) + 32);
        R(0) = ((std::uint64_t(rot) << 32 | rot) & mk) | (R(0) & ~mk); return;
    }
    case op_clrldi: R(0) = R(1) & (~0ull >> static_cast<unsigned>(x[2])); return;
    // rldicl rA,rS,SH,MB: ROTL64(rS, SH) & MASK(MB, 63); rldicr: & MASK(0, ME); rldimi: insert under MASK(MB, 63-SH).
    case op_rldicl: R(0) = std::rotl(R(1), static_cast<int>(x[2])) & mask64(static_cast<unsigned>(x[3]), 63); return;
    case op_rldicr: R(0) = std::rotl(R(1), static_cast<int>(x[2])) & mask64(0, static_cast<unsigned>(x[3])); return;
    case op_rldimi: { const auto mk = mask64(static_cast<unsigned>(x[3]), 63 - static_cast<unsigned>(x[2])); R(0) = (std::rotl(R(1), static_cast<int>(x[2])) & mk) | (R(0) & ~mk); return; }
    case op_cmpwi: case op_cmplwi: case op_cmpw: case op_cmplw: {
        const bool immediate = i.code == op_cmpwi || i.code == op_cmplwi;
        const auto a = low(r[x[1]]);
        const auto b = immediate ? static_cast<std::uint32_t>(x[2]) : low(r[x[2]]);
        if (i.code == op_cmplwi || i.code == op_cmplw) cr[x[0]] = {a < b, a > b, a == b, false};
        else { const auto sa = static_cast<std::int32_t>(a), sb = static_cast<std::int32_t>(b); cr[x[0]] = {sa < sb, sa > sb, sa == sb, false}; }
        return;
    }
    case op_cmpdi: case op_cmpldi: case op_cmpd: case op_cmpld: {
        const bool immediate = i.code == op_cmpdi || i.code == op_cmpldi;
        const auto a = r[x[1]];
        const auto b = immediate ? static_cast<std::uint64_t>(x[2]) : r[x[2]];
        if (i.code == op_cmpldi || i.code == op_cmpld) cr[x[0]] = {a < b, a > b, a == b, false};
        else { const auto sa = static_cast<std::int64_t>(a), sb = static_cast<std::int64_t>(b); cr[x[0]] = {sa < sb, sa > sb, sa == sb, false}; }
        return;
    }
    // mfocrf rD,FXM (one field selected): CR field n -> bits 4n..4n+3 (MSB-first) of the
    // low word; the other bits are undefined in the ISA (zero here, never read: the
    // listings extract the selected bit with rlwinm). FXM must select exactly one field.
    case op_mfocrf: {
        const auto fxm = static_cast<unsigned>(x[1]);
        if (std::popcount(fxm) != 1 || fxm > 0xFF) refuse(i, "mfocrf needs exactly one field");
        const unsigned n = 7u - static_cast<unsigned>(std::countr_zero(fxm));
        const auto& c = cr[n];
        const std::uint32_t nibble = (c.lt ? 8u : 0u) | (c.gt ? 4u : 0u) | (c.eq ? 2u : 0u) | (c.so ? 1u : 0u);
        R(0) = std::uint64_t{nibble} << (28 - 4 * n); return;
    }
    case op_mflr: R(0) = lr; return;
    case op_mtlr: lr = low(R(0)); return;
    case op_mtctr: ctr = R(0); return;
    case op_dcbt: case op_dcbtst: case op_dcbf: case op_nop: return; // cache hints / flush: no architectural data effect
    // dcbzl rA,rB: zero the 128-byte cache line containing EA (Xenon line size).
    case op_dcbzl: { const auto ea = low(base(0) + r[x[1]]) & ~127u; std::memset(mem.at(ea, 128), 0, 128); return; }
    // twllei rA,SI (tw TO=6): trap if rA <=u SI or rA == SI; a taken trap is refused.
    case op_twllei: if (low(R(0)) <= static_cast<std::uint32_t>(x[1])) refuse(i, "trap taken"); return;
    // ---- integer memory (big-endian; update forms write EA to rA) ----
    case op_lwz: R(0) = mem.u32(ea_d()); return;
    case op_lwzu: { const auto ea = ea_d(); R(0) = mem.u32(ea); r[x[2]] = ea; return; }
    case op_lwzx: R(0) = mem.u32(ea_x()); return;
    case op_lhz: R(0) = mem.u16(ea_d()); return;
    case op_lhzu: { const auto ea = ea_d(); R(0) = mem.u16(ea); r[x[2]] = ea; return; }
    case op_lhzx: R(0) = mem.u16(ea_x()); return;
    case op_lbz: R(0) = mem.u8(ea_d()); return;
    case op_lbzu: { const auto ea = ea_d(); R(0) = mem.u8(ea); r[x[2]] = ea; return; }
    case op_lbzx: R(0) = mem.u8(ea_x()); return;
    case op_ld: R(0) = mem.u64(ea_d()); return;
    case op_ldu: { const auto ea = ea_d(); R(0) = mem.u64(ea); r[x[2]] = ea; return; }
    case op_stw: mem.put32(ea_d(), low(R(0))); return;
    case op_stwu: { const auto ea = ea_d(); mem.put32(ea, low(R(0))); r[x[2]] = ea; return; }
    case op_stwx: mem.put32(ea_x(), low(R(0))); return;
    case op_std: mem.put64(ea_d(), R(0)); return;
    case op_stdu: { const auto ea = ea_d(); mem.put64(ea, R(0)); r[x[2]] = ea; return; }
    case op_sth: mem.put16(ea_d(), static_cast<std::uint16_t>(R(0))); return;
    case op_sthu: { const auto ea = ea_d(); mem.put16(ea, static_cast<std::uint16_t>(R(0))); r[x[2]] = ea; return; }
    case op_sthx: mem.put16(ea_x(), static_cast<std::uint16_t>(R(0))); return;
    case op_stb: mem.put8(ea_d(), static_cast<std::uint8_t>(R(0))); return;
    case op_stbu: { const auto ea = ea_d(); mem.put8(ea, static_cast<std::uint8_t>(R(0))); r[x[2]] = ea; return; }
    case op_stbx: mem.put8(ea_x(), static_cast<std::uint8_t>(R(0))); return;
    // lwarx/stwcx.: load-reserve / store-conditional. One guest thread: the store
    // succeeds (CR0.EQ = 1) exactly when the reservation from lwarx is still held.
    case op_lwarx: { const auto ea = ea_x(); R(0) = mem.u32(ea); reservation_ = true; reservation_address_ = ea; return; }
    case op_stwcx_: {
        const auto ea = ea_x(); const bool ok = reservation_ && reservation_address_ == ea;
        if (ok) mem.put32(ea, low(R(0)));
        reservation_ = false; cr[0] = {false, false, ok, false}; return;
    }
    // ---- FPU (singles through the Machine scalar backend; doubles host binary64) ----
    case op_lfs: F(0) = widen(mem.u32(ea_d())); return;
    case op_lfsu: { const auto ea = ea_d(); F(0) = widen(mem.u32(ea)); r[x[2]] = ea; return; }
    case op_lfsx: F(0) = widen(mem.u32(ea_x())); return;
    case op_lfd: F(0) = std::bit_cast<double>(mem.u64(ea_d())); return;
    case op_stfs: mem.put32(ea_d(), single(F(0))); return;
    case op_stfsu: { const auto ea = ea_d(); mem.put32(ea, single(F(0))); r[x[2]] = ea; return; }
    case op_stfsx: mem.put32(ea_x(), single(F(0))); return;
    case op_stfd: mem.put64(ea_d(), std::bit_cast<std::uint64_t>(F(0))); return;
    case op_stfiwx: mem.put32(ea_x(), low(std::bit_cast<std::uint64_t>(F(0)))); return; // low word of the FPR bits
    case op_fadds: F(0) = widen(m.fadds(single(F(1)), single(F(2)))); return;
    case op_fsubs: F(0) = widen(m.fsubs(single(F(1)), single(F(2)))); return;
    case op_fmuls: F(0) = widen(m.fmuls(single(F(1)), single(F(2)))); return;
    case op_fdivs: F(0) = widen(m.fdivs(single(F(1)), single(F(2)))); return;
    case op_fmadds: F(0) = widen(m.fmadds(single(F(1)), single(F(2)), single(F(3)))); return;          // a*c + b
    case op_fmsubs: F(0) = widen(m.fmadds(single(F(1)), single(F(2)), single(F(3)) ^ 0x80000000u)); return; // a*c - b, one rounding
    case op_fnmsubs: F(0) = widen(listing::Machine::fneg(m.fmadds(single(F(1)), single(F(2)), single(F(3)) ^ 0x80000000u))); return; // -(a*c - b)
    case op_fnmadds: F(0) = widen(listing::Machine::fneg(m.fmadds(single(F(1)), single(F(2)), single(F(3))))); return; // -(a*c + b)
    case op_frsp: F(0) = static_cast<double>(fl(F(1))); return;
    case op_fcfid: F(0) = static_cast<double>(std::bit_cast<std::int64_t>(F(1))); return;
    // fctidz: binary64 -> int64 rounding toward zero; NaN and too-small saturate to 0x8000..., too-large to 0x7FFF...
    case op_fctidz: {
        const double d = F(1); std::int64_t out;
        if (std::isnan(d) || d <= -9223372036854775808.0) out = std::numeric_limits<std::int64_t>::min();
        else if (d >= 9223372036854775808.0) out = std::numeric_limits<std::int64_t>::max();
        else out = static_cast<std::int64_t>(d);
        F(0) = std::bit_cast<double>(out); return;
    }
    // fctiwz: binary64 -> int32 toward zero, saturating (NaN -> 0x80000000) into the
    // low word; the high word is undefined in the ISA (zero here; only stfd+lwz of
    // the low word / stfiwx consume it in these listings).
    case op_fctiwz: {
        const double d = F(1); std::int32_t out;
        if (std::isnan(d) || d <= -2147483648.0) out = std::numeric_limits<std::int32_t>::min();
        else if (d >= 2147483647.0) out = std::numeric_limits<std::int32_t>::max();
        else out = static_cast<std::int32_t>(d);
        F(0) = std::bit_cast<double>(static_cast<std::uint64_t>(static_cast<std::uint32_t>(out))); return;
    }
    case op_fmr: F(0) = F(1); return;
    case op_fneg: F(0) = std::bit_cast<double>(std::bit_cast<std::uint64_t>(F(1)) ^ 0x8000000000000000ull); return;
    case op_fabs: F(0) = std::bit_cast<double>(std::bit_cast<std::uint64_t>(F(1)) & 0x7FFFFFFFFFFFFFFFull); return;
    case op_fsel: F(0) = F(1) >= 0.0 ? F(2) : F(3); return; // fsel fD,fA,fC,fB: fA >= 0 (incl. -0) -> fC, else (incl. NaN) fB
    case op_fcmpu: { // unordered sets FU (SO slot) only
        const double a = f[x[1]], b = f[x[2]];
        cr[x[0]] = std::isnan(a) || std::isnan(b) ? Cr{false, false, false, true} : Cr{a < b, a > b, a == b, false};
        return;
    }
    case op_fadd: F(0) = F(1) + F(2); return;   // binary64, round to nearest
    case op_fsub: F(0) = F(1) - F(2); return;
    // ---- VMX / VMX128 ----
    case op_lvx: case op_lvewx: Vr(0) = line16(ea_x()); return; // lvewx: the addressed word lands in its lane; others undefined (loaded)
    case op_stvx: { const auto ea = ea_x() & ~15u; for (unsigned k = 0; k < 4; ++k) mem.put32(ea + 4 * k, Vr(0)[k]); return; }
    case op_lvlx: {
        const auto ea = ea_x(); std::array<std::uint8_t, 16> b{};
        for (unsigned k = 0; k < 16 - (ea & 15u); ++k) b[k] = mem.u8(ea + k);
        Vr(0) = listing::Machine::from_bytes(b); return;
    }
    // stvlx: store bytes 0..(15 - EA%16) of vS from EA up to the 16-byte boundary.
    case op_stvlx: { const auto ea = ea_x(); const V s = Vr(0); for (unsigned k = 0; k < 16 - (ea & 15u); ++k) mem.put8(ea + k, listing::Machine::byte_of(s, k)); return; }
    // stvrx: store the last EA%16 bytes of vS into the block before EA (nothing when aligned).
    case op_stvrx: { const auto ea = ea_x(); const auto n = ea & 15u; const V s = Vr(0); for (unsigned k = 0; k < n; ++k) mem.put8((ea & ~15u) + k, listing::Machine::byte_of(s, 16 - n + k)); return; }
    case op_lvsl: case op_lvsr: {
        const auto sh = ea_x() & 15u; std::array<std::uint8_t, 16> b{};
        for (unsigned k = 0; k < 16; ++k) b[k] = static_cast<std::uint8_t>(i.code == op_lvsl ? sh + k : 16 - sh + k);
        Vr(0) = listing::Machine::from_bytes(b); return;
    }
    case op_vspltisw: Vr(0) = m.spltisw(static_cast<int>(x[1])); return;
    case op_vspltisb: Vr(0) = m.spltisb(static_cast<int>(x[1])); return;
    case op_vspltw: Vr(0) = m.spltw(Vr(1), static_cast<unsigned>(x[2])); return;
    case op_vspltb: { const auto byte = listing::Machine::byte_of(Vr(1), static_cast<unsigned>(x[2])); std::array<std::uint8_t, 16> b; b.fill(byte); Vr(0) = listing::Machine::from_bytes(b); return; }
    case op_vor: Vr(0) = m.bor(Vr(1), Vr(2)); return;
    case op_vand: Vr(0) = m.band(Vr(1), Vr(2)); return;
    case op_vandc: Vr(0) = m.bandc(Vr(1), Vr(2)); return;
    case op_vxor: Vr(0) = m.bxor(Vr(1), Vr(2)); return;
    case op_vnor: Vr(0) = m.bnor(Vr(1), Vr(2)); return;
    case op_vslw: Vr(0) = m.slw(Vr(1), Vr(2)); return;
    case op_vmrghw: Vr(0) = m.mrghw(Vr(1), Vr(2)); return;
    case op_vmrglw: Vr(0) = m.mrglw(Vr(1), Vr(2)); return;
    case op_vsel: Vr(0) = m.sel(Vr(1), Vr(2), Vr(3)); return;
    case op_vperm: Vr(0) = m.perm(Vr(1), Vr(2), Vr(3)); return;
    case op_vsububm: { std::array<std::uint8_t, 16> b; for (unsigned k = 0; k < 16; ++k) b[k] = static_cast<std::uint8_t>(listing::Machine::byte_of(Vr(1), k) - listing::Machine::byte_of(Vr(2), k)); Vr(0) = listing::Machine::from_bytes(b); return; }
    case op_vsubuwm: { const V a = Vr(1), b = Vr(2); Vr(0) = listing::Machine::lanes([&](unsigned k) { return a[k] - b[k]; }); return; }
    case op_vsl: case op_vsr: { // whole-vector bit shift by vB's low 3 bits (byte 15)
        const auto n = listing::Machine::byte_of(Vr(2), 15) & 7u; const V a = Vr(1); V out{};
        for (unsigned k = 0; k < 4; ++k) {
            if (i.code == op_vsl) out[k] = n ? (a[k] << n) | (k < 3 ? a[k + 1] >> (32 - n) : 0) : a[k];
            else out[k] = n ? (a[k] >> n) | (k > 0 ? a[k - 1] << (32 - n) : 0) : a[k];
        }
        Vr(0) = out; return;
    }
    case op_vaddfp: Vr(0) = m.add(Vr(1), Vr(2)); return;
    case op_vsubfp: Vr(0) = m.sub(Vr(1), Vr(2)); return;
    case op_vmulfp: Vr(0) = m.mul(Vr(1), Vr(2)); return;
    case op_vmaddfp: case op_vmaddcfp: Vr(0) = m.madd(Vr(1), Vr(2), Vr(3)); return;
    case op_vnmsubfp: Vr(0) = m.nmsub(Vr(1), Vr(2), Vr(3)); return;
    case op_vmaxfp: Vr(0) = m.max(Vr(1), Vr(2)); return;
    case op_vminfp: Vr(0) = m.min(Vr(1), Vr(2)); return;
    case op_vmsum3fp: Vr(0) = m.dot3(Vr(1), Vr(2)); return;
    case op_vmsum4fp: Vr(0) = m.dot4(Vr(1), Vr(2)); return;
    case op_vcsxwfp: Vr(0) = m.csxwfp(Vr(1), static_cast<unsigned>(x[2])); return;
    case op_vcuxwfp: {
        const V a = Vr(1); const auto u = static_cast<unsigned>(x[2]);
        Vr(0) = listing::Machine::lanes([&](unsigned k) { const float y = static_cast<float>(a[k]); return listing::w32(u ? m.o.feature.vector.multiply(y, listing::f32((127u - u) << 23)) : y); });
        return;
    }
    case op_vrfim: case op_vrfin: {
        const V a = Vr(1);
        Vr(0) = listing::Machine::lanes([&](unsigned k) { const float y = listing::f32(a[k]); return listing::w32(i.code == op_vrfim ? std::floor(y) : std::nearbyint(y)); });
        return;
    }
    case op_vlogefp: { // estimate; callers here only floor log2 of small integers (82E895A8)
        const V a = Vr(1); Vr(0) = listing::Machine::lanes([&](unsigned k) { return listing::w32(std::log2(listing::f32(a[k]))); }); return;
    }
    case op_vupkd3d:
        if (x[2] != 4 || Vr(1) != V{}) refuse(i, "vupkd3d128 only modelled for type 4 of zero");
        Vr(0) = {0x7FC00001u, 0x7FC00001u, 0x7FC00001u, 0x3F800000u}; // lanes 0..2 poisoned: callers use lane 3
        return;
    case op_vrlimi: Vr(0) = m.rlimi(Vr(0), Vr(1), static_cast<unsigned>(x[2]), static_cast<unsigned>(x[3])); return;
    case op_vpermwi: Vr(0) = m.permwi(Vr(1), static_cast<unsigned>(x[2])); return;
    case op_vsldoi: Vr(0) = m.sldoi(Vr(1), Vr(2), static_cast<unsigned>(x[3])); return;
    // vcmpgtfp(128)[.]: lane mask a > b through the policy compare; the record
    // form sets CR6 (all true -> LT, all false -> EQ).
    case op_vcmpgtfp: Vr(0) = m.cmpgtfp(Vr(1), Vr(2)); return;
    case op_vcmpgtfp_: Vr(0) = m.cmpgtfp(Vr(1), Vr(2)); { const auto c = listing::record_cr6(Vr(0)); cr[6] = {c.lt, c.gt, c.eq, c.so}; } return;
    case op_vrsqrtefp: Vr(0) = m.rsqrte(Vr(1)); return;   // reciprocal square root estimate (policy)
    case op_vrefp: Vr(0) = m.refp(Vr(1)); return;         // reciprocal estimate (policy)
    default: refuse(i, "unknown mnemonic " + i.op);
    }
}
}
