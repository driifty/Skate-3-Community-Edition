// SPDX-License-Identifier: BSD-3-Clause
// skate3 shim (not copied from ReXGlue): ReXGlue is built as C++23 and its headers use
// std::byteswap (rex/types.h) and std::unreachable (rex/assert.h). This project builds
// the translator as C++20, so this header is force-included (/FI, see CMakeLists.txt)
// and provides both when the standard library does not. See ../NOTICE.md.
#pragma once
#include <bit>
#include <concepts>
#include <cstdint>
#include <type_traits>
#include <utility>

#if !defined(__cpp_lib_byteswap)
namespace std {
template <class T>
  requires std::is_integral_v<T>
constexpr T byteswap(T value) noexcept {
  using U = std::make_unsigned_t<T>;
  U v = static_cast<U>(value), r = 0;
  for (size_t i = 0; i < sizeof(T); ++i) {
    r = static_cast<U>((r << 8) | (v & 0xFF));
    v = static_cast<U>(v >> 8);
  }
  return static_cast<T>(r);
}
}  // namespace std
#endif

#if !defined(__cpp_lib_unreachable)
namespace std {
[[noreturn]] inline void unreachable() {
#if defined(_MSC_VER) && !defined(__clang__)
  __assume(false);
#else
  __builtin_unreachable();
#endif
}
}  // namespace std
#endif
