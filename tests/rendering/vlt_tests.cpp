// Attribulator (VLT) reader tests: lookup8 vectors, a synthetic schema/collections
// vault pair built in memory, malformed inputs, and (when SKATE3_VLT_FIXTURE_DIR
// names a folder with the user's own skaterschema/skatercollections copies) the
// retail material rows from docs/rendering/ATTRIBULATOR_MATERIALS.md.
#include "skate3/assets/attrib_vlt.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

using namespace skate3::assets;

namespace {
unsigned checks = 0;
void require(bool condition, const char* label) { ++checks; if (!condition) throw std::runtime_error(label); }
void require(bool condition, const std::string& label) { require(condition, label.c_str()); }
template <class F> void rejects(F action, const char* label) {
    bool rejected = false;
    try { action(); } catch (const std::runtime_error&) { rejected = true; }
    require(rejected, label);
}

// Big-endian byte writer.
struct Be {
    std::vector<std::uint8_t> b;
    std::size_t size() const { return b.size(); }
    void u8(std::uint8_t v) { b.push_back(v); }
    void u16(std::uint16_t v) { u8(static_cast<std::uint8_t>(v >> 8)); u8(static_cast<std::uint8_t>(v)); }
    void u32(std::uint32_t v) { u16(static_cast<std::uint16_t>(v >> 16)); u16(static_cast<std::uint16_t>(v)); }
    void u64(std::uint64_t v) { u32(static_cast<std::uint32_t>(v >> 32)); u32(static_cast<std::uint32_t>(v)); }
    void f(float v) { u32(std::bit_cast<std::uint32_t>(v)); }
    void align(std::size_t a) { while (b.size() % a) b.push_back(0); }
    std::uint32_t str(const std::string& s) {
        const auto at = static_cast<std::uint32_t>(b.size());
        b.insert(b.end(), s.begin(), s.end());
        b.push_back(0);
        return at;
    }
};

std::uint64_t h(std::string_view s) { return attrib_hash64(s); }

// Builds {ExpN}{DatN records}{PtrN}{EndC}. Record/relocation offsets into the
// .vlt are local to the DatN payload and fixed up when the export count is known.
struct VaultBuilder {
    struct Exp { std::uint64_t id, type; std::size_t local; std::uint32_t size; };
    struct Reloc { bool to_vlt; std::size_t offset; std::uint64_t dest; std::uint16_t kind; };
    Be dat, bin;
    std::vector<Exp> exports;
    std::vector<Reloc> relocs;
    std::uint64_t export_count_override = 0;
    std::uint32_t datn_size_override = 0;

    std::size_t base() const { return 8 + 8 + 24 * exports.size() + 8; }
    void reloc_vlt(std::size_t local, std::uint64_t dest, std::uint16_t kind = 3) { relocs.push_back({true, local, dest, kind}); }
    void reloc_bin(std::size_t at, std::uint64_t dest, std::uint16_t kind = 3) { relocs.push_back({false, at, dest, kind}); }

    std::vector<std::uint8_t> vlt() const {
        Be v;
        v.u32(0x4578704E); v.u32(static_cast<std::uint32_t>(16 + 24 * exports.size()));
        v.u64(export_count_override ? export_count_override : exports.size());
        for (const auto& e : exports) {
            v.u64(e.id); v.u64(e.type); v.u32(e.size); v.u32(static_cast<std::uint32_t>(base() + e.local));
        }
        v.u32(0x4461744E); v.u32(datn_size_override ? datn_size_override : static_cast<std::uint32_t>(8 + dat.size()));
        v.b.insert(v.b.end(), dat.b.begin(), dat.b.end());
        Be p;
        bool on_vlt = false; // vlt.py starts with the .bin as target
        for (const auto& r : relocs) {
            if (r.to_vlt != on_vlt) { p.u32(0); p.u16(2); p.u16(r.to_vlt ? 0 : 1); p.u64(0); on_vlt = r.to_vlt; }
            p.u32(static_cast<std::uint32_t>(r.to_vlt ? base() + r.offset : r.offset));
            p.u16(r.kind); p.u16(0); p.u64(r.dest);
        }
        p.u32(0); p.u16(0); p.u16(0); p.u64(0);
        v.u32(0x5074724E); v.u32(static_cast<std::uint32_t>(8 + p.size()));
        v.b.insert(v.b.end(), p.b.begin(), p.b.end());
        v.u32(0x456E6443); v.u32(8);
        return v.b;
    }
};

struct FieldSpec { std::uint64_t key; std::string type; std::uint16_t offset, size, max; std::uint8_t flags, align; };

struct Options {
    bool cycle = false, missing_parent = false, bad_export_size = false, unknown_field = false;
    bool count_over_capacity = false, bad_text_pointer = false, unknown_class = false;
    std::uint16_t pointer_kind = 3;
    std::uint64_t export_count_override = 0;
    std::uint32_t datn_size_override = 0;
};

struct Synthetic { std::vector<std::uint8_t> schema_vlt, schema_bin, coll_vlt, coll_bin; };

const std::vector<FieldSpec> test_fields{
    {vlt::kFieldPassRef, "Attrib::RefSpec", 0, 24, 1, 4, 3},
    {h("effect"), "EA::Reflection::Text", 0, 4, 1, 4, 2},
    {h("m_params"), "Attrib::Types::Vector4", 0, 16, 4, 5, 4},
    {vlt::kFieldSamplers, "Sk8::ShaderSystem::tSamplerState", 0, 20, 16, 5, 2},
    {h("exposure"), "EA::Reflection::Float", 0, 4, 1, 4, 2},
    {h("layout_value"), "EA::Reflection::Int32", 4, 4, 1, 2, 2},
    {h("names"), "EA::Reflection::Text", 0, 4, 4, 1, 2},
};
const std::vector<FieldSpec> pass_fields{{h("GUID"), "EA::Reflection::Int32", 0, 4, 1, 4, 2}};

Synthetic make_vaults(const Options& o = {}) {
    // ---- schema: classes material_test and pass, field tables in the .bin.
    VaultBuilder s;
    s.bin.u64(0); s.bin.u64(0); // keep table pointers non-zero
    const auto write_defs = [&](const std::vector<FieldSpec>& fields) {
        const auto at = static_cast<std::uint32_t>(s.bin.size());
        for (const auto& f : fields) {
            s.bin.u64(f.key); s.bin.u64(h(f.type)); s.bin.u16(f.offset); s.bin.u16(f.size); s.bin.u16(f.max);
            s.bin.u8(f.flags); s.bin.u8(f.align);
        }
        return at;
    };
    const auto test_defs = write_defs(test_fields), pass_defs = write_defs(pass_fields);
    const auto write_class = [&](std::uint64_t key, std::size_t count, std::uint32_t defs) {
        const auto local = s.dat.size();
        s.dat.u64(key); s.dat.u32(0); s.dat.u32(static_cast<std::uint32_t>(count));
        s.dat.u32(0xDEADBEEF); // defs: patched by PtrN (target .vlt)
        s.dat.u32(8); s.dat.u32(0); s.dat.u32(0); s.dat.u64(0);
        s.exports.push_back({key, vlt::kExportClass, local, 40});
        s.reloc_vlt(local + 16, defs);
    };
    write_class(h("material_test"), test_fields.size(), test_defs);
    write_class(h("pass"), pass_fields.size(), pass_defs);

    // ---- collections .bin payloads.
    VaultBuilder c;
    c.bin.u64(0);
    const auto base_fx = c.bin.str("basefx"), child_fx = c.bin.str("childfx");
    const auto diffuse = c.bin.str("i_diffuse"), normal = c.bin.str("i_normal"), n0 = c.bin.str("first_name");
    c.bin.align(8);
    const auto refspec = static_cast<std::uint32_t>(c.bin.size());
    c.bin.u64(h("pass")); c.bin.u64(h("default")); c.bin.u64(0);
    c.bin.align(16);
    const auto params = static_cast<std::uint32_t>(c.bin.size());
    c.bin.u16(2); c.bin.u16(o.count_over_capacity ? 3 : 2); c.bin.u16(16); c.bin.u16(0x8000);
    c.bin.align(16);
    for (float v : {0.4f, 1.f, 0.f, 0.f, 8.f, 0.04f, 8.f, -0.1f}) c.bin.f(v);
    const auto samplers = static_cast<std::uint32_t>(c.bin.size());
    c.bin.u16(2); c.bin.u16(2); c.bin.u16(20); c.bin.u16(0x8000);
    const auto sampler0 = c.bin.size();
    c.bin.u32(0xCAFEF00D); c.bin.f(0.f); c.bin.u32(1); c.bin.u32(4); c.bin.u32(0);
    const auto sampler1 = c.bin.size();
    c.bin.u32(0xCAFEF00D); c.bin.f(-1.f); c.bin.u32(2); c.bin.u32(2); c.bin.u32(0x01000000);
    const auto names = static_cast<std::uint32_t>(c.bin.size());
    c.bin.u16(2); c.bin.u16(2); c.bin.u16(4); c.bin.u16(0);
    const auto name0 = c.bin.size();
    c.bin.u32(0x11111111);
    const auto name1 = c.bin.size();
    c.bin.u32(0xFFFFFFFF); // zeroed by a kind-1 relocation
    c.bin.align(8);
    const auto layout = static_cast<std::uint32_t>(c.bin.size());
    c.bin.u32(0xAAAAAAAA); c.bin.u32(77); // layout_value at offset 4
    c.reloc_bin(sampler0, diffuse, o.pointer_kind);
    c.reloc_bin(sampler1, normal);
    c.reloc_bin(name0, n0);
    c.reloc_bin(name1, 0, 1);

    // ---- collection records.
    struct Entry { std::uint64_t field; std::uint32_t value; bool reloc; };
    const auto write_collection = [&](std::uint64_t cls, std::uint64_t key, std::uint64_t parent, std::uint32_t lay,
                                      const std::vector<Entry>& entries) {
        const auto local = c.dat.size();
        c.dat.u64(key); c.dat.u64(cls); c.dat.u64(parent);
        c.dat.u32(0); c.dat.u32(0); c.dat.u32(static_cast<std::uint32_t>(entries.size()));
        c.dat.u16(1); c.dat.u16(1); c.dat.u32(lay); c.dat.u32(0);
        c.dat.u64(h("EA::Reflection::Text")); // types
        for (std::size_t i = 0; i < entries.size(); ++i) {
            c.dat.u64(entries[i].field);
            const auto value_at = c.dat.size();
            c.dat.u32(entries[i].reloc ? 0xDEADBEEF : entries[i].value);
            c.dat.u16(static_cast<std::uint16_t>(i)); c.dat.u8(0); c.dat.u8(0);
            if (entries[i].reloc) c.reloc_vlt(value_at, entries[i].value);
        }
        auto size = static_cast<std::uint32_t>(c.dat.size() - local);
        if (o.bad_export_size && key == h("base")) size -= 16;
        c.exports.push_back({key, vlt::kExportCollection, local, size});
    };
    const auto test = o.unknown_class ? h("material_nothing") : h("material_test");
    write_collection(test, h("base"), o.cycle ? h("child") : 0, layout,
                     {{vlt::kFieldPassRef, refspec, true},
                      {h("effect"), o.bad_text_pointer ? 0x7FFFFFF0u : base_fx, !o.bad_text_pointer},
                      {h("m_params"), params, true},
                      {vlt::kFieldSamplers, samplers, true},
                      {h("exposure"), std::bit_cast<std::uint32_t>(0.5f), false},
                      {o.unknown_field ? h("nope") : h("names"), names, true}});
    write_collection(test, h("child"), o.missing_parent ? h("ghost") : h("base"), 0,
                     {{h("effect"), child_fx, true}});
    write_collection(h("pass"), h("default"), 0, 0, {{h("GUID"), 3, false}});
    c.export_count_override = o.export_count_override;
    c.datn_size_override = o.datn_size_override;
    return {s.vlt(), s.bin.b, c.vlt(), c.bin.b};
}

AttribDatabase load(const Synthetic& v, NameTable names = {}) {
    return AttribDatabase::load(v.schema_vlt, v.schema_bin, v.coll_vlt, v.coll_bin, std::move(names));
}

void hash_tests() {
    require(attrib_hash64("material_environment") == 0x88245DDD94D531C5ull, "hash material_environment");
    require(attrib_hash64("pass") == 0xB5E0212194EE9D8Dull, "hash pass");
    require(attrib_hash64("m_params") == 0xF483C92D9C0B4131ull, "hash m_params");
    require(attrib_hash64("") == 0, "hash empty");
    // Computed with tools/asset_pipeline/vlt.py hash64.
    require(attrib_hash64("a") == 0x8A8D3CDDC0C29A00ull, "hash a");
    require(attrib_hash64("EA::Reflection::Text") == 0x4657A686D9F1A95Eull, "hash Text type");
    require(attrib_hash64("Sk8::ShaderSystem::tSamplerState") == 0xD2A6AAB85E9AD4FBull, "hash 32-byte name");
    require(attrib_hash64("abcdefghijklmnopqrstuvwx") == 0x30CFAEAACC9580EDull, "hash exactly 24 bytes");
    require(attrib_hash64(std::string(48, 'a') + "b") == 0xA68D5A77350447C1ull, "hash 49 bytes");
    require(attrib_hash64("material_environmentsimple") == 0x4ACAD5A91D7C9760ull, "hash material_environmentsimple");
}

void name_tests() {
    NameTable n;
    require(n.add_summary_report("/material_test.class/base.xml\r\n/material_test.class/child.xml\njunk\n/x.xml\n") == 2,
            "summary report lines");
    require(n.name(h("child")) == "child" && n.name(h("material_test")) == "material_test", "summary names");
    require(n.name(0x1234) == "Hash_0000000000001234" && n.name(0).empty(), "unknown names stay hex");
    const std::string blob = std::string("\x01" "9abc\0" "xy\0" "_ok name\0" "a\0", 20);
    n.add_strings_from(std::span(reinterpret_cast<const std::uint8_t*>(blob.data()), blob.size()));
    require(n.find(h("abc")) && n.find(h("xy")) && n.find(h("_ok name")) && !n.find(h("a")), "bin string scan");
}

void synthetic_tests() {
    const auto vaults = make_vaults();
    NameTable names;
    names.add_summary_report("/material_test.class/base.xml\n/material_test.class/child.xml\n/pass.class/default.xml\n");
    const auto db = load(vaults, std::move(names));
    require(db.classes().size() == 2 && db.collections().size() == 3, "synthetic counts");
    const auto* cls = db.find_class(h("material_test"));
    require(cls && cls->fields.size() == test_fields.size(), "class fields");
    require(cls->field(h("m_params"))->max_count == 4 && cls->field(h("m_params"))->align_log2 == 4, "field def");
    const auto* base = db.find_collection("material_test", "base");
    require(base != nullptr && base->types.size() == 1, "base collection");
    const auto* exposure = base->own(h("exposure"));
    require(exposure && exposure->source == AttribValueSource::Inline && exposure->as_float() == 0.5f, "inline float");
    const auto* effect = base->own(h("effect"));
    require(effect && effect->is_text() && effect->text() == "basefx", "Text via PtrN into the .vlt");
    require(db.names().find(h("basefx")), "Text values join the name table");
    const auto* layout = base->own(h("layout_value"));
    require(layout && layout->source == AttribValueSource::Layout && layout->as_int32() == 77, "layout value");
    const auto* params = base->own(h("m_params"));
    require(params && params->source == AttribValueSource::Pointer && params->array && params->array->alignment == 16,
            "pointer array");
    const auto rows = params->vector4_array();
    require(rows.size() == 2 && rows[1][1] == 0.04f && rows[1][3] == -0.1f, "Vector4 rows");
    const auto text = base->own(h("names"))->text_array();
    require(text.size() == 2 && text[0] == "first_name" && text[1].empty(), "text array via bin PtrN, kind 1 zero");

    const auto* child = db.find_collection("material_test", "child");
    const auto chain = db.inheritance_chain(*child);
    require(chain.size() == 2 && chain[1] == base, "inheritance chain");
    const auto inherited = db.resolve_field(*child, "layout_value");
    require(inherited && inherited->owner == base, "inherited field owner");
    require(db.resolve_field(*child, "effect")->owner == child, "child overrides parent");
    require(db.resolve_all(*child).size() == test_fields.size(), "resolve_all dedups");

    const auto m = resolve_material(db, "test.child");
    require(m.has_value(), "resolve test.child");
    require(m->class_name == "material_test" && m->collection_name == "child", "material names");
    require(m->chain == std::vector<std::string>{"child", "base"}, "material chain");
    require(m->effect == "childfx", "material effect");
    require(m->pass_ref && m->pass_name == "default" && m->pass_guid == 3, "material pass");
    require(m->m_params.size() == 2 && m->m_params[0][0] == 0.4f, "material m_params");
    require(m->samplers.size() == 2 && m->samplers[0].name == "i_diffuse" && m->samplers[1].name == "i_normal",
            "sampler names");
    require(m->samplers[1].raw_words[0] == 0xBF800000u && m->samplers[1].raw_word0_as_float() == -1.f &&
            m->samplers[1].raw_words[3] == 0x01000000u, "sampler raw words");
    require(m->exposure == 0.5f, "material exposure");
    require(!resolve_material(db, "test.missing") && !resolve_material(db, "nodot"), "unresolved names");
}

void malformed_tests() {
    rejects([] { const auto db = load(make_vaults({.cycle = true})); resolve_material(db, "test.child"); },
            "cyclic inheritance");
    rejects([] { const auto db = load(make_vaults({.missing_parent = true})); resolve_material(db, "test.child"); },
            "missing parent");
    rejects([] { load(make_vaults({.bad_export_size = true})); }, "bad export size");
    rejects([] { load(make_vaults({.datn_size_override = 0x7FFFFFF0u})); }, "truncated chunk");
    rejects([] { load(make_vaults({.datn_size_override = 4})); }, "chunk shorter than its header");
    rejects([] { load(make_vaults({.export_count_override = 1000})); }, "export count");
    rejects([] { load(make_vaults({.pointer_kind = 9})); }, "unknown pointer kind");
    rejects([] { load(make_vaults({.unknown_field = true})); }, "unknown schema field");
    rejects([] { load(make_vaults({.count_over_capacity = true})); }, "array count over capacity");
    rejects([] { load(make_vaults({.bad_text_pointer = true})); }, "text pointer outside .bin");
    rejects([] { load(make_vaults({.unknown_class = true})); }, "collection of unknown class");
    auto v = make_vaults();
    v.coll_vlt.resize(v.coll_vlt.size() - 4);
    rejects([&] { load(v); }, "truncated vault");
    v = make_vaults();
    v.schema_bin.resize(20);
    rejects([&] { load(v); }, "truncated schema .bin");
}

// ------------------------------------------------------------- real data

std::string env(const char* name) {
#ifdef _MSC_VER
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || !value) return {};
    std::string out(value);
    std::free(value);
    return out;
#else
    const char* value = std::getenv(name);
    return value ? value : "";
#endif
}

std::vector<std::uint8_t> read_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + p.string());
    return {std::istreambuf_iterator<char>(in), {}};
}

void real_data_tests() {
    const auto dir_text = env("SKATE3_VLT_FIXTURE_DIR");
    const std::filesystem::path dir = dir_text;
    if (dir_text.empty() || !std::filesystem::is_directory(dir)) {
        std::cout << "SKIP retail VLT checks (SKATE3_VLT_FIXTURE_DIR not set)\n";
        return;
    }
    const auto sv = read_file(dir / "skaterschema.vlt"), sb = read_file(dir / "skaterschema.bin");
    const auto cv = read_file(dir / "skatercollections.vlt"), cb = read_file(dir / "skatercollections.bin");
    const auto report = read_file(dir / "skaterschema_summaryreport.txt");
    const auto t0 = std::chrono::steady_clock::now();
    NameTable names;
    const auto lines = names.add_summary_report({reinterpret_cast<const char*>(report.data()), report.size()});
    const auto db = AttribDatabase::load(sv, sb, cv, cb, std::move(names));
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "VLT retail: " << db.classes().size() << " classes, " << db.collections().size() << " collections, "
              << db.names().size() << " names (" << lines << " report lines), load " << ms << " ms\n";
    require(lines > 6000 && db.classes().size() > 300 && db.collections().size() > 6000, "retail counts");

    const auto env_default = resolve_material(db, "environment.default");
    require(env_default && env_default->effect == "baseenvironment", "environment.default effect");
    require(env_default->pass_name == "default" && env_default->pass_guid == 3, "environment.default pass");
    require(!env_default->m_params.empty() && env_default->m_params[0] == std::array<float, 4>{0.4f, 1.f, 0.f, 0.f},
            "environment.default m_params");
    for (const char* s : {"i_diffuse", "i_normal", "i_detail", "i_macrooverlay", "i_specular"})
        require(std::any_of(env_default->samplers.begin(), env_default->samplers.end(),
                            [&](const AttribSampler& x) { return x.name == s; }), std::string("sampler ") + s);
    require(resolve_material(db, "environment.decal")->effect == "decalenvironment", "environment.decal effect");
    const auto tree = resolve_material(db, "tree.default");
    require(tree && tree->pass_name == "alphatest" && tree->pass_guid == 1, "tree.default pass");
    const auto trans = resolve_material(db, "environment.reflective_trans");
    require(trans && trans->pass_name == "alpha" && trans->pass_guid == 12, "reflective_trans pass");
    const auto flowing = resolve_material(db, "water.flowing");
    require(flowing && flowing->pass_ref && flowing->pass_ref->null() && !flowing->pass_guid, "water.flowing null pass");

    const char* university[] = {
        "environmentsimple.default", "tree.default", "environment.default", "environmentsimple.diffuse",
        "environment.reflective", "environment.decal_tileable", "environment.decal_tileable_simple",
        "environment.decal", "environmentsimple.alphatest", "animated.tree", "environment.reflective_simple",
        "environment.decal_simple", "environment.reflective_trans", "environment.transparent",
        "incandescent.default", "ocean.default", "incandescent.backlituvscroll", "advertisement.default",
        "water.flowing", "proxyworld.default", "water.default"};
    for (const char* name : university) {
        const auto m = resolve_material(db, name);
        require(m && m->effect && !m->effect->empty(), std::string("University material ") + name);
        std::cout << "  " << name << " | " << *m->effect << " | " << (m->pass_name.empty() ? "-" : m->pass_name)
                  << " | " << (m->pass_guid ? std::to_string(*m->pass_guid) : "-") << " | m_params " << m->m_params.size()
                  << " | exposure " << (m->exposure ? std::to_string(*m->exposure) : "-") << " | chain";
        for (const auto& c : m->chain) std::cout << ' ' << c;
        std::cout << " | samplers";
        for (const auto& s : m->samplers) std::cout << ' ' << s.name;
        std::cout << '\n';
    }
    const auto legacy = resolve_material(db, "model_tree");
    require(legacy && legacy->attributor_name == "tree.default", "material_namemap legacy name");
    const auto model_default = resolve_material(db, "model_default");
    std::cout << "  model_default -> " << (model_default ? model_default->attributor_name : std::string("(unresolved)"))
              << '\n';
}

} // namespace

unsigned run_vlt_tests() {
    checks = 0;
    hash_tests();
    name_tests();
    synthetic_tests();
    malformed_tests();
    real_data_tests();
    return checks;
}
