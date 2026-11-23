#pragma once
// Online play: a player's look as the Recipe message carries it (research/ONLINE.md "Other players' skaters").
// The server never reads a recipe: it relays the bytes. Two senders exist:
//   - a Skate 2 Rust port game: version byte 1, then its replay archive's character catalog (one recipe in the game's own
//     CharacterEntity::Pack v7 stream, the skinning tables and the rig), big-endian
//     (Rust crates/skate2-core/src/session/online/remote_skater.rs encode_character, replay_editor_archive/codec.rs);
//   - this port: 'S' '3', a format byte, and what its own builders take (a pro's marquee.big recipe name, or the created
//     skater's profile text). Its first byte is not 1, so a Skate 2 game shows its default skater for it, as it did for
//     the empty recipe this port used to send.
// Everything here comes from strangers through the server: every count is checked against the bytes left before
// anything is allocated, and a look that does not decode is refused whole.
#include "skate3/online/crypto.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::online {

// ---- this port's look ----
struct Skate3Look {
    enum class Kind : std::uint8_t { Default = 0, Marquee = 1, Created = 2 };
    Kind kind = Kind::Default;
    // Marquee: the recipe name ([a-z0-9_], 1..48). Created: CasSession::profile_text(true) (tab-separated lines).
    std::string text;
    bool operator==(const Skate3Look&) const = default;
};
inline constexpr std::size_t SKATE3_LOOK_NAME = 48;    // the longest marquee recipe name
inline constexpr std::size_t SKATE3_LOOK_TEXT = 16384; // the longest profile text
inline constexpr std::size_t SKATE3_LOOK_LINES = 400;  // the most lines of a profile text

// Whether `name` can be a marquee recipe name on the wire. A receiver checks this before the name goes near a path.
bool valid_look_name(std::string_view name);
// The profile text with only the lines a builder reads (select / scalar / tint / stamp / male), each checked:
// slot and scalar names of letters, digits, '.', '_' only, ids as hex, numbers finite. Empty when a line is malformed
// or the text is longer than the limits.
std::string checked_profile_text(std::string_view text);
// The Recipe bytes of a look. A text over the limits, or a bad name, gives the default look's bytes.
Bytes encode_skate3_look(const Skate3Look& look);

// ---- a Skate 2 Rust port player's look ----
struct Skate2Look {
    struct Parameter { std::string channel; std::uint64_t texture = 0; };
    struct Material { std::uint64_t asset = 0; std::vector<Parameter> parameters; };
    struct Lod { std::uint8_t level = 0; std::uint64_t asset = 0, arena = 0; std::vector<std::vector<Material>> instances; };
    struct Model { std::uint64_t asset = 0; std::vector<Lod> lods; };
    struct Component { std::string name; std::vector<Model> models; };
    struct Colour { std::int32_t key = 0; std::array<float, 3> base{}, highlight{}; std::uint64_t model = 0, material = 0; };
    std::string category;              // "marquee" or "createacharacter": the archive and path segment of its files
    std::string schema;                // the recipe's schema name (a pro's, or cas_db)
    std::vector<Component> components;
    bool customized = false, male = true;
    std::vector<Colour> colours;       // clamped as the Rust sender clamps them (0..8)
    std::vector<float> morphs;         // 21 body zone weights (clamped -4..4)
    std::uint8_t lod_level = 0;        // the LOD the sender's skinning tables are for
    std::size_t bones = 0;             // the sender's hierarchy size (148 for a Skate 2 game)
};

struct DecodedLook {
    enum class Format { Empty, Skate3, Skate2, Unknown } format = Format::Empty;
    Skate3Look skate3;
    Skate2Look skate2;
    std::string error; // why a Skate 3 / Skate 2 blob was refused (format Unknown then)
};
// Never throws. Empty: no bytes. Unknown: neither sender's format, or a blob that fails a check (error says which).
DecodedLook decode_look(ByteSpan bytes);

} // namespace skate3::online
