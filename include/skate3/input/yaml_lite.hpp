#pragma once
// HOST input: the YAML subset RPCS3's config files use (yaml-cpp block mappings of scalars: `Key: value`, nested by indent,
// plain / "double" / 'single' quoted scalars, # comments). Enough to read and write RPCS3 input configs without a YAML
// library. Sequences and flow collections other than the empty `{}` / `[]` are rejected with an error.
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace skate3::input::yaml {

struct Node {
    bool is_map = false;
    std::string scalar;                               // when !is_map
    std::vector<std::pair<std::string, Node>> items;  // when is_map, in file order
    int line = 0;                                     // 1-based source line (0 = built in code)

    const Node* find(std::string_view key) const;
    Node& set(std::string_view key);                   // inserts a map item (keeps order); makes this a map
    static Node value(std::string text) { Node n; n.scalar = std::move(text); return n; }
};

// nullopt + error text ("line N: ...") on malformed input.
std::optional<Node> parse(std::string_view text, std::string* error = nullptr);
// Block style, two-space indent, scalars quoted the way yaml-cpp quotes them (empty, "Null"-like, leading / trailing
// spaces, special characters -> "double quoted").
std::string emit(const Node& root);
std::string quote_if_needed(std::string_view scalar);

} // namespace skate3::input::yaml
