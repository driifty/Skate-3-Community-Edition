// SPDX-License-Identifier: BSD-3-Clause
// skate3 shim (not copied from ReXGlue): only rex::filesystem::OpenFile, used by
// Shader::Translation::Dump / Shader::DumpUcode (debug dumps, never called by our
// tools). See ../../NOTICE.md.
#pragma once
#include <cstdio>
#include <filesystem>
#include <string>

namespace rex::filesystem {
inline FILE* OpenFile(const std::filesystem::path& path, const char* mode) {
#ifdef _WIN32
  std::wstring wide_mode;
  for (const char* m = mode; *m; ++m) {
    wide_mode.push_back(wchar_t(*m));
  }
  FILE* file = nullptr;
  return _wfopen_s(&file, path.c_str(), wide_mode.c_str()) == 0 ? file : nullptr;
#else
  return std::fopen(path.c_str(), mode);
#endif
}
}  // namespace rex::filesystem
