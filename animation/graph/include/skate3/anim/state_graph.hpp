#pragma once
// Stock TU3 `.stategraph` decoding, independent of graph execution
// (research/ANIMATION_GRAPH.md). Port of the Skate 3 Rust reference
// skate-data `state_graph.rs` and `state_graph/attributes.rs`.
//
// ReadElement 82C15DE0 reads a NUL-terminated tag, BinaryAttributeMap
// 82C14F38, a big-endian child count, then children in file order. Each
// attribute stores two strings (name, text), a float word and a boolean byte.
// All three value representations are kept: re-parsing the text loses stock
// data. Includes are already expanded in the stock binary files.
// Provenance: RECOVERED per reference; the C++ re-encoder is checked
// byte-exact against both stock graphs (tests/graph_stock_tests.cpp).
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::anim::graph {

// Explicit failure for malformed graph data, binding or registration.
class GraphError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct GraphAttribute {
    std::string name;
    std::string text;
    std::uint32_t float_bits{};
    std::uint8_t boolean_byte{};
    bool operator==(const GraphAttribute&) const = default;
};

struct GraphElement {
    // Byte offset of the tag in the original file, for binding diagnostics.
    std::size_t source_offset{};
    std::string tag;
    // File order, including duplicate names. Native hash-map binding is a
    // separate operation; the decoder never discards attributes.
    std::vector<GraphAttribute> attributes;
    // Indices into StateGraph::elements, in original child order.
    std::vector<std::size_t> children;
    bool operator==(const GraphElement&) const = default;
};

struct StateGraph {
    // Preorder arena. Element zero is the single file root.
    std::vector<GraphElement> elements;

    // Throws GraphError ("Cannot read graph ..." / "Invalid graph ...: ...").
    static StateGraph load(const std::filesystem::path& path);
    // Throws GraphError ("stategraph byte 0x..: ..."). No partial graph.
    static StateGraph decode(std::span<const std::uint8_t> bytes);
    // Inverse of decode in ReadElement layout (preorder, children in order).
    // Not a TU3 routine: used to prove the decoder is lossless.
    std::vector<std::uint8_t> encode() const;
    bool operator==(const StateGraph&) const = default;
};

// BinaryAttributeMap keys (82B92B98) and lookup/insert semantics. This is the
// graph's 32-bit hash, not Attribulator's 64-bit field hash.
// Attribute/tag callers use zero for missing or empty strings; 82B92B98 itself
// has a different, nonzero result for a zero-length buffer.
std::uint32_t key_hash(std::string_view text);
// Complete 82B92B98, including each tail length and wrapping 32-bit arithmetic.
std::uint32_t byte_hash(std::span<const std::uint8_t> bytes);

// Native 82C19BB0 is unique insertion by the hashed key: the first record wins
// for duplicate keys, including collisions between differently spelled keys.
// Original record order and all encodings remain available in GraphElement.
// Holds pointers into the element's records; the graph must outlive it.
class Attributes {
public:
    explicit Attributes(std::span<const GraphAttribute> attributes);
    const GraphAttribute* get(std::string_view name) const;
    // 82C14E10. A present empty string is not the default.
    std::optional<std::string_view> text(std::string_view name) const;
    // 82C151B0 returns the stored byte without boolean normalization.
    std::uint8_t boolean_byte(std::string_view name, std::uint8_t default_value) const;
    // 82C15308; callers of 82C15258 supply the native zero default.
    std::uint32_t float_bits(std::string_view name, std::uint32_t default_value) const;

private:
    std::map<std::uint32_t, const GraphAttribute*> entries_;
};

} // namespace skate3::anim::graph
