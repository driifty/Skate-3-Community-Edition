#include "skate3/animation_clip.hpp"
#include <cmath>
#include <stdexcept>

namespace skate3::research {

AttributeName encode_attribute_name(std::string_view text) {
    AttributeName words{};
    std::size_t position = 0;
    while (position < 30 && position < text.size() && text[position] != '\0') {
        std::uint32_t weight = 79235168u; // 38^5
        const std::size_t word = position / 6;
        for (unsigned count = 0; count < 6 && position < text.size() && text[position] != '\0'; ++count, ++position) {
            const int byte = static_cast<signed char>(text[position]);
            const int digit = byte >= 97 ? byte - 86 : byte > 90 ? byte - 58 : byte > 57 ? byte - 54 : byte - 47;
            words[word] += static_cast<std::uint32_t>(digit) * weight;
            weight /= 38;
        }
    }
    return words;
}

ClipClock ClipClock::from_clip(float frames, float fps, float base_speed, std::uint32_t flags) {
    ClipClock c;
    c.frames = frames; c.fps = fps; c.base_speed = base_speed;
    c.length = (frames - 1.f) / ((1.f * base_speed) * fps);
    c.looping = (flags & 0x10000000u) != 0;
    c.phase_controlled = (flags & 0x40000000u) != 0;
    return c;
}

AdvanceResult add_time(ClipClock& c, float dt) {
    if (c.phase_controlled) throw std::invalid_argument("Phase-controlled clip clock (825902C0) is not ported");
    AdvanceResult r;
    c.time = c.time + dt;                 // 82D25A40 fadds
    r.remaining_before_wrap = c.length - c.time;
    if (!(c.time > c.length)) { r.crossed_end = false; return r; } // fcmpu/bgt
    if (!c.looping) { r.crossed_end = true; r.overshoot = c.time - c.length; return r; }
    if (!(c.length > 0.f) || !std::isfinite(c.time)) throw std::invalid_argument("Looping clip clock cannot terminate");
    while (c.time > c.length) {           // 82D25AA8..82D25AE4
        r.crossed_end = true;
        r.overshoot = c.time - c.length;
        c.time = c.time - c.length;
        ++c.loops_since_evaluation;
    }
    return r;
}

std::uint8_t attribute_status(const ClipClock& c, float begin_norm, float end_norm) {
    if (begin_norm == -1.f) return 6;     // fcmpu/bne against .rdata -1
    const float begin = c.length * begin_norm, end = c.length * end_norm;
    bool overlap;
    if (c.loops_since_evaluation == 0) overlap = (end > c.previous_time) && !(begin > c.time);  // ble polarities
    else overlap = (end > c.previous_time) || !(begin > c.time);
    if (!overlap) return 17;
    if (c.time < begin || c.time > end) return 9;
    return 5;
}

std::vector<AnimationAttribute> clip_attributes(const ClipClock& c, const std::vector<ClipAttribute>& attributes, std::uint32_t mask) {
    std::vector<AnimationAttribute> out;
    for (const auto& a : attributes) {
        std::uint8_t status;
        if (a.begin == -1.f) status = 4;
        else {
            status = attribute_status(c, a.begin, a.end);
            if (!(mask & 0x1Cu & status) || !(mask & 3u & status)) continue;
        }
        AnimationAttribute x;
        x.name = a.name; x.kind = a.kind; x.status = status;
        const unsigned lanes = a.kind == 0 ? 1u : a.kind == 1 ? 4u : a.kind == 3 ? 6u : 0u;
        if (a.kind == 2) throw std::invalid_argument("Curve attributes (82D193E0) are not ported");
        if (a.payload.size() < lanes) throw std::invalid_argument("Truncated clip attribute payload");
        for (unsigned i = 0; i < lanes; ++i) x.payload[i] = a.payload[i];
        x.begin_time = (status & 2) ? -1.f : a.begin * c.length;
        x.end_time = (status & 2) ? -1.f : a.end * c.length;
        out.push_back(x);
    }
    return out;
}
}
