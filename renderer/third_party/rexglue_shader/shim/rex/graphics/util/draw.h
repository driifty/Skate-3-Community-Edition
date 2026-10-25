// SPDX-License-Identifier: BSD-3-Clause
// skate3 shim: only the D3D10 standard sample positions from ReXGlue
// include/rex/graphics/util/draw.h + src/graphics/util/draw.cpp:96-97 (Xenia, BSD-3;
// see ../../../../LICENSE), used by spirv_translator_rb.cpp. The viewport and
// register-file helpers are not vendored (they pull in the register file, texture
// cache and trace writer). See ../../../../NOTICE.md.
#pragma once
#include <cstdint>

namespace rex::graphics::draw_util {
// In 1/16 pixel units.
inline constexpr int8_t kD3D10StandardSamplePositions2x[2][2] = {{4, 4}, {-4, -4}};
inline constexpr int8_t kD3D10StandardSamplePositions4x[4][2] = {{-2, -6}, {6, -2}, {-6, 2}, {2, 6}};
}  // namespace rex::graphics::draw_util
