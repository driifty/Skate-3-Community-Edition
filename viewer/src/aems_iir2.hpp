// Adapted from Skate 3 Rust skate-audio, GNU GPL v3; see docs/licenses/skate-audio-reference-GPL-3.0.txt
#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>

namespace skate3::viewer {
// RECOVERED from the TU3-derived skate-audio dsp/biquad.rs reference:
// raw-Hz RBJ Q=1, Direct Form I; f32 coefficient math and grouped FMA order.
class AemsIir2 {
    bool high_pass_, filtering_{};
    float cached_{}, a1_{}, a2_{}, b0_{}, b1_{}, b2_{};
    float x1_{}, x2_{}, y1_{}, y2_{};
public:
    explicit AemsIir2(bool high_pass = false) : high_pass_(high_pass) {}
    void prepare(float cutoff, float rate = 48000.f) {
        float w = (cutoff / rate) * 6.2831853071795864769f;
        const bool bypass = std::isnan(w) || (high_pass_ ? w <= 0.003141593f : w >= 3.1384511f);
        if (bypass) {
            if (filtering_) x1_ = x2_ = y1_ = y2_ = 0.f;
            filtering_ = false; cached_ = w; return;
        }
        w = high_pass_ ? std::min(w, 3.1384511f) : std::max(w, 0.003141593f);
        if (!filtering_ || std::bit_cast<unsigned>(w) != std::bit_cast<unsigned>(cached_)) {
            const float s = static_cast<float>(std::sin(static_cast<double>(w)));
            const float c = static_cast<float>(std::cos(static_cast<double>(w)));
            const float alpha = 0.5f * s, a0 = 1.f + alpha, inv = 1.f / a0;
            a1_ = (-2.f * c) * inv; a2_ = (1.f - alpha) * inv;
            const float n = high_pass_ ? 1.f + c : 1.f - c;
            b0_ = n / (2.f * a0); b1_ = (high_pass_ ? -1.f : 1.f) * (n * inv); b2_ = b0_;
            cached_ = w;
        }
        filtering_ = true;
    }
    float process(float x, std::size_t block_index) {
        if (!filtering_) return x;
        constexpr float bias = 1.e-18f;
        float t;
        switch (block_index & 7u) {
        case 0: t = std::fma(b1_, x1_, std::fma(b2_, x2_, b0_ * x + bias)); break;
        case 1: t = std::fma(b2_, x2_, std::fma(b1_, x1_, b0_ * x + bias)); break;
        default: t = std::fma(b0_, x, std::fma(b2_, x2_, b1_ * x1_ + bias)); break;
        }
        const float y = std::fma(-a2_, y2_, std::fma(-a1_, y1_, t));
        x2_ = x1_; x1_ = x; y2_ = y1_; y1_ = y;
        return y;
    }
};
} // namespace skate3::viewer
