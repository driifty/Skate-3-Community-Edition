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
// The profile text with only the lines a builder reads (select / scalar / tint / stamp / skin / male, and without), each checked:
// slot and scalar names of letters, digits, '.', '_' only, ids as hex, numbers finite. Empty when a line is malformed
// or the text is longer than the limits; `problem` (when given) then says which line. A tint may end "whole" (an item
// tinted whole) and a skin line (a custom top's bare torso) is kept; a stamp_png line (a graphic from the sender's own
// folder, which no other game has) is dropped, not a refusal. (2026-11-30, the user: two clients wearing custom
// cosmetics each saw their own skater twice: the text of a skater with such lines was refused whole, so both sent the
// stock look and "the puppet already shows it".)
std::string checked_profile_text(std::string_view text, std::string* problem = nullptr);
// ==== foreign cosmetics ==== (DESIGN, this port's own) a created skater wearing items of Skate 2 / Skate 1 (their model ids carry
// the game's marker in the top 16 bits: 0x5332 Skate 2, 0x5331 Skate 1, assets/foreign_cosmetics.hpp) also sends how it is drawn
// without those games: "without <mask> <slot> <model> <material>" lines, the select lines of CasSession::profile_text_without(mask)
// (mask bits: 1 Skate 2, 2 Skate 1, 4 ==== marquee items ==== Skate 3's marquee characters' clothes and props (marker 0x534D): every
// player of this port has them, a Skate 2 game does not; one set of lines per mask the skater needs). An older build of this port
// refuses a text with such lines (its check knows no "without") and shows the stock skater, as it would a look it cannot read.
unsigned foreign_bit(std::uint64_t model); // 1 a Skate 2 model id, 2 a Skate 1 one, 4 a marquee one, 0 any other
// The text a receiver missing the games in `missing` (mask) draws: the sender's select lines for that mask (the exact one, else the one
// without both) in place of its own, every without line dropped. With `missing` 0, or no lines for it (an older sender: those parts
// are then left out of the puppet), the text with the without lines dropped.
std::string profile_text_for(std::string_view text, unsigned missing);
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
    std::string embedded_look;         // this port's own look riding in a user-generated stamp (EMBEDDED_LOOK_TAG + base64)
};

struct DecodedLook {
    // Skate3: this port's look, sent alone or riding in a Skate 2 character (`embedded`: then `skate2` holds that character).
    enum class Format { Empty, Skate3, Skate2, Unknown } format = Format::Empty;
    Skate3Look skate3;
    Skate2Look skate2;
    bool embedded = false;
    std::string error; // why a Skate 3 / Skate 2 blob was refused (format Unknown then)
};
// Never throws. Empty: no bytes. Unknown: neither sender's format, or a blob that fails a check (error says which).
DecodedLook decode_look(ByteSpan bytes);

// ---- this port's skater in the Skate 2 Rust port's format ----
// HOST (user 2026-11-29: Skate 2 players "see me im just the default skater"): a Skate 2 game builds a player's skater only from
// its own character format (above), from the files its mounts hold; with Skate 3's data linked those include Skate 3's
// createacharacter.big (Rust skate3_link.rs / skate3.rs world_archives), so a Skate 3 created skater's recipe builds there. The
// server keeps one recipe a player, so this port's own look rides along as a user-generated stamp, which the Rust receiver drops
// before anything reads it (characters.rs `shared`) and this port's receivers read back (decode_look: format Skate3, embedded).
// The layout: research/ONLINE.md "Our skater in a Skate 2 game".
inline constexpr std::string_view EMBEDDED_LOOK_TAG = "S3LOOK1:";
struct Skate2LookWrite {
    struct Colour { std::int32_t key = 0; std::array<float, 3> base{}, highlight{}; std::uint64_t model = 0, material = 0; };
    struct Part { std::uint64_t component = 0, model = 0, lod = 0; std::vector<std::uint64_t> remap; std::uint64_t fallback = 0, packed = 0; };
    using Matrix = std::array<float, 16>; // as the RX2 stores it (row vectors)
    using Sqt = std::array<float, 12>;    // AndaleSqt: scale xyzw, rotation xyzw, translation xyzw
    Bytes skate3_recipe;                  // a Skate 3 CharacterEntity::Pack v7 recipe: its header and parts are kept
    bool male = true;
    std::vector<Colour> colours;          // Customizations v2 colours (key, tint, the part it is drawn on)
    std::vector<float> morphs;            // empty or 21 body zone weights
    Bytes embedded_look;                  // this port's own look (encode_skate3_look), empty for none
    std::uint8_t lod_level = 0;           // the skinning tables' LOD
    std::vector<Matrix> hierarchy_inverse_bind;
    std::vector<Part> parts;              // one per component / model / LOD at lod_level, in recipe order
    std::vector<std::int32_t> parents;    // the hierarchy (the wire's 148 bones); bone 0 the trajectory
    std::vector<Sqt> bind;                // its RIG_TPOSE locals
    std::uint64_t hips = 0, board = 0;
    std::array<std::uint64_t, 14> twist{};
    std::array<float, 6> bounds{};        // the level-0 parts' box, min xyz then max xyz (y lowered by 1)
};
// The Recipe bytes (version 1, a Skate 2 game's character), or empty with `error` set when the input does not fit together or
// the result is larger than a recipe may be.
Bytes encode_skate2_look(const Skate2LookWrite& look, std::string* error = nullptr);
// A v7 recipe's schema and parts (its customizations, of whichever game's version, not read). Throws when it does not parse.
std::vector<Skate2Look::Component> recipe_components(ByteSpan recipe, std::string* schema = nullptr);

} // namespace skate3::online
