// SPDX-License-Identifier: BSD-3-Clause
// skate3 shim (not copied from ReXGlue): replaces a ReXGlue runtime header so the
// vendored Xenia/ReXGlue shader translator builds standalone. See ../../NOTICE.md.
//
// Process-wide configuration variables instead of ReXGlue cvars. Defaults match
// ReXGlue's REXCVAR_DEFINE_* values.
#pragma once
#include <string>

namespace rex::shim_config {
// ReXGlue command_processor.cpp: REXCVAR_DEFINE_BOOL(draw_resolution_scaled_texture_offsets, true)
inline bool draw_resolution_scaled_texture_offsets = true;
// ReXGlue flags.cpp: REXCVAR_DEFINE_STRING(dump_shaders, ""). Keep empty: game-derived
// microcode must never be dumped by the translator itself.
inline std::string dump_shaders;
}  // namespace rex::shim_config

#define REXCVAR_GET(name) (::rex::shim_config::name)
