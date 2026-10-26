#include "skate3/assets/skater_model.hpp"
#include <fstream>
#include <limits>
#include <stdexcept>
#include <cmath>

namespace skate3::assets {
namespace {
class Reader {
public:
    explicit Reader(const std::filesystem::path& path) : in_(path, std::ios::binary) {
        if (!in_) throw std::runtime_error("skater bundle: cannot open " + path.string());
        in_.seekg(0, std::ios::end);
        const auto end = in_.tellg();
        if (end < 0) throw std::runtime_error("skater bundle: cannot determine file size");
        remaining_ = static_cast<std::uint64_t>(end);
        in_.seekg(0, std::ios::beg);
    }
    void bytes(void* dst, std::size_t n) {
        if (n > remaining_) throw std::runtime_error("skater bundle: truncated input");
        in_.read(static_cast<char*>(dst), static_cast<std::streamsize>(n));
        if (!in_) throw std::runtime_error("skater bundle: read failed");
        remaining_ -= n;
    }
    template <class T> T scalar() {
        T v{};
        bytes(&v, sizeof v);
        return v;
    }
    std::string string() {
        const auto n = scalar<std::uint16_t>();
        std::string s(n, '\0');
        bytes(s.data(), s.size());
        return s;
    }
    std::uint64_t remaining() const { return remaining_; }
private:
    std::ifstream in_;
    std::uint64_t remaining_{};
};

template <class T> void limit_count(std::uint32_t count, std::uint64_t max_bytes, const char* label) {
    if (count > max_bytes / sizeof(T)) throw std::runtime_error(std::string("skater bundle: invalid ") + label + " count");
}
} // namespace

SkaterModel load_skater_model(const std::filesystem::path& path) {
    Reader r(path);
    char magic[8]{};
    r.bytes(magic, sizeof magic);
    const bool rig = std::string_view(magic, sizeof magic) == "S3SKTR03";
    const bool rigid = rig || std::string_view(magic, sizeof magic) == "S3SKTR02";
    if (!rigid && std::string_view(magic, sizeof magic) != "S3SKTR01") throw std::runtime_error("skater bundle: bad magic/version");
    const auto vertex_count = r.scalar<std::uint32_t>();
    const auto index_count = r.scalar<std::uint32_t>();
    const auto material_count = r.scalar<std::uint32_t>();
    const auto texture_count = r.scalar<std::uint32_t>();
    limit_count<SkateVertex>(vertex_count, r.remaining(), "vertex");
    SkaterModel out;
    out.vertices.resize(vertex_count);
    for (auto& v : out.vertices) r.bytes(&v, sizeof v);
    limit_count<std::uint32_t>(index_count, r.remaining(), "index");
    out.indices.resize(index_count);
    for (auto& i : out.indices) i = r.scalar<std::uint32_t>();
    if (material_count > 65535u) throw std::runtime_error("skater bundle: too many materials");
    out.materials.reserve(material_count);
    for (std::uint32_t i = 0; i < material_count; ++i) {
        SkaterMaterial m;
        m.name = r.string();
        m.albedo = r.scalar<std::uint32_t>();
        m.alpha_mode = r.scalar<std::uint32_t>();
        m.alpha_cutoff = r.scalar<float>();
        out.materials.push_back(std::move(m));
    }
    if (texture_count > 65535u) throw std::runtime_error("skater bundle: too many textures");
    out.textures.reserve(texture_count);
    for (std::uint32_t i = 0; i < texture_count; ++i) {
        SkateTexture t;
        t.name = r.string();
        t.width = r.scalar<std::uint32_t>();
        t.height = r.scalar<std::uint32_t>();
        const auto byte_count = r.scalar<std::uint32_t>();
        const auto pixels = static_cast<std::uint64_t>(t.width) * t.height;
        if (!t.width || !t.height || pixels > std::numeric_limits<std::uint32_t>::max() / 4u ||
            pixels * 4u != byte_count || byte_count > r.remaining())
            throw std::runtime_error("skater bundle: invalid texture dimensions");
        t.rgba.resize(byte_count);
        r.bytes(t.rgba.data(), t.rgba.size());
        out.textures.push_back(std::move(t));
    }
    if (rigid) {
        out.rigid_bodies.resize(vertex_count);
        r.bytes(out.rigid_bodies.data(), out.rigid_bodies.size());
        for (auto body : out.rigid_bodies)
            if (body >= 7) throw std::runtime_error("skater bundle: rigid body outside board");
    }
    if (rig) {
        auto& data = out.board_rig.emplace();
        for (auto& matrix : data.bind) for (auto& v : matrix) {
            v = r.scalar<float>();
            if (!std::isfinite(v)) throw std::runtime_error("skater bundle: non-finite bind matrix");
        }
        for (auto& v : data.settings) {
            v = r.scalar<float>();
            if (!std::isfinite(v) || v < 0.f) throw std::runtime_error("skater bundle: invalid pose setting");
        }
    }
    if (r.remaining()) throw std::runtime_error("skater bundle: trailing data");
    for (const auto i : out.indices)
        if (i >= out.vertices.size()) throw std::runtime_error("skater bundle: index outside vertex array");
    for (const auto& v : out.vertices)
        if (!v.material || v.material > out.materials.size()) throw std::runtime_error("skater bundle: vertex material out of range");
    for (const auto& m : out.materials)
        if (m.albedo > out.textures.size() || m.alpha_mode > 2u) throw std::runtime_error("skater bundle: material reference out of range");
    return out;
}

} // namespace skate3::assets
