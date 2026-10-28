#include "skate3/anim/input/native_math.hpp"

namespace skate3::anim::input {

float reciprocal_estimate(float value) { return 1.0f / value; }

float reciprocal_square_root_estimate(float value) { return 1.0f / std::sqrt(value); }

float magnitude(float squared) {
    float inverse = reciprocal_square_root_estimate(squared);
    for (int i = 0; i < 2; ++i) {
        const float correction = std::fma(-squared, inverse * inverse, 1.0f);
        inverse = std::fma(inverse * 0.5f, correction, inverse);
    }
    return squared == 0.0f ? 0.0f : squared * inverse;
}

namespace {
float refined_reciprocal(float value) {
    const float initial = reciprocal_estimate(value);
    const float first = std::fma(initial, std::fma(-value, initial, 1.0f), initial);
    const float second = std::fma(first, std::fma(-value, first, 1.0f), first);
    return std::isnan(first) ? initial : second;
}
} // namespace

float native_atan(float value) {
    const float absolute = std::fabs(value);
    const bool invert = absolute > 1.0f;
    const float reduced = invert ? refined_reciprocal(absolute) : absolute;
    const bool transform = reduced > bits(0x3e8930a3);
    const float offset = transform ? (invert ? bits(0x3f860a92) : bits(0x3f060a92)) : (invert ? bits(0x3fc90fdb) : 0.0f);
    const float transformed =
        (std::fma(reduced, bits(0x3f3b67af), reduced) - 1.0f) * refined_reciprocal(reduced + bits(0x3fddb3d7));
    const float t = transform ? transformed : reduced;
    const float square = t * t;
    float numerator = std::fma(square, bits(0xbf566bd7), bits(0xc107e9fb));
    numerator = std::fma(square, numerator, bits(0xc1a40bfe));
    numerator = std::fma(square, numerator, bits(0xc15b0533));
    float denominator = std::fma(square, square + bits(0x4170624f), bits(0x426e5052));
    denominator = std::fma(square, denominator, bits(0x42ac5090));
    denominator = std::fma(square, denominator, bits(0x422443e6));
    const float polynomial = std::fma(t, (numerator * square) * refined_reciprocal(denominator), t);
    float result = bits(0x39800000) > std::fabs(t) ? t : polynomial;
    result = (invert ? -result : result) + offset;
    result = value < 0.0f ? -result : result;
    result = value > bits(0x7e800000) ? bits(0x3fc90fdb) : result;
    return -bits(0x7e800000) > value ? -bits(0x3fc90fdb) : result;
}

float left_stick_angle(float x, float y) {
    if (x == 0.0f && y == 0.0f) return 0.0f;
    const float vertical = -y;
    const float reciprocal = reciprocal_estimate(vertical);
    const float refined = std::fma(reciprocal, std::fma(-reciprocal, vertical, 1.0f), reciprocal);
    const float basic = native_atan(std::fma(x, refined, 0.0f));
    const std::uint32_t sign = word(x) & 0x8000'0000u;
    const float pi = bits(0x40490fdbu | sign);
    const float half_pi = bits(0x3fc90fdbu | sign);
    const float angle = 0.0f > vertical ? pi + basic : basic;
    return vertical == 0.0f ? half_pi : angle;
}

float native_sin(float angle) {
    const float turns = std::nearbyint(angle * bits(0x3E22F983));
    const float x = std::fma(-bits(0x40C90FDB), turns, angle);
    const float x2 = x * x;
    float power = x * x2;
    float result = x;
    for (const std::uint32_t coefficient : {0xBE2AAAABu, 0x3C088889u, 0xB9500D01u, 0x3638EF1Du, 0xB2D7322Bu, 0x2F309231u,
                                            0xAB573F9Fu, 0x274A963Cu, 0xA317A4DAu, 0x1EB8DC78u, 0x9A3B0DA1u}) {
        result = std::fma(bits(coefficient), power, result);
        power *= x2;
    }
    return result;
}

} // namespace skate3::anim::input
