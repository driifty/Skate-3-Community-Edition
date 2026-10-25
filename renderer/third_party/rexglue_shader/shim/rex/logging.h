// SPDX-License-Identifier: BSD-3-Clause
// skate3 shim (not copied from ReXGlue): replaces a ReXGlue runtime header so the
// vendored Xenia/ReXGlue shader translator builds standalone. See ../../NOTICE.md.
//
// REXGPU_ERROR goes to a replaceable sink (stderr by default) so tools can collect
// translation errors per shader.
#pragma once
#include <cstdio>
#include <format>
#include <string>

namespace rex::shim {
using LogSink = void (*)(const std::string& message);

inline void DefaultGpuErrorSink(const std::string& message) {
  std::fprintf(stderr, "[gpu] %s\n", message.c_str());
}

inline LogSink gpu_error_sink = &DefaultGpuErrorSink;

inline void LogGpuError(const std::string& message) {
  if (gpu_error_sink) {
    gpu_error_sink(message);
  }
}
}  // namespace rex::shim

#define REXGPU_ERROR(...) ::rex::shim::LogGpuError(std::format(__VA_ARGS__))
