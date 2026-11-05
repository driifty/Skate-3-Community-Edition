// Adapted from Skate 3 Rust skate-audio, GNU GPL v3; see docs/licenses/skate-audio-reference-GPL-3.0.txt
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace skate3::viewer {
// RECOVERED (skate-audio dsp/peaking.rs, PI20 sub_82B2C658): RBJ peaking EQ,
// [freq Hz, linear gain, Q]; bypassed only at gain exactly 1.0; Q clamped 0.2..20.
struct AemsPeakingIir2 {
    float freq{96000.f}, gain{1.f}, q{3.f};
    float b0{}, b1{}, b2{}, a1{}, a2{};
    void prepare(float rate = 48000.f) {
        const float w = std::clamp((freq / rate) * 6.2831853071795864769f, 0.003141593f, 3.1384511f);
        const float qq = std::clamp(q, 0.2f, 20.f), a = std::sqrt(std::max(gain, 0.f));
        const float s = static_cast<float>(std::sin(static_cast<double>(w)));
        const float c = static_cast<float>(std::cos(static_cast<double>(w)));
        const float alpha = s / (2.f * qq), inv = 1.f / (1.f + alpha / a);
        b0 = (1.f + alpha * a) * inv; b1 = (-2.f * c) * inv; b2 = (1.f - alpha * a) * inv;
        a1 = b1; a2 = (1.f - alpha / a) * inv;
    }
};

// eEQChain bus (bus/eqchain.rs; audio-specs/aems-eqchain-buses-spec.md section 3):
// DCl0 clip -> PI20#1 -> PI20#2, 6 channels. A create-flagged resolve by the local
// player after a clear re-rolls each value on the 11-point grid b + k(a-b)/10.
// INFERRED: a one-shot pre-render takes the bus as resolved at its post; retail
// filters the shared bus live, so a later resolve can change a still-sounding voice.
// PROVISIONAL: k comes from a local LCG, not the retail title generator stream.
class AemsEqBus {
    std::array<std::array<float, 2>, 6> ranges_;
    float clip_;
    std::array<AemsPeakingIir2, 2> eq_{};
    std::array<std::array<std::array<float, 4>, 6>, 2> stream_history_{};
    std::uint32_t seed_{0x0F1E2D3Cu};
public:
    AemsEqBus(const std::array<std::array<float, 2>, 6>& ranges, float clip) : ranges_(ranges), clip_(clip) {}
    void reroll() {
        for (std::size_t i = 0; i < 6; ++i) {
            const auto [a, b] = ranges_[i];
            float v = b;
            if (a != b) {
                seed_ = seed_ * 1103515245u + 12345u;
                v = std::fma(static_cast<float>((seed_ >> 16) % 11u) * (a - b), 0.1f, b);
            }
            auto& eq = eq_[i / 3];
            (i % 3 == 0 ? eq.freq : i % 3 == 1 ? eq.gain : eq.q) = v;
        }
    }
    const std::array<AemsPeakingIir2, 2>& eq() const { return eq_; }
    // Filters interleaved 6-channel float PCM in place (fresh history per voice).
    void process(std::vector<float>& pcm) {
        if (!(clip_ >= 100.f))
            for (auto& s : pcm) s = std::clamp(s, -clip_, clip_);
        for (auto& eq : eq_) {
            if (eq.gain == 1.f) continue;
            eq.prepare();
            std::array<std::array<float, 4>, 6> h{};
            for (std::size_t i = 0; i < pcm.size(); ++i) {
                auto& [x1, x2, y1, y2] = h[i % 6];
                const float x = pcm[i];
                const float y = eq.b0 * x + eq.b1 * x1 + eq.b2 * x2 - eq.a1 * y1 - eq.a2 * y2;
                x2 = x1; x1 = x; y2 = y1; y1 = y; pcm[i] = y;
            }
        }
    }
    // Streaming variant for a shared live bus: retain each channel's IIR state
    // across blocks so the filter does not restart on every audio callback.
    void process_streaming(float* pcm, std::size_t sample_count) {
        if (!pcm) return;
        if (!(clip_ >= 100.f))
            for (std::size_t i = 0; i < sample_count; ++i) pcm[i] = std::clamp(pcm[i], -clip_, clip_);
        for (std::size_t stage = 0; stage < eq_.size(); ++stage) {
            auto& eq = eq_[stage];
            auto& histories = stream_history_[stage];
            // Native PI20 clears its delay state when its unity-gain bypass
            // becomes active; stale history must not return on a later preset.
            if (eq.gain == 1.f) { histories = {}; continue; }
            eq.prepare();
            for (std::size_t i = 0; i < sample_count; ++i) {
                auto& h = histories[i % 6];
                auto& [x1, x2, y1, y2] = h;
                const float x = pcm[i];
                const float y = eq.b0 * x + eq.b1 * x1 + eq.b2 * x2 - eq.a1 * y1 - eq.a2 * y2;
                x2 = x1; x1 = x; y2 = y1; y1 = y; pcm[i] = y;
            }
        }
    }
};

// RECOVERED vault record DA24A51DDC51EDF3 (bus 1: landing, shoe scuffs, foot taps,
// push plant/lift): PI20#1 150..500 Hz / 0.75..1.25 / Q 0.25..1.5, PI20#2
// 1000..7500 Hz / 0.25..2.5 / Q 0.25..1.5, clip 100 (bypass).
inline AemsEqBus make_eq_bus1() {
    return AemsEqBus({{{500.f, 150.f}, {1.25f, 0.75f}, {1.5f, 0.25f},
                       {7500.f, 1000.f}, {2.5f, 0.25f}, {1.5f, 0.25f}}}, 100.f);
}
} // namespace skate3::viewer
