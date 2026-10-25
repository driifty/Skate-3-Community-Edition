// SPDX-License-Identifier: BSD-3-Clause
// skate3 shim (not copied from ReXGlue): replaces a ReXGlue runtime header so the
// vendored Xenia/ReXGlue shader translator builds standalone. See ../../NOTICE.md.
//
// Only the helpers the translator uses from rex/memory/utils.h (Reinterpret, FourCC,
// copy_and_swap); no guest memory, arenas or mappings. Reinterpret and make_fourcc
// follow ReXGlue include/rex/memory/utils.h (Xenia BSD-3).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string_view>
#include <type_traits>

#include <rex/types.h>

namespace rex::memory {

template <typename Dst, typename Src>
void Reinterpret(Dst& dst, const Src& src) {
  static_assert(sizeof(Dst) == sizeof(Src));
  static_assert(std::is_trivially_copyable_v<Dst>);
  static_assert(std::is_trivially_copyable_v<Src>);
  std::memcpy(&dst, &src, sizeof(Dst));
}

template <typename Dst, typename Src>
Dst Reinterpret(const Src& src) {
  Dst dst;
  Reinterpret(dst, src);
  return dst;
}

// Element-wise byte swap (portable loop; the translator swaps microcode once per shader).
template <typename T>
void copy_and_swap(T* dest, const T* src, size_t count) {
  static_assert(sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4 || sizeof(T) == 8);
  for (size_t i = 0; i < count; ++i) {
    T value;
    std::memcpy(&value, src + i, sizeof(T));
    if constexpr (sizeof(T) > 1) {
      value = rex::byte_swap(value);
    }
    std::memcpy(dest + i, &value, sizeof(T));
  }
}

using fourcc_t = uint32_t;

constexpr inline fourcc_t make_fourcc(char a, char b, char c, char d) {
  return fourcc_t((static_cast<fourcc_t>(a) << 24) | (static_cast<fourcc_t>(b) << 16) |
                  (static_cast<fourcc_t>(c) << 8) | static_cast<fourcc_t>(d));
}

constexpr inline fourcc_t make_fourcc(const std::string_view fourcc) {
  if (fourcc.length() != 4) {
    throw std::runtime_error("Invalid fourcc length");
  }
  return make_fourcc(fourcc[0], fourcc[1], fourcc[2], fourcc[3]);
}

}  // namespace rex::memory
