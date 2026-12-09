// SPDX-License-Identifier: GPL-3.0-only
// Attribulator (VLT) reading ported from skate-3-rust-engine tools/asset_pipeline/vlt.py
// (GPL-3.0; layout after NFSTools/VaultLib, MIT) and crates/skate-data/src/attrib_hash.rs.
//
// Reads Skate 3's big-endian, 64-bit AttribSys database: the schema pair
// (data/db/skaterschema.vlt + .bin) and the collections pair
// (data/db/skatercollections.vlt + .bin), both normally taken from db.big.
// This library takes byte spans only; it does not open archives or files.
// Format facts and provenance labels: docs/rendering/ATTRIBULATOR_MATERIALS.md.
//
// Provenance of what this reader exposes:
//   RECOVERED  chunk stream / PtrN relocation / ExpN exports / class and
//              collection records / array headers / lookup8 hash (vlt.py layout,
//              checked against the retail vault: every University material resolves).
//   RECOVERED  (data) material fields: effect (Text), the pass RefSpec,
//              m_params (Vector4 array), exposure (Float), pass.GUID (Int32).
//   INFERRED   field names for hashes nobody has a string for: the pass reference
//              (0x255FA851573D3BCF) and the sampler list (0xE9ED0542C91552D5) are
//              named only by their contents. Schema flag bit 2 ("present in
//              collections") is INFERRED. The meaning of a pass GUID (draw-list
//              index vs. state preset) is INFERRED.
//   UNKNOWN    the 4 words after the name pointer in a tSamplerState. They are
//              returned raw; word 0 *looks like* an f32 mip LOD bias (INFERRED).
// Unknown names stay as "Hash_XXXXXXXXXXXXXXXX" (the vlt.py / Rust convention).
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace skate3::assets {

// Bob Jenkins lookup8 with EA's seed (a = b = 0xABCDEF0011223344), input read as
// little-endian 64-bit words. Empty string -> 0.
std::uint64_t attrib_hash64(std::string_view text);

namespace vlt {
inline constexpr std::uint32_t kChunkPtrN = 0x5074724E;
inline constexpr std::uint32_t kChunkExpN = 0x4578704E;
inline constexpr std::uint32_t kChunkEndC = 0x456E6443;
inline constexpr std::uint64_t kExportClass = 0x2A7895AC4A876152;
inline constexpr std::uint64_t kExportCollection = 0xAD303B8F42B3307E;
// Field keys without a known string (INFERRED names, RECOVERED role from data).
inline constexpr std::uint64_t kFieldPassRef = 0x255FA851573D3BCF;
inline constexpr std::uint64_t kFieldSamplers = 0xE9ED0542C91552D5;
} // namespace vlt

// hash -> name. Seed with the summary report ("/<class>.class/<collection>.xml")
// so class and collection keys resolve; AttribDatabase::load adds known field
// and type names, NUL-terminated ASCII strings of both .bin files (as vlt.py
// does) and every scalar Text value.
class NameTable {
public:
    NameTable() = default;
    // ==== memory ==== a table over a shared one (an AttribSchema's names, shared by every vault loaded over it): find() looks
    // here first, then in `base`; add() keeps only the names `base` does not have.
    explicit NameTable(std::shared_ptr<const NameTable> base) : base_(std::move(base)) {}
    std::uint64_t add(std::string_view name);   // returns its hash; "" is ignored
    void add_known_names();                     // field / type / class names used by the renderer
    std::size_t add_summary_report(std::string_view text); // returns lines matched
    void add_strings_from(std::span<const std::uint8_t> blob);
    const std::string* find(std::uint64_t key) const;
    std::string name(std::uint64_t key) const;  // "" for 0, the string, or Hash_%016X
    std::size_t size() const { return names_.size() + (base_ ? base_->size() : 0); }

private:
    std::unordered_map<std::uint64_t, std::string> names_;
    std::shared_ptr<const NameTable> base_;
};

std::string attrib_hex_name(std::uint64_t key); // "Hash_%016X"

// One .vlt/.bin pair after PtrN relocation (owned copies).
struct VltExport {
    std::uint64_t id{}, type{};
    std::uint32_t size{}, offset{}; // record location in the .vlt
};
struct VltVault {
    std::vector<std::uint8_t> vlt, bin;
    std::vector<VltExport> exports;
};
// Walks the {u32 tag, u32 size} chunk stream (big-endian) until EndC, applying
// PtrN relocations in stream order exactly as vlt.py does (kind 0 end, 1 zero,
// 2 select target: index 0 = .vlt, else .bin; 3 write u32 dest; 4 ignored), and
// reads the ExpN table. Throws std::runtime_error("VLT: ...") on malformed data.
VltVault load_vault(std::span<const std::uint8_t> vlt, std::span<const std::uint8_t> bin);

struct AttribFieldDef {
    std::uint64_t key{}, type{};
    std::uint16_t offset{}, size{}, max_count{};
    std::uint8_t flags{}, align_log2{};
    bool is_array() const { return (flags & 1) != 0; }
    bool in_layout() const { return (flags & 2) != 0; }
};

struct AttribClass {
    std::uint64_t key{};
    std::uint32_t reserve{}, static_size{}, static_offset{}, layout{};
    std::vector<AttribFieldDef> fields; // schema order
    const AttribFieldDef* field(std::uint64_t key) const;
};

struct AttribRefSpec {
    std::uint64_t class_key{}, key{}, extra{}; // extra: third u64, 0 in all data seen
    bool null() const { return key == 0; }
};

// Array payload {u16 capacity, u16 count, u16 stride, u16 flags} then capacity
// elements, each aligned to 1 << align_log2 (absolute offset in the .bin).
struct AttribArray {
    std::uint16_t capacity{}, count{}, stride{}, header_flags{};
    std::uint32_t alignment{};
    std::vector<std::span<const std::uint8_t>> items; // the first `count` elements, padding excluded
};

enum class AttribValueSource : std::uint8_t {
    Inline,  // <= 4 byte non-array value held in the entry's u32 (in the .vlt)
    Pointer, // entry u32 = offset into the collections .bin
    Layout,  // field stored in the collection's layout blob (.bin, layout + field.offset)
};

// Spans point into the owning AttribDatabase's buffers (valid while it lives).
struct AttribValue {
    std::uint64_t field{}, type{};
    const AttribFieldDef* def{};
    AttribValueSource source{};
    std::uint32_t offset{};            // .vlt offset (Inline) or .bin offset
    std::uint16_t type_index{};
    std::uint8_t node_flags{}, entry_flags{};
    std::span<const std::uint8_t> raw;  // Inline: 4 bytes; Text: 4-byte pointer; else field.size bytes
    std::optional<AttribArray> array;
    std::span<const std::uint8_t> heap; // collections .bin, for pointers inside values

    bool is_text() const;
    std::string text() const;           // EA::Reflection::Text (NUL string), "" for a null pointer
    float as_float() const;             // first 4 bytes, big-endian f32
    std::int32_t as_int32() const;
    std::uint32_t as_u32() const;
    AttribRefSpec refspec() const;      // 24-byte Attrib::RefSpec (non-array)
    std::vector<std::array<float, 4>> vector4_array() const; // Attrib::Types::Vector4 elements
    std::vector<std::string> text_array() const;            // each element starts with a text pointer
    std::string heap_string(std::uint32_t pointer) const;   // NUL string in the collections .bin
};

struct AttribCollection {
    std::uint64_t key{}, class_key{}, parent{};
    std::uint32_t export_offset{}, reserve{}, layout{};
    std::uint16_t type_count{};
    std::vector<std::uint64_t> types;  // typesLen u64 type hashes
    std::vector<AttribValue> values;   // layout values first, then entries
    const AttribValue* own(std::uint64_t field) const; // last match (entries override layout)
};

// A field resolved through the inheritance chain.
struct AttribResolvedField {
    const AttribValue* value{};
    const AttribCollection* owner{}; // collection that supplied it
};

// ==== memory ==== one parsed schema pair (data/db/skaterschema.vlt + .bin) and its names: the given names, the known names and
// the schema .bin's strings. Shared by every AttribDatabase loaded over it (ChallengeDb: each challenge vault used to parse and
// keep its own copy of the schema and of every name, ~640 MB in a University free skate).
struct AttribSchema {
    VltVault vault;
    std::vector<AttribClass> classes;
    std::unordered_map<std::uint64_t, std::size_t> class_index;
    NameTable names;
    static std::shared_ptr<const AttribSchema> load(std::span<const std::uint8_t> schema_vlt, std::span<const std::uint8_t> schema_bin,
                                                    NameTable names = {});
};

class AttribDatabase {
public:
    // `names` is extended with known names, .bin strings and Text values.
    static AttribDatabase load(std::span<const std::uint8_t> schema_vlt, std::span<const std::uint8_t> schema_bin,
                               std::span<const std::uint8_t> collections_vlt,
                               std::span<const std::uint8_t> collections_bin, NameTable names = {});
    // The same over a schema already parsed (and its names): this database's names add the collections' strings and Text values.
    static AttribDatabase load(std::shared_ptr<const AttribSchema> schema, std::span<const std::uint8_t> collections_vlt,
                               std::span<const std::uint8_t> collections_bin);
    AttribDatabase(AttribDatabase&&) noexcept = default;
    AttribDatabase& operator=(AttribDatabase&&) noexcept = default;
    AttribDatabase(const AttribDatabase&) = delete;
    AttribDatabase& operator=(const AttribDatabase&) = delete;

    const std::vector<AttribClass>& classes() const { return schema_->classes; }
    const std::vector<AttribCollection>& collections() const { return collections_; }
    const AttribClass* find_class(std::uint64_t key) const;
    const AttribCollection* find_collection(std::uint64_t class_key, std::uint64_t key) const;
    const AttribCollection* find_collection(std::string_view class_name, std::string_view key) const;

    // Child -> parent chain within the collection's class (environment.py rules).
    // Throws on a cycle or a missing parent.
    std::vector<const AttribCollection*> inheritance_chain(const AttribCollection& c) const;
    // First collection in the chain that has the field (child first).
    std::optional<AttribResolvedField> resolve_field(const AttribCollection& c, std::uint64_t field) const;
    std::optional<AttribResolvedField> resolve_field(const AttribCollection& c, std::string_view field) const;
    // Every field of the chain, child-first, one per field key.
    std::vector<AttribResolvedField> resolve_all(const AttribCollection& c) const;

    NameTable& names() { return names_; }
    const NameTable& names() const { return names_; }
    std::string name(std::uint64_t key) const { return names_.name(key); }
    const VltVault& schema_vault() const { return schema_->vault; }
    const std::shared_ptr<const AttribSchema>& schema() const { return schema_; }
    const VltVault& collections_vault() const { return collections_vault_; }
    // Another collections vault over the same schema (a DLC pack's data/db/*.vlt + .bin): its collections are added, a key that
    // already exists is overridden, collections of classes the schema does not know are skipped.
    void add_collections(std::span<const std::uint8_t> vlt, std::span<const std::uint8_t> bin);

private:
    AttribDatabase() = default;
    std::shared_ptr<const AttribSchema> schema_; // values' AttribFieldDef pointers point into its classes
    VltVault collections_vault_;
    std::deque<VltVault> extra_vaults_; // add_collections (stable addresses: values point into them)
    void parse_collection_vault(const VltVault&, bool lenient);
    std::vector<AttribCollection> collections_;
    struct PairHash {
        std::size_t operator()(const std::pair<std::uint64_t, std::uint64_t>& p) const noexcept {
            return static_cast<std::size_t>(p.first * 0x9E3779B97F4A7C15ull ^ p.second);
        }
    };
    std::unordered_map<std::pair<std::uint64_t, std::uint64_t>, std::size_t, PairHash> collection_index_;
    NameTable names_;
};

// One Sk8::ShaderSystem::tSamplerState (20 bytes): {u32 namePtr, 4 x u32}.
// RECOVERED: the name ("i_diffuse", ...). UNKNOWN/INFERRED: the 4 raw words
// (observed (0.0f, 1, 4, 0) for environment samplers; word 0 is probably the
// f32 mip LOD bias, the rest filter/anisotropy/flag codes: needs TU3 RE).
struct AttribSampler {
    std::string name;
    std::array<std::uint32_t, 4> raw_words{};
    float raw_word0_as_float() const; // INFERRED LOD bias reading, for diagnostics only
};

struct AttribMaterial {
    std::string requested;             // name as passed in
    std::string attributor_name;       // after material_namemap ("environment.default")
    std::string class_name, collection_name; // "material_environment", "default"
    std::uint64_t class_key{}, collection_key{};
    std::vector<std::string> chain;    // collection names, child first
    std::optional<std::string> effect; // shader base name: <effect>_<technique>{PS,VS}
    std::optional<AttribRefSpec> pass_ref; // present but null for e.g. water.flowing
    std::string pass_name;             // "" when absent or null
    std::optional<std::int32_t> pass_guid; // pass.<name>.GUID (render bucket id; meaning INFERRED)
    std::vector<std::array<float, 4>> m_params;
    std::vector<AttribSampler> samplers;
    std::optional<float> exposure;
    std::vector<AttribResolvedField> fields; // every resolved field, raw
};

// "a.b" -> class "material_a", collection "b". A name that does not resolve that
// way is looked up in material_namemap.default (field `mapping`: pairs of
// legacy name -> "a.b"). Returns nullopt when neither resolves.
std::optional<AttribMaterial> resolve_material(const AttribDatabase& db, std::string_view attributor_material_name);

} // namespace skate3::assets
