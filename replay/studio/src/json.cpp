// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== json.hpp. HOST.
#include "skate3/replay/studio/json.hpp"

#include <charconv>
#include <cstdio>
#include <stdexcept>

namespace skate3::replay::studio::json {

namespace {

class Reader {
public:
    explicit Reader(std::string_view t) : text_(t) {}
    Value document() {
        skip();
        if (pos_ + 3 <= text_.size() && text_.substr(pos_, 3) == "\xEF\xBB\xBF") { pos_ += 3; skip(); } // a UTF-8 byte order mark
        Value v = value(0);
        skip();
        if (pos_ != text_.size()) fail("text after the end of the document");
        return v;
    }

private:
    [[noreturn]] void fail(const std::string& why) const {
        int line = 1;
        for (std::size_t i = 0; i < pos_ && i < text_.size(); ++i) if (text_[i] == '\n') ++line;
        throw std::runtime_error("line " + std::to_string(line) + ": " + why);
    }
    void skip() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { ++pos_; continue; }
            if (c == '/' && pos_ + 1 < text_.size() && text_[pos_ + 1] == '/') { // a comment line (packs written by hand)
                while (pos_ < text_.size() && text_[pos_] != '\n') ++pos_;
                continue;
            }
            break;
        }
    }
    bool eat(char c) {
        skip();
        if (pos_ < text_.size() && text_[pos_] == c) { ++pos_; return true; }
        return false;
    }
    Value value(int depth) {
        if (depth > 64) fail("nested too deeply");
        skip();
        if (pos_ >= text_.size()) fail("unexpected end of the document");
        const char c = text_[pos_];
        if (c == '{') {
            ++pos_;
            Value v = Value::object();
            if (eat('}')) return v;
            do {
                skip();
                if (pos_ >= text_.size() || text_[pos_] != '"') fail("expected a quoted name");
                std::string key = string();
                if (!eat(':')) fail("expected ':' after \"" + key + "\"");
                v.o.emplace_back(std::move(key), value(depth + 1));
            } while (eat(','));
            if (!eat('}')) fail("expected ',' or '}'");
            return v;
        }
        if (c == '[') {
            ++pos_;
            Value v = Value::array();
            if (eat(']')) return v;
            do { v.a.push_back(value(depth + 1)); } while (eat(','));
            if (!eat(']')) fail("expected ',' or ']'");
            return v;
        }
        if (c == '"') return Value(string());
        if (text_.substr(pos_, 4) == "true") { pos_ += 4; return Value(true); }
        if (text_.substr(pos_, 5) == "false") { pos_ += 5; return Value(false); }
        if (text_.substr(pos_, 4) == "null") { pos_ += 4; return Value(); }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const std::size_t start = pos_;
            while (pos_ < text_.size() && std::string_view("+-0123456789.eE").find(text_[pos_]) != std::string_view::npos) ++pos_;
            double d = 0.0;
            const auto [end, ec] = std::from_chars(text_.data() + start, text_.data() + pos_, d);
            if (ec != std::errc{} || end != text_.data() + pos_) fail("bad number");
            return Value(d);
        }
        fail(std::string("unexpected '") + c + "'");
    }
    std::string string() {
        ++pos_; // the opening quote
        std::string out;
        while (true) {
            if (pos_ >= text_.size()) fail("unterminated string");
            const char c = text_[pos_++];
            if (c == '"') return out;
            if (c != '\\') { out.push_back(c); continue; }
            if (pos_ >= text_.size()) fail("unterminated string");
            const char e = text_[pos_++];
            switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                if (pos_ + 4 > text_.size()) fail("bad \\u escape");
                unsigned code = 0;
                const auto [end, ec] = std::from_chars(text_.data() + pos_, text_.data() + pos_ + 4, code, 16);
                if (ec != std::errc{} || end != text_.data() + pos_ + 4) fail("bad \\u escape");
                pos_ += 4;
                if (code < 0x80) out.push_back(static_cast<char>(code));
                else if (code < 0x800) { out.push_back(static_cast<char>(0xC0 | (code >> 6))); out.push_back(static_cast<char>(0x80 | (code & 0x3F))); }
                else { out.push_back(static_cast<char>(0xE0 | (code >> 12))); out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (code & 0x3F))); }
                break;
            }
            default: fail(std::string("bad escape \\") + e);
            }
        }
    }
    std::string_view text_;
    std::size_t pos_ = 0;
};

void write_string(std::string& out, const std::string& s) {
    out.push_back('"');
    for (const char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", static_cast<unsigned>(c)); out += b; }
            else out.push_back(c);
        }
    }
    out.push_back('"');
}

void write_value(std::string& out, const Value& v, int indent) {
    const auto newline = [&](int level) { out.push_back('\n'); out.append(static_cast<std::size_t>(level) * 2, ' '); };
    switch (v.kind) {
    case Value::Kind::null: out += "null"; break;
    case Value::Kind::boolean: out += v.b ? "true" : "false"; break;
    case Value::Kind::number: {
        char b[32];
        std::snprintf(b, sizeof b, "%.9g", v.n);
        out += b;
        break;
    }
    case Value::Kind::string: write_string(out, v.s); break;
    case Value::Kind::array: {
        // short arrays of numbers on one line (vectors)
        bool flat = v.a.size() <= 4;
        for (const auto& e : v.a) flat = flat && e.is_number();
        out.push_back('[');
        for (std::size_t i = 0; i < v.a.size(); ++i) {
            if (i) out.push_back(',');
            if (flat) { if (i) out.push_back(' '); }
            else newline(indent + 1);
            write_value(out, v.a[i], indent + 1);
        }
        if (!flat && !v.a.empty()) newline(indent);
        out.push_back(']');
        break;
    }
    case Value::Kind::object: {
        out.push_back('{');
        for (std::size_t i = 0; i < v.o.size(); ++i) {
            if (i) out.push_back(',');
            newline(indent + 1);
            write_string(out, v.o[i].first);
            out += ": ";
            write_value(out, v.o[i].second, indent + 1);
        }
        if (!v.o.empty()) newline(indent);
        out.push_back('}');
        break;
    }
    }
}

} // namespace

Value parse(std::string_view text) { return Reader(text).document(); }

std::string write(const Value& v) {
    std::string out;
    write_value(out, v, 0);
    out.push_back('\n');
    return out;
}

} // namespace skate3::replay::studio::json
