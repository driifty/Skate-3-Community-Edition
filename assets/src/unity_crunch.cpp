// SPDX-License-Identifier: GPL-3.0-only
// HOST (Community Edition): Unity's "Crunched" textures (Skater XL maps, research/SKATERXL_MAPS.md) back to DXT blocks with
// Unity's own crunch transcoder (third_party/crunch, zlib licence), at load. unity_bundle.hpp crunch_unpack.
#include "skate3/assets/unity_bundle.hpp"
#ifdef _MSC_VER
#pragma warning(push, 0)
#pragma warning(disable : 4005 4100 4127 4189 4244 4245 4267 4456 4457 4458 4701 4702 4706 4996)
#endif
#include "crn_decomp.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include <algorithm>

namespace skate3::assets::unity {

std::optional<CrunchTexture> crunch_unpack(std::span<const std::uint8_t> crn) {
    if (crn.empty() || crn.size() > 0xFFFFFFFFu) return std::nullopt;
    const auto size = static_cast<crnd::uint32>(crn.size());
    crnd::crn_texture_info info;
    info.m_struct_size = sizeof(info);
    if (!crnd::crnd_get_texture_info(crn.data(), size, &info) || info.m_faces != 1 || !info.m_width || !info.m_height) return std::nullopt;
    CrunchTexture out;
    switch (info.m_format) {
    case cCRNFmtDXT1: out.format = CrunchTexture::Format::bc1; break;
    case cCRNFmtDXT5: out.format = CrunchTexture::Format::bc3; break;
    case cCRNFmtDXT5A: out.format = CrunchTexture::Format::bc4; break;
    case cCRNFmtDXN_XY: out.format = CrunchTexture::Format::bc5; break;
    default: return std::nullopt;
    }
    const std::uint32_t block_bytes = crnd::crnd_get_bytes_per_dxt_block(info.m_format);
    crnd::crnd_unpack_context context = crnd::crnd_unpack_begin(crn.data(), size);
    if (!context) return std::nullopt;
    for (std::uint32_t level = 0; level < info.m_levels; ++level) {
        CrunchTexture::Level l;
        l.width = std::max(1u, info.m_width >> level);
        l.height = std::max(1u, info.m_height >> level);
        const std::uint32_t blocks_x = std::max(1u, (l.width + 3) / 4), blocks_y = std::max(1u, (l.height + 3) / 4);
        const std::uint32_t pitch = blocks_x * block_bytes;
        l.blocks.resize(std::size_t{pitch} * blocks_y);
        void* faces[1] = {l.blocks.data()};
        if (!crnd::crnd_unpack_level(context, faces, static_cast<crnd::uint32>(l.blocks.size()), pitch, level)) {
            crnd::crnd_unpack_end(context);
            return std::nullopt;
        }
        out.levels.push_back(std::move(l));
    }
    crnd::crnd_unpack_end(context);
    return out;
}

} // namespace skate3::assets::unity
