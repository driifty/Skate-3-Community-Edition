// Adapted from Skate 3 Rust skate-audio/world/ambience.rs (GNU GPL v3).
// Reference license: docs/licenses/skate-audio-reference-GPL-3.0.txt
// RECOVERED phase/timer rules: TU3 824D3C28 / 824D3FE0 / 824D41E0.
#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
namespace skate3::viewer::audio {
enum class AmbiencePhase : std::uint32_t { silent, steady, fade_out, fade_in };
struct AmbienceChange { bool start_bed{}, stop_bed{}, start_crossfade{}, stop_crossfade{}; };
class WorldAmbienceState {
    bool crossfade_{};
    static std::int32_t integer(float x) {
        if(std::isnan(x)) return std::numeric_limits<std::int32_t>::min();
        if(x>=2147483648.f) return std::numeric_limits<std::int32_t>::max();
        if(x<=-2147483648.f) return std::numeric_limits<std::int32_t>::min();
        return static_cast<std::int32_t>(x);
    }
public:
    std::uint64_t current{};
    AmbiencePhase phase{AmbiencePhase::silent};
    float out_time{}, in_time{};
    AmbienceChange process(std::uint64_t desired,float dt,float fade_in,float fade_out,bool crossfade_ready) {
        AmbienceChange change;
        if(desired!=current) {
            switch(phase) {
            case AmbiencePhase::steady:
                if(current==0) phase=AmbiencePhase::silent;
                else {
                    phase=AmbiencePhase::fade_out; out_time=0.f;
                    if(desired!=0 && crossfade_ready) {
                        change.stop_crossfade=crossfade_; change.start_crossfade=true; crossfade_=true;
                    }
                }
                return change;
            case AmbiencePhase::fade_out:
                out_time+=dt;
                if(out_time>fade_out) { change.stop_bed=true; phase=AmbiencePhase::silent; }
                return change;
            case AmbiencePhase::silent:
                if(desired!=0) { phase=AmbiencePhase::fade_in; in_time=0.f; change.start_bed=true; }
                current=desired; return change;
            case AmbiencePhase::fade_in: break;
            }
        }
        switch(phase) {
        case AmbiencePhase::fade_in:
            in_time+=dt;
            if(in_time>fade_in) {change.stop_crossfade=crossfade_; crossfade_=false; phase=AmbiencePhase::steady;}
            break;
        case AmbiencePhase::fade_out:
            in_time=std::fma(-(out_time/fade_out),fade_in,fade_in);
            phase=AmbiencePhase::fade_in; break;
        default: break;
        }
        return change;
    }
    std::int32_t input(float fade_in,float fade_out) const {
        switch(phase) {
        case AmbiencePhase::silent: return 32767;
        case AmbiencePhase::steady: return 0;
        case AmbiencePhase::fade_out: return std::clamp(integer((out_time/fade_out)*32767.f),0,32767);
        case AmbiencePhase::fade_in: {
            const auto value=std::bit_cast<std::int32_t>(32767u-static_cast<std::uint32_t>(integer((in_time/fade_in)*32767.f)));
            return std::clamp(value,0,32767);
        }
        }
        return 32767;
    }
};
}
