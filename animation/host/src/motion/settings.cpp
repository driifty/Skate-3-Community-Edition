#include "skate3/anim/motion_host.hpp"

namespace skate3::anim::motion {

MotionSettings load_motion_settings(const StockCollections& data, const AnimationMetadata& metadata) {
    MotionSettings settings;
    settings.pushing = push::load_pushing_settings(data, metadata);
    settings.grind = grind::load_grind_settings(data);
    settings.wipeout = wipeout::load_wipeout_settings(data);
    settings.bump = riding::load_bump_settings(data);
    settings.turning = riding::load_turning_settings(data);
    settings.crouching = riding::load_crouching_settings(data);
    settings.body_tilt = riding::load_body_tilt_settings(data);
    settings.pumping = riding::load_pumping_settings(data);
    settings.sliding = sliding::load_sliding_settings(data);
    settings.spin = air::load_spin_settings(data);
    settings.air_leg = air::load_air_leg_settings(data);
    settings.kickturn = riding::load_kickturn_settings(data);
    settings.manual = riding::load_manual_settings(data);
    settings.hippy_jump = air::load_hippy_jump_settings(data);
    settings.finger_flip = air::load_finger_flip_settings(data);
    settings.moving_object = moving_object::load_settings(data); // TU3 beyond the reference, so loaded last
    return settings;
}

} // namespace skate3::anim::motion
