#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

// Platform-independent decoding for diagnostic HOST inputs. Button labels and
// XInput deadzone are supplied by the Windows adapter, not native game tuning.
namespace skate3::viewer::host {
struct RawPad {
    std::int16_t steer_x{};
    bool push{}, brake{}, pause{}, reset{}, step{}, arrow{};
    std::int16_t left_y{}, right_x{}, right_y{}; // gesture sticks (XInput +Y up)
};
struct PadInput {
    float push{}, steer{}; // positive steer = left
    bool brake{}, pause{}, reset{}, step{}, arrow{};
    // Raw [-1,1] sticks for gesture recognition: [0] left, [1] right, (x, y),
    // XInput orientation. No XInput deadzone here: the recognizer applies the
    // game's own 0.1 component deadzone. PROVISIONAL: the game's cInputMap stage
    // between the pad and 82696030 is not recovered.
    std::array<std::array<float,2>,2> gesture_axes{};
};
inline float axis(std::int16_t raw, std::int16_t deadzone) {
    const int magnitude=std::abs(static_cast<int>(raw));
    if(magnitude<=deadzone)return 0.f;
    const int endpoint=raw<0?32768:32767;
    const float amount=static_cast<float>(magnitude-deadzone)/static_cast<float>(endpoint-deadzone);
    return raw<0?-amount:amount;
}
inline PadInput decode(const RawPad& now,const RawPad& previous,std::int16_t deadzone) {
    PadInput out{now.push?1.f:0.f,-axis(now.steer_x,deadzone),now.brake,
        now.pause&&!previous.pause,now.reset&&!previous.reset,
        now.step&&!previous.step,now.arrow&&!previous.arrow};
    out.gesture_axes={{{axis(now.steer_x,0),axis(now.left_y,0)},{axis(now.right_x,0),axis(now.right_y,0)}}};
    return out;
}
} // namespace skate3::viewer::host
