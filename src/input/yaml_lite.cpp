// HOST input: a YAML subset reader / writer for RPCS3 config files. See include/skate3/input/yaml_lite.hpp.
#include "skate3/input/yaml_lite.hpp"

#include <algorithm>
#include <cctype>

namespace skate3::input::yaml {
namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

void append_utf8(std::string& out, unsigned code) {
    if (code < 0x80) out += static_cast<char>(code);
    else if (code < 0x800) { out += static_cast<char>(0xC0 | (code >> 6)); out += static_cast<char>(0x80 | (code & 0x3F)); }
    else if (code < 0x10000) {
        out += static_cast<char>(0xE0 | (code >> 12)); out += static_cast<char>(0x80 | ((code >> 6) & 0x3F)); out += static_cast<char>(0x80 | (code & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (code >> 18)); out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F)); out += static_cast<char>(0x80 | (code & 0x3F));
    }
}

// Reads a scalar starting at s[0]; `rest` gets what follows it. Returns nullopt on an unterminated quote.
std::optional<std::string> scalar(std::string_view s, std::string_view& rest, bool is_key) {
    if (!s.empty() && s.front() == '"') {
        std::string out;
        for (std::size_t i = 1; i < s.size(); ++i) {
            const char c = s[i];
            if (c == '"') { rest = s.substr(i + 1); return out; }
            if (c != '\\' || i + 1 >= s.size()) { out += c; continue; }
            const char e = s[++i];
            switch (e) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case '0': out += '\0'; break;
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'x': case 'u': case 'U': {
                const std::size_t digits = e == 'x' ? 2 : e == 'u' ? 4 : 8;
                if (i + digits >= s.size()) return std::nullopt;
                unsigned code = 0;
                for (std::size_t d = 0; d < digits; ++d) {
                    const char h = s[i + 1 + d];
                    if (!std::isxdigit(static_cast<unsigned char>(h))) return std::nullopt;
                    code = code * 16 + static_cast<unsigned>(std::isdigit(static_cast<unsigned char>(h)) ? h - '0' : (std::tolower(h) - 'a' + 10));
                }
                i += digits;
                append_utf8(out, code);
                break;
            }
            default: out += e; break;
            }
        }
        return std::nullopt;
    }
    if (!s.empty() && s.front() == '\'') {
        std::string out;
        for (std::size_t i = 1; i < s.size(); ++i) {
            if (s[i] == '\'') {
                if (i + 1 < s.size() && s[i + 1] == '\'') { out += '\''; ++i; continue; }
                rest = s.substr(i + 1);
                return out;
            }
            out += s[i];
        }
        return std::nullopt;
    }
    // Plain: a key ends at ": " (or a final ':'); a value runs to a " #" comment.
    std::size_t end = s.size();
    if (is_key) {
        for (std::size_t i = 0; i < s.size(); ++i)
            if (s[i] == ':' && (i + 1 == s.size() || s[i + 1] == ' ' || s[i + 1] == '\t')) { end = i; break; }
    } else {
        for (std::size_t i = 1; i < s.size(); ++i)
            if (s[i] == '#' && (s[i - 1] == ' ' || s[i - 1] == '\t')) { end = i; break; }
    }
    rest = s.substr(end);
    return std::string(trim(s.substr(0, end)));
}

struct Frame { int indent; Node* node; };

} // namespace

const Node* Node::find(std::string_view key) const {
    for (const auto& [k, v] : items)
        if (k == key) return &v;
    return nullptr;
}

Node& Node::set(std::string_view key) {
    is_map = true;
    for (auto& [k, v] : items)
        if (k == key) return v;
    items.emplace_back(std::string(key), Node{});
    return items.back().second;
}

std::optional<Node> parse(std::string_view text, std::string* error) {
    const auto fail = [&](int line, std::string what) -> std::optional<Node> {
        if (error) *error = "line " + std::to_string(line) + ": " + what;
        return std::nullopt;
    };
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
        text.remove_prefix(3);
    Node root;
    root.is_map = true;
    std::vector<Frame> stack{{-1, &root}};
    Node* pending = nullptr; // the last key with no value: its children follow, indented
    int pending_indent = -1;
    int number = 0;
    while (!text.empty()) {
        const std::size_t newline = text.find('\n');
        std::string_view line = text.substr(0, newline);
        text = newline == std::string_view::npos ? std::string_view{} : text.substr(newline + 1);
        ++number;
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        int indent = 0;
        while (static_cast<std::size_t>(indent) < line.size() && line[static_cast<std::size_t>(indent)] == ' ') ++indent;
        std::string_view body = line.substr(static_cast<std::size_t>(indent));
        if (!body.empty() && body.front() == '\t') return fail(number, "tab indentation");
        if (trim(body).empty() || body.front() == '#') continue;
        if (indent == 0 && (body.starts_with("---") || body.starts_with("..."))) continue;
        if (body.front() == '-' && (body.size() == 1 || body[1] == ' ')) return fail(number, "sequences are not supported");
        if (pending) {
            if (indent > pending_indent) {
                pending->is_map = true;
                stack.push_back({indent, pending});
            }
            pending = nullptr;
        }
        if (stack.front().indent < 0) stack.front().indent = indent;
        while (stack.size() > 1 && indent < stack.back().indent) stack.pop_back();
        if (indent != stack.back().indent) return fail(number, "inconsistent indentation");
        std::string_view rest;
        auto key = scalar(body, rest, true);
        if (!key) return fail(number, "unterminated quoted key");
        rest = trim(rest);
        if (rest.empty() || rest.front() != ':') return fail(number, "expected `key: value`");
        rest = trim(rest.substr(1));
        Node& parent = *stack.back().node;
        if (parent.find(*key)) return fail(number, "duplicate key \"" + *key + "\"");
        Node& child = parent.set(*key);
        child.line = number;
        if (rest.empty() || rest.front() == '#') {
            pending = &child;
            pending_indent = indent;
            continue;
        }
        if (rest == "{}") { child.is_map = true; continue; }
        if (rest.front() == '[' || rest.front() == '{') return fail(number, "flow collections are not supported");
        if (rest.front() == '|' || rest.front() == '>') return fail(number, "block scalars are not supported");
        std::string_view after;
        auto value = scalar(rest, after, false);
        if (!value) return fail(number, "unterminated quoted value");
        after = trim(after);
        if (!after.empty() && after.front() != '#') return fail(number, "unexpected text after the value");
        child.scalar = *value;
    }
    return root;
}

std::string quote_if_needed(std::string_view s) {
    bool quote = s.empty() || s.front() == ' ' || s.back() == ' ';
    // yaml-cpp's emitter quotes the null spellings only (booleans and yes / no stay plain: RPCS3 writes `Mirrored: false`).
    static constexpr std::string_view reserved[] = {"null", "Null", "NULL", "~"};
    if (!quote)
        for (const auto r : reserved)
            if (s == r) quote = true;
    if (!quote) {
        const char first = s.front();
        if (std::string_view("-?:,[]{}#&*!|>'\"%@`").find(first) != std::string_view::npos && !(first == '-' && s.size() > 1 && s[1] != ' '))
            quote = true;
        if (s.find(": ") != std::string_view::npos || s.find(" #") != std::string_view::npos || s.back() == ':') quote = true;
        for (const char c : s)
            if (static_cast<unsigned char>(c) < 0x20) quote = true;
    }
    if (!quote) return std::string(s);
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c == '\n') out += "\\n";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out + '"';
}

namespace {
void emit_map(const Node& node, int indent, std::string& out) {
    for (const auto& [key, value] : node.items) {
        out.append(static_cast<std::size_t>(indent), ' ');
        out += quote_if_needed(key);
        out += ':';
        if (value.is_map) {
            if (value.items.empty()) out += " {}\n";
            else { out += '\n'; emit_map(value, indent + 2, out); }
        } else {
            out += ' ';
            out += quote_if_needed(value.scalar);
            out += '\n';
        }
    }
}
} // namespace

std::string emit(const Node& root) {
    std::string out;
    emit_map(root, 0, out);
    return out;
}

} // namespace skate3::input::yaml
