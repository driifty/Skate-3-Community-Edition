// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace skate3::viewer {
// HOST: yaw (degrees about +Y) applied to the authored render_locations sun_position. The character-creator set is packed turned by 90 degrees
// ((x,y,z) -> (z,y,-x), tools/cas/pack_createskater.py), so its authored sun (-2, 1.23, -1) must turn with it. 0 for every ordinary map.
inline float scene_sun_yaw_degrees = 0.f;
}
