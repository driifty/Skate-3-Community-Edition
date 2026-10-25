// SPDX-License-Identifier: GPL-3.0-only
// Parser for Xbox 360 XDK compiled shader objects (.vpo / .fpo in
// shaders_final.big). Layout per docs/rendering/SHADER_RECOVERY.md section 1.2;
// control-flow / fetch bit positions follow the documented Xenos encoding
// (as described by Xenia's ucode.h, BSD-3), implemented independently here.
//
// RECOVERED (checked on all 392 objects by research): header words, the
// big-endian D3DX constant table, the shader descriptor's microcode offset and
// size. PARTIAL: definition (literal constant) table, program control word and
// interpolator words; kept raw.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

enum class XenosShaderStage : std::uint8_t { vertex, pixel };

// D3DXREGISTER_SET values.
enum class XenosRegisterSet : std::uint16_t { boolean = 0, int4 = 1, float4 = 2, sampler = 3 };

struct XenosConstant {
    std::string name;
    XenosRegisterSet set{};
    std::uint16_t index{}, count{};
    std::uint16_t type_class{}, type{}, rows{}, columns{}, elements{}; // D3DXSHADER_TYPEINFO
};

struct XenosLiteral {
    std::uint32_t first_register{}; // as stored (see SHADER_RECOVERY.md: >=256 may be the PS half)
    std::vector<float> values;      // dword_count floats
};

enum class XenosFetchKind : std::uint8_t { vertex, texture, other };

struct XenosFetch {
    std::uint32_t slot{};           // instruction index in the microcode (3 dwords each)
    XenosFetchKind kind{};
    std::uint32_t opcode{};
    std::uint32_t fetch_constant{}; // texture: tf index; vertex: const_index * 3 + select
    std::uint32_t dst_register{};
    std::array<std::uint32_t, 3> words{}; // host-order dwords
};

struct XenosExec {
    std::uint32_t opcode{};        // 1..6 exec family
    std::uint32_t address{}, count{}, sequence{};
    bool ends{};                   // kExecEnd / kCondExecEnd / kCondExecPredEnd
};

struct XenosShader {
    XenosShaderStage stage{};
    std::string debug_path;        // full .updb path (untruncated name)
    std::string name;              // file stem of debug_path, e.g. "baseenvironment_defaultPS"
    std::uint32_t virtual_size{}, physical_size{};
    std::string ctab_target, ctab_creator;
    std::uint32_t ctab_version{};
    std::vector<XenosConstant> constants;
    std::vector<std::uint32_t> definition_words; // raw definition table (PARTIAL)
    std::vector<XenosLiteral> literals;
    std::vector<std::uint32_t> descriptor_words;  // raw; [0] ucode offset, [1] ucode bytes, [2] program control (PARTIAL)
    std::vector<std::uint32_t> microcode;         // host-order dwords
    std::vector<XenosExec> execs;
    std::vector<XenosFetch> fetches;

    const XenosConstant* constant(std::string_view name) const;
    // Vertex fetch placeholders (const 95, dword2 == 0) still need patching from the vertex declaration.
    bool has_placeholder_vertex_fetches() const;
};

// Throws std::runtime_error ("Xenos shader: ...") on malformed input.
XenosShader parse_xenos_shader(std::span<const std::uint8_t>);

} // namespace skate3::assets
