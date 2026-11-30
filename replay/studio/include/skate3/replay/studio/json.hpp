// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== A small JSON value, reader and writer for FX packs (info.json) and the editor's project files. HOST.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::replay::studio::json {

struct Value {
    enum class Kind : std::uint8_t { null, boolean, number, string, array, object } kind = Kind::null;
    bool b = false;
    double n = 0.0;
    std::string s;
    std::vector<Value> a;
    std::vector<std::pair<std::string, Value>> o; // in file order

    Value() = default;
    Value(bool v) : kind(Kind::boolean), b(v) {}
    Value(double v) : kind(Kind::number), n(v) {}
    Value(float v) : kind(Kind::number), n(v) {}
    Value(int v) : kind(Kind::number), n(v) {}
    Value(std::uint32_t v) : kind(Kind::number), n(v) {}
    Value(std::string v) : kind(Kind::string), s(std::move(v)) {}
    Value(std::string_view v) : kind(Kind::string), s(v) {}
    Value(const char* v) : kind(Kind::string), s(v) {}
    static Value array() { Value v; v.kind = Kind::array; return v; }
    static Value object() { Value v; v.kind = Kind::object; return v; }

    bool is_object() const { return kind == Kind::object; }
    bool is_array() const { return kind == Kind::array; }
    bool is_number() const { return kind == Kind::number; }
    bool is_string() const { return kind == Kind::string; }
    const Value* get(std::string_view key) const {
        for (const auto& [k, v] : o) if (k == key) return &v;
        return nullptr;
    }
    Value& set(std::string_view key, Value v) {
        for (auto& [k, existing] : o) if (k == key) { existing = std::move(v); return existing; }
        o.emplace_back(std::string(key), std::move(v));
        return o.back().second;
    }
    Value& push(Value v) { a.push_back(std::move(v)); return a.back(); }
    double number(std::string_view key, double fallback) const {
        const auto* v = get(key);
        return v && v->is_number() ? v->n : fallback;
    }
    std::string string(std::string_view key, std::string fallback = {}) const {
        const auto* v = get(key);
        return v && v->is_string() ? v->s : fallback;
    }
    bool boolean(std::string_view key, bool fallback) const {
        const auto* v = get(key);
        return v && v->kind == Kind::boolean ? v->b : fallback;
    }
};

// Throws std::runtime_error("line N: why") on a malformed document.
Value parse(std::string_view text);
// Two-space indented; numbers with up to 9 significant digits (floats survive the round trip).
std::string write(const Value&);

} // namespace skate3::replay::studio::json
