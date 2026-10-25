// Xbox 360 shader object parser tests: a synthetic object built in memory with
// the documented layout. Real shaders_final.big checks live in the inventory tool.
#include "skate3/assets/xenos_shader.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/game_data.hpp"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <map>
#include <bit>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

using namespace skate3::assets;

namespace {
unsigned checks = 0;
void require(bool condition, const char* label) { ++checks; if (!condition) throw std::runtime_error(label); }
template <class F> void rejects(F action, const char* label) {
    bool rejected = false;
    try { action(); } catch (const std::exception&) { rejected = true; }
    require(rejected, label);
}

struct BE {
    std::vector<std::uint8_t> b;
    std::size_t at() const { return b.size(); }
    void u32(std::uint32_t v) { for (int s = 24; s >= 0; s -= 8) b.push_back(static_cast<std::uint8_t>(v >> s)); }
    void u16(std::uint16_t v) { b.push_back(static_cast<std::uint8_t>(v >> 8)); b.push_back(static_cast<std::uint8_t>(v)); }
    void str(const std::string& s) { b.insert(b.end(), s.begin(), s.end()); b.push_back(0); }
    void pad4() { while (b.size() % 4) b.push_back(0); }
    void put32(std::size_t at, std::uint32_t v) { for (int i = 0; i < 4; ++i) b[at + i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
};

std::vector<std::uint8_t> make_shader(bool corrupt_sizes = false) {
    BE o;
    o.u32(0x102A1101u); // vertex
    o.u32(0); o.u32(0); // virtual / physical sizes, patched below
    o.u32(0x24);
    o.u32(0); o.u32(0); o.u32(0); // ctab block, definitions, descriptor offsets (patched)
    o.u32(0); o.u32(0); o.u32(0); // +0x1C, +0x20, +0x24 zero words
    const std::string path = "D:\\P4\\build\\final\\object\\xbox2\\testeffect_defaultVS.updb";
    o.u32(static_cast<std::uint32_t>(path.size() + 1));
    o.str(path);
    o.pad4();

    // Constant table block: u32 length, then CTAB (offsets relative to CTAB start).
    const std::size_t block = o.at();
    o.put32(16, static_cast<std::uint32_t>(block));
    o.u32(0); // length, patched
    const std::size_t ctab = o.at();
    o.u32(0x1C); o.u32(0); o.u32(0xFFFE0300u); o.u32(2); o.u32(0x1C); o.u32(0); o.u32(0); // creator, target patched
    const std::size_t info = o.at();
    for (int i = 0; i < 2; ++i) { o.u32(0); o.u16(0); o.u16(0); o.u16(0); o.u16(0); o.u32(0); o.u32(0); }
    const std::size_t type = o.at();
    o.u16(1); o.u16(3); o.u16(4); o.u16(4); o.u16(1); o.u16(0); o.u32(0); // matrix 4x4 float
    auto name_at = [&](const std::string& s) { const auto p = o.at() - ctab; o.str(s); return static_cast<std::uint32_t>(p); };
    const auto creator = name_at("2.0.9328.0"), target = name_at("vs_3_0");
    const auto n0 = name_at("g_matVP"), n1 = name_at("i_diffuse");
    o.pad4();
    o.put32(ctab + 4, creator);
    o.put32(ctab + 24, target);
    // entry 0: float4 c0[4] with type info; entry 1: sampler s5
    o.put32(info + 0, n0); o.b[info + 4] = 0; o.b[info + 5] = 2; o.b[info + 6] = 0; o.b[info + 7] = 0; o.b[info + 8] = 0; o.b[info + 9] = 4;
    o.put32(info + 12, static_cast<std::uint32_t>(type - ctab));
    o.put32(info + 20, n1); o.b[info + 25] = 3; o.b[info + 27] = 5; o.b[info + 29] = 1;
    o.put32(block, static_cast<std::uint32_t>(o.at() - ctab));

    // Definition table: one literal block of 4 dwords at register 252.
    o.put32(20, static_cast<std::uint32_t>(o.at()));
    o.u32(0); o.u32(1); o.u32(0); o.u32(0); o.u32(0x14); o.u32((252u << 16) | 4u);
    // Descriptor: ucode offset (= literal bytes), ucode bytes, program control word.
    o.put32(24, static_cast<std::uint32_t>(o.at()));
    const std::size_t descriptor = o.at();
    o.u32(16); o.u32(36); o.u32(0x00510006u);
    const std::size_t virtual_size = o.at();

    // Physical part: 4 literal floats, then 3 instructions (1 CF triple + 2 exec slots).
    for (float f : {1.f, 2.f, 3.f, 4.f}) o.u32(std::bit_cast<std::uint32_t>(f));
    // CF A: kExecEnd (opcode 2), address 1, count 2, sequence: slot0 ALU, slot1 fetch (bit 2).
    const std::uint32_t cf_word0 = 1u | (2u << 12) | (0x4u << 16);
    const std::uint32_t cf_word1 = 2u << 12;
    o.u32(cf_word0); o.u32(cf_word1 & 0xFFFFu); o.u32(0); // CF B = nop
    o.u32(0x11111111u); o.u32(0x22222222u); o.u32(0x33333333u);            // ALU slot 1
    o.u32(0u | (7u << 12) | (31u << 20) | (2u << 25)); o.u32(0x00000A88u); o.u32(0); // vfetch slot 2: const 31*3+2 = 95
    o.put32(4, static_cast<std::uint32_t>(virtual_size));
    o.put32(8, static_cast<std::uint32_t>(o.at() - virtual_size + (corrupt_sizes ? 4 : 0)));
    (void)descriptor;
    return o.b;
}
} // namespace

unsigned run_xenos_shader_tests() {
    const XenosShader s = parse_xenos_shader(make_shader());
    require(s.stage == XenosShaderStage::vertex, "Vertex magic");
    require(s.name == "testeffect_defaultVS", "Name from untruncated debug path");
    require(s.ctab_target == "vs_3_0" && s.ctab_creator == "2.0.9328.0" && s.ctab_version == 0xFFFE0300u, "CTAB header");
    require(s.constants.size() == 2, "Two constants");
    const XenosConstant* m = s.constant("g_matVP");
    require(m && m->set == XenosRegisterSet::float4 && m->index == 0 && m->count == 4 && m->rows == 4 && m->columns == 4,
            "float4 matrix constant with type info");
    const XenosConstant* d = s.constant("i_diffuse");
    require(d && d->set == XenosRegisterSet::sampler && d->index == 5 && d->count == 1, "Sampler constant s5");
    require(!s.constant("missing"), "Unknown constant");
    require(s.literals.size() == 1 && s.literals[0].first_register == 252 && s.literals[0].values ==
            std::vector<float>({1.f, 2.f, 3.f, 4.f}), "Literal block decoded");
    require(s.descriptor_words.size() == 3 && s.descriptor_words[2] == 0x00510006u, "Descriptor words kept");
    require(s.microcode.size() == 9, "Microcode dwords");
    require(s.execs.size() == 1 && s.execs[0].address == 1 && s.execs[0].count == 2 && s.execs[0].ends, "Exec clause");
    require(s.fetches.size() == 1 && s.fetches[0].slot == 2 && s.fetches[0].kind == XenosFetchKind::vertex &&
            s.fetches[0].fetch_constant == 95 && s.fetches[0].dst_register == 7, "Vertex fetch decoded");
    require(s.has_placeholder_vertex_fetches(), "Placeholder vertex fetch detected");

    rejects([] { parse_xenos_shader(make_shader(true)); }, "Size mismatch rejected");
    auto bad = make_shader();
    bad[0] = 0x00; // (bad[3] = 0 would just be the valid pixel magic)
    rejects([&] { parse_xenos_shader(bad); }, "Bad magic rejected");
    const auto good = make_shader();
    rejects([&] { parse_xenos_shader(std::span(good).first(40)); }, "Truncated object rejected");

    // Real data (user's own disc folder, optional): every program parses and the
    // Attribulator -> effect -> program chain resolves for environment.default.
    const std::filesystem::path data = SKATE3_GAME_DATA_DIR;
    if (data.empty() || !std::filesystem::exists(data / "big" / "shaders_final.big")) {
        std::cout << "SKIP real shader/Attribulator checks (SKATE3_GAME_DATA_DIR not set)\n";
        return checks;
    }
    const BigArchive big(data / "big" / "shaders_final.big");
    std::map<std::string, XenosShader> programs;
    std::size_t placeholder_vs = 0, constants = 0;
    for (const auto& e : big.entries()) {
        XenosShader p = parse_xenos_shader(big.read(e));
        if (p.stage == XenosShaderStage::vertex && p.has_placeholder_vertex_fetches()) ++placeholder_vs;
        constants += p.constants.size();
        programs.emplace(p.name, std::move(p));
    }
    require(programs.size() == 392, "392 uniquely named programs");
    require(placeholder_vs == 131, "All 131 VS have placeholder vertex fetches");
    require(constants == 3042, "3042 CTAB constants overall (research count)");
    const XenosShader& ps = programs.at("baseenvironment_defaultPS");
    require(ps.constant("i_diffuse") && ps.constant("i_diffuse")->set == XenosRegisterSet::sampler &&
            ps.constant("i_diffuse")->index == 5 && ps.constant("m_params") && ps.constant("m_params")->index == 11 &&
            ps.constant("g_envattributes") && ps.constant("g_envattributes")->index == 8, "baseenvironment_defaultPS registers");

    const AttribDatabase db = load_attrib_database(data / "big" / "db.big");
    const auto env = resolve_material(db, "environment.default");
    require(env && env->effect == "baseenvironment" && env->pass_name == "default" && env->pass_guid == 3, "environment.default material");
    require(env->m_params.size() == 1 && env->m_params[0][0] == 0.4f && env->m_params[0][1] == 1.f, "environment.default m_params");
    const auto decal = resolve_material(db, "environment.decal");
    require(decal && decal->effect && programs.contains(*decal->effect + "_defaultPS") &&
            programs.contains(*decal->effect + "_defaultVS") && programs.at(*decal->effect + "_defaultPS").constant("i_decal"),
            "environment.decal -> decalenvironment programs with i_decal");
    return checks;
}
