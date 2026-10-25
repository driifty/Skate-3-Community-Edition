// SPDX-License-Identifier: BSD-3-Clause
// skate3 shim (not copied from ReXGlue): replaces a ReXGlue runtime dependency so the
// vendored Xenia/ReXGlue shader translator builds standalone. See ../../NOTICE.md.
//
// Maps the small part of {fmt} the translator uses (fmt::format, fmt::runtime) onto
// C++20 <format>.
#pragma once
#include <cstdarg>
#include <format>
#include <string>
#include <string_view>

namespace fmt {
using std::format;

struct runtime_format_string {
  std::string_view str;
};
inline runtime_format_string runtime(std::string_view s) { return {s}; }

template <typename... Args>
std::string format(runtime_format_string f, const Args&... args) {
  return std::vformat(f.str, std::make_format_args(args...));
}
}  // namespace fmt
