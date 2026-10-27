#pragma once
// Shared vocabulary of the MotionGraph host port (skate-game graph_host/).
// Provenance: RECOVERED per reference (Skate 3 Rust, skate-game graph_host);
// addresses in family headers are the reference's TU3 leads unless marked
// VERIFIED. Errors are std::runtime_error where the reference returns Err;
// MotionHost::run collects them into the tick diagnostics exactly as the
// reference's `run` does, so nothing is silently dropped.
#include "skate3/anim/graph_runtime.hpp"
#include "skate3/anim/playback.hpp"
#include "skate3/anim/state_graph.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace skate3::anim::motion {

using graph::BehaviorId;
using graph::Frame;

// Controller lifecycle phase as the reference passes it to every family
// (u8): 0 = Begin, 1 = Update, 2 = End.
using Phase = std::uint8_t;
inline constexpr Phase begin_phase = 0;
inline constexpr Phase update_phase = 1;
inline constexpr Phase end_phase = 2;

// skate-core point_graph.rs PointGraph<N> (authored knots). Its native
// endpoint/slope-first evaluator is ported with its first consumer (wave 2).
template <std::size_t N>
struct PointGraph {
    std::array<float, N> x{};
    std::array<float, N> y{};
};

// Explicit gap markers for families whose execution is not ported yet. The
// message is "MotionGraph <family> execution not yet ported: <operation>" /
// "MotionGraph <family> condition not yet ported: <condition>".
[[noreturn]] void not_ported(std::string_view family, std::string_view operation);
[[noreturn]] void condition_not_ported(std::string_view family, std::string_view condition);

// Rust `option.ok_or(message)?`.
template <class T>
const T& require(const std::optional<T>& value, const char* message) {
    if (!value) throw std::runtime_error(message);
    return *value;
}
template <class T>
T& require(std::optional<T>& value, const char* message) {
    if (!value) throw std::runtime_error(message);
    return *value;
}

// SettableAttribute{name, value, normalized=false, sequence=-1}: the scalar
// parameter write used by almost every leaf (82D19100 queue).
void set_parameter(MotionAnimation& animation, const AttributeName& name, float value);

// Attribute readers with the reference's exact default handling.
// f32::from_bits(a.float_bits(name, default.to_bits()))
float float_attribute(const graph::Attributes& a, std::string_view name, float fallback);
float float_attribute_bits(const graph::Attributes& a, std::string_view name, std::uint32_t fallback_bits);
// a.get(name).map(|v| f32::from_bits(v.float_bits))
std::optional<float> optional_float(const graph::Attributes& a, std::string_view name);
// encode(a.text(name).unwrap_or(fallback))
AttributeName name_attribute(const graph::Attributes& a, std::string_view name, std::string_view fallback);
// a.text(name).unwrap_or(fallback).to_owned()
std::string text_attribute(const graph::Attributes& a, std::string_view name, std::string_view fallback);
std::optional<std::string> optional_text(const graph::Attributes& a, std::string_view name);
// a.text("name") (untrimmed), as most family parsers match it.
std::optional<std::string_view> operation_name(const graph::Attributes& a);

// Rust str::trim_matches(|c| c.is_whitespace() || c == '\0') over UTF-8 text:
// Unicode White_Space code points and NUL are removed from both ends.
std::string_view trim_name(std::string_view text);

// Rust `value as i32`: saturating, NaN -> 0.
std::int32_t saturating_i32(float value);

// Rust `Display` of an f32 in error messages (shortest fixed, NaN, inf).
std::string display_f32(float value);

} // namespace skate3::anim::motion
