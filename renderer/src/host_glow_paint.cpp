#include "skate3/render/host_glow_paint.hpp"
#include "skate3/assets/xenos_texture.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

namespace skate3::render {
namespace {
std::atomic<std::shared_ptr<const GlowPaintLayers>> glow_layers;
std::atomic<bool> sign_glow_enabled{false};

bool ray_box(const Ray& ray, Vec3 low, Vec3 high, float limit) {
    float near = 0.f;
    const std::array origin{ray.origin.x, ray.origin.y, ray.origin.z};
    const std::array direction{ray.direction.x, ray.direction.y, ray.direction.z};
    const std::array lower{low.x, low.y, low.z}, upper{high.x, high.y, high.z};
    for (std::size_t i = 0; i < origin.size(); ++i) {
        if (std::abs(direction[i]) < 1e-8f) {
            if (origin[i] < lower[i] || origin[i] > upper[i]) return false;
            continue;
        }
        const float a = (lower[i] - origin[i]) / direction[i];
        const float b = (upper[i] - origin[i]) / direction[i];
        near = std::max(near, std::min(a,b));
        limit = std::min(limit, std::max(a,b));
        if (limit < near) return false;
    }
    return true;
}

std::vector<std::uint8_t> upscale_axis(std::span<const std::uint8_t> pixels, int width, int height, int scale, bool horizontal) {
    const int out_w = horizontal ? width*scale : width;
    const int out_h = horizontal ? height : height*scale;
    std::vector<std::uint8_t> output(static_cast<std::size_t>(out_w)*out_h*4);
    for (int y = 0; y < out_h; ++y) for (int x = 0; x < out_w; ++x) {
        const float point = (static_cast<float>(horizontal ? x : y)+.5f)/scale-.5f;
        const auto base = static_cast<int>(std::floor(point));
        const float t = point-base;
        const auto texel = [&](int delta) {
            const int sx = horizontal ? std::clamp(base+delta,0,width-1) : x;
            const int sy = horizontal ? y : std::clamp(base+delta,0,height-1);
            return pixels.data()+4*(static_cast<std::size_t>(sy)*width+sx);
        };
        const auto* a = texel(-1);
        const auto* b = texel(0);
        const auto* c = texel(1);
        const auto* d = texel(2);
        const auto offset = 4*(static_cast<std::size_t>(y)*out_w+x);
        for (std::size_t k = 0; k < 4; ++k) {
            // Cubic reconstruction with a local clamp to avoid bright ringing on dark borders.
            const float p = b[k]+.5f*t*((c[k]-a[k])+t*((2.f*a[k]-5.f*b[k]+4.f*c[k]-d[k])+
                t*(3.f*(b[k]-c[k])+d[k]-a[k])));
            output[offset+k] = static_cast<std::uint8_t>(std::lround(std::clamp(p,float(std::min(b[k],c[k])),float(std::max(b[k],c[k])))));
        }
    }
    return output;
}
}

void publish_glow_paint(const GlowPaintLayers& layers) {
    glow_layers.store(layers.empty() ? nullptr : std::make_shared<const GlowPaintLayers>(layers));
}
std::shared_ptr<const GlowPaintLayers> glow_paint_layers() { return glow_layers.load(); }

void set_automatic_sign_glow_enabled(bool enabled) { sign_glow_enabled.store(enabled); }
bool automatic_sign_glow_enabled() { return sign_glow_enabled.load(); }

std::shared_ptr<const GlowMask> refine_sign_texture(assets::SkateTexture& texture, const assets::GpuTexture* detail, float glow) {
    glow = std::clamp(glow,0.f,1.f);
    const auto* original = detail ? detail : texture.original.get();
    if (original && (original->faces != 1 || original->levels.empty())) return {};
    const auto w = original ? original->levels.front().width : texture.width;
    const auto h = original ? original->levels.front().height : texture.height;
    if (!w || !h || w > 1024 || h > 1024) return {};
    auto source = original ? assets::decode_texture_level(*original,0) : texture.rgba;
    if (source.size() != static_cast<std::size_t>(w)*h*4) return {};
    const auto longest = std::max(w,h);
    const int scale = longest <= 128 ? 4 : longest <= 512 ? 2 : 1;
    if (scale > 1)
        source = upscale_axis(upscale_axis(source,static_cast<int>(w),static_cast<int>(h),scale,true),
                              static_cast<int>(w)*scale,static_cast<int>(h),scale,false);
    texture.width = w*scale;
    texture.height = h*scale;
    texture.original.reset();
    texture.rgba = std::move(source);
    auto mask = std::make_shared<GlowMask>();
    // A wide luminous background needs less bloom than a thin neon stroke to keep its lettering legible.
    constexpr std::size_t stride = glow_mask_size+1;
    std::vector<float> occupancy(stride*stride);
    const auto texel = [&](std::uint32_t x, std::uint32_t y) {
        const auto row = (y*2+1)*texture.height/(2*glow_mask_size);
        const auto col = (x*2+1)*texture.width/(2*glow_mask_size);
        return texture.rgba.data()+4*(static_cast<std::size_t>(row)*texture.width+col);
    };
    for (std::uint32_t y = 0; y < glow_mask_size; ++y) {
        float row = 0.f;
        for (std::uint32_t x = 0; x < glow_mask_size; ++x) {
            const auto* p = texel(x,y);
            const float peak = std::max({p[0],p[1],p[2]});
            row += std::clamp((peak-28.f)/90.f,0.f,1.f)*p[3]/255.f;
            occupancy[(y+1)*stride+x+1] = occupancy[y*stride+x+1]+row;
        }
    }
    for (std::uint32_t y = 0; y < glow_mask_size; ++y) for (std::uint32_t x = 0; x < glow_mask_size; ++x) {
        const auto* pixel = texel(x,y);
        const auto peak = std::max({pixel[0],pixel[1],pixel[2]});
        const float edge = std::clamp((float(peak)-22.f)/96.f,0.f,1.f);
        if (edge == 0.f || pixel[3] == 0) continue;
        constexpr int radius = 10;
        float filled = 0.f;
        // Include adjacent windows so a dense lightbox keeps its limit up to the edge,
        // where the window centred on the edge also sees the dark backing.
        for (int dy : {-radius,0,radius}) for (int dx : {-radius,0,radius}) {
            const int cx = std::clamp(int(x)+dx,0,glow_mask_size-1);
            const int cy = std::clamp(int(y)+dy,0,glow_mask_size-1);
            const auto left = std::max(cx-radius,0), right = std::min(cx+radius+1,glow_mask_size);
            const auto top = std::max(cy-radius,0), bottom = std::min(cy+radius+1,glow_mask_size);
            const float average = (occupancy[bottom*stride+right] - occupancy[bottom*stride+left] -
                                   occupancy[top*stride+right] + occupancy[top*stride+left]) / ((right-left)*(bottom-top));
            filled = std::max(filled,average);
        }
        const auto smooth = [](float t) { t = std::clamp(t,0.f,1.f); return t*t*(3.f-2.f*t); };
        const float neutral = float(std::min({pixel[0],pixel[1],pixel[2]}))/peak;
        // Neutral stripes can cover half a panel and still wash out its coloured lettering.
        const float striped_fill = smooth((neutral-.62f)/.30f)*smooth((filled-.23f)/.38f);
        const float area_fill = std::max(smooth((filled-.58f)/.30f),striped_fill);
        const auto intensity = static_cast<std::uint32_t>(std::lround(glow*(1.f-.66f*area_fill)*edge*edge*(3.f-2.f*edge)*pixel[3]));
        if (!intensity) continue;
        const float chroma = std::lerp(255.f/peak,1.f,area_fill);
        const auto channel = [&](int i) { return static_cast<std::uint32_t>(std::lround(pixel[i]*chroma)); };
        (*mask)[static_cast<std::size_t>(y)*glow_mask_size+x] =
            channel(0) | (channel(1)<<8) | (channel(2)<<16) | (intensity<<24);
    }
    return mask;
}

std::vector<SignGlowLight> sign_glow_lights(const assets::SkateMap& map, const GlowPaintLayers& layers) {
    if (layers.empty()) return {};
    std::vector<const GlowMask*> masks(map.materials.size()+1,nullptr);
    for (std::size_t k = 0; k < map.materials.size(); ++k) {
        const auto slot = map.materials[k].textures[0];
        if (!slot || slot > map.textures.size()) continue;
        if (const auto found = layers.find(map.textures[slot-1].name); found != layers.end())
            masks[k+1] = found->second.get();
    }
    struct Patch { Vec3 position, normal, energy; float area; std::uint32_t material; };
    std::vector<Patch> patches;
    const auto point = [](const assets::SkateVertex& v) { return Vec3{v.position[0],v.position[1],v.position[2]}; };
    for (std::size_t i = 0; i+2 < map.geometry.indices.size(); i += 3) {
        const auto& a = map.geometry.vertices[map.geometry.indices[i]];
        if (a.material >= masks.size() || !masks[a.material]) continue;
        const auto& b = map.geometry.vertices[map.geometry.indices[i+1]];
        const auto& c = map.geometry.vertices[map.geometry.indices[i+2]];
        const Vec3 face = cross(point(b)-point(a),point(c)-point(a));
        const float area = length(face)*.5f;
        if (area < .005f) continue;
        const Vec3 centre = (point(a)+point(b)+point(c))*(1.f/3.f);
        const Vec3 normal = face*(.5f/area);
        Vec3 energy{};
        const auto tile = [](float value) {
            return std::isfinite(value) ? std::min(static_cast<std::uint32_t>((value-std::floor(value))*glow_mask_size),
                                                   static_cast<std::uint32_t>(glow_mask_size-1)) : 0u;
        };
        constexpr int grid = 5;
        for (int row = 0; row < grid; ++row) for (int col = 0; col+row < grid; ++col) {
            const float u = (col+1.f/3.f)/grid, v = (row+1.f/3.f)/grid;
            const auto x = tile(a.uv[0]*(1.f-u-v)+b.uv[0]*u+c.uv[0]*v);
            const auto y = tile(a.uv[1]*(1.f-u-v)+b.uv[1]*u+c.uv[1]*v);
            const auto pixel = (*masks[a.material])[y*glow_mask_size+x];
            const Vec3 ink{float(pixel&255u)/255.f,float((pixel>>8)&255u)/255.f,float((pixel>>16)&255u)/255.f};
            energy = energy + Vec3{ink.x*ink.x,ink.y*ink.y,ink.z*ink.z}*(float(pixel>>24)/255.f);
        }
        energy = energy*(area/(grid*(grid+1)*.5f));
        if (std::max({energy.x,energy.y,energy.z}) < .001f) continue;
        auto found = std::find_if(patches.begin(),patches.end(),[&](const Patch& patch) {
            const Vec3 offset = patch.position*(1.f/patch.area)-centre;
            return patch.material == a.material && dot(patch.normal,normal) > .88f && dot(offset,offset) < 9.f;
        });
        if (found == patches.end()) patches.push_back({centre*area,normal,energy,area,a.material});
        else {
            found->position = found->position + centre*area;
            found->energy = found->energy + energy;
            found->area += area;
        }
    }
    std::vector<SignGlowLight> lights;
    lights.reserve(patches.size());
    for (const auto& patch : patches) {
        const float reach = std::clamp(3.f+std::sqrt(patch.area)*1.6f,4.f,9.f);
        const Vec3 radiance = patch.energy*(2.6f*std::min(1.f,3.5f/patch.area));
        lights.push_back({patch.position*(1.f/patch.area),patch.normal,radiance,reach});
    }
    return lights;
}

bool paint_glow(GlowMask& mask, std::array<float,2> uv, float radius, float strength, bool erase,
                bool clamp_uv, std::uint32_t colour) {
    if (!std::isfinite(uv[0]) || !std::isfinite(uv[1])) return false;
    for (float& v : uv) v = clamp_uv ? std::clamp(v,0.f,1.f) : v - std::floor(v);
    radius = std::clamp(radius, 1.f, 128.f);
    strength = std::clamp(strength, 0.f, 1.f);
    const float cx = uv[0] * glow_mask_size - .5f, cy = uv[1] * glow_mask_size - .5f;
    const auto coord = [=](int p) { return clamp_uv ? std::clamp(p,0,glow_mask_size-1) : (p+glow_mask_size)%glow_mask_size; };
    bool changed = false;
    for (int y = static_cast<int>(std::ceil(cy-radius)); y <= static_cast<int>(std::floor(cy+radius)); ++y) {
        for (int x = static_cast<int>(std::ceil(cx-radius)); x <= static_cast<int>(std::floor(cx+radius)); ++x) {
            const float dx = (x-cx)/radius, dy = (y-cy)/radius;
            const float edge = std::clamp((1.f - std::sqrt(dx*dx+dy*dy)) * 2.5f, 0.f, 1.f);
            if (edge == 0.f) continue;
            const auto value = static_cast<std::uint32_t>(std::lround(strength*edge*edge*(3.f-2.f*edge)*255.f));
            if (value == 0) continue;
            auto& point = mask[static_cast<std::size_t>(coord(y))*glow_mask_size + coord(x)];
            const auto previous = point >> 24;
            const auto old_colour = point & 0x00ffffffu;
            const auto ink = colour & 0x00ffffffu;
            const auto opacity = erase ? std::min(previous,255u-value) : std::max(previous,value);
            auto pigment = erase ? old_colour : ink;
            if (!erase && previous && old_colour != ink && value < 240u) {
                pigment = 0;
                for (unsigned shift = 0; shift < 24; shift += 8) {
                    const auto src = (ink >> shift) & 255u;
                    const auto dst = (old_colour >> shift) & 255u;
                    pigment |= ((src*value + dst*(255u-value) + 127u)/255u) << shift;
                }
            }
            const auto next = opacity ? (opacity << 24) | pigment : 0u;
            changed |= point != next;
            point = next;
        }
    }
    return changed;
}

void GlowPaintPicker::reset(const VisualMapData& data, std::span<const assets::SkateTexture> world_textures) {
    vertices_.clear(); faces_.clear(); blocks_.clear(); names_.clear();
    if (world_textures.empty()) return;
    names_.reserve(world_textures.size());
    for (const auto& texture : world_textures) names_.push_back(texture.name);
    const auto opaque = std::span(data.opaque_indices).first(std::min<std::size_t>(data.map_opaque_count,data.opaque_indices.size()));
    const auto blend = std::span(data.blend_indices).first(std::min<std::size_t>(data.map_blend_count,data.blend_indices.size()));
    // Preserve even the untextured world faces so the brush cannot pass through an occluding wall.
    unsigned highest = 0;
    const auto add_faces = [&](std::span<const std::uint32_t> list) {
        for (std::size_t i = 0; i+2 < list.size(); i+=3) {
            const std::array ids{list[i],list[i+1],list[i+2]};
            if (*std::max_element(ids.begin(), ids.end()) >= data.vertices.size()) continue;
            const auto material = data.vertices[ids[0]].material;
            if (!material || material >= data.materials.size()) continue;
            const auto& m = data.materials[material];
            using namespace visual_material_flags;
            if (m.family == 40 || (m.flags & (128u|skate2_sky))) continue;
            const bool decal = (m.flags & decal_shader) && m.decal;
            const auto slot = decal ? m.decal : m.albedo;
            faces_.push_back({ids, slot <= names_.size() ? slot : 0u, decal, (m.flags & culls_back) != 0,
                              decal && (m.flags & decal_clamp)});
            highest = std::max(highest, *std::max_element(ids.begin(), ids.end()));
        }
    };
    faces_.reserve((opaque.size()+blend.size())/3);
    add_faces(opaque);
    add_faces(blend);
    if (faces_.empty()) return;
    vertices_.reserve(static_cast<std::size_t>(highest)+1);
    for (const auto& vertex : std::span(data.vertices).first(static_cast<std::size_t>(highest)+1))
        vertices_.push_back({{vertex.position[0],vertex.position[1],vertex.position[2]},
                             {vertex.uv[0],vertex.uv[1]}, {vertex.decal_uv[0],vertex.decal_uv[1]}});
    constexpr std::size_t block_size = 128;
    for (std::size_t first = 0; first < faces_.size(); first += block_size) {
        const auto end = std::min(first+block_size,faces_.size());
        const auto edge = vertices_[faces_[first].vertices[0]].position;
        Block block{edge,edge,first,end};
        for (std::size_t i = first; i < end; ++i) for (auto index : faces_[i].vertices) {
            const auto p = vertices_[index].position;
            block.min = {std::min(block.min.x,p.x),std::min(block.min.y,p.y),std::min(block.min.z,p.z)};
            block.max = {std::max(block.max.x,p.x),std::max(block.max.y,p.y),std::max(block.max.z,p.z)};
        }
        blocks_.push_back(block);
    }
}

std::optional<GlowPaintHit> GlowPaintPicker::pick(const Ray& ray) const {
    const Face* best = nullptr;
    float distance = 300.f, u = 0.f, v = 0.f;
    for (const auto& block : blocks_) {
        if (!ray_box(ray,block.min,block.max,distance+.006f)) continue;
        for (std::size_t i = block.first; i < block.end; ++i) {
            const auto& face = faces_[i];
            const auto origin = vertices_[face.vertices[0]].position;
            const auto a = vertices_[face.vertices[1]].position-origin;
            const auto b = vertices_[face.vertices[2]].position-origin;
            const auto h = cross(ray.direction,b);
            const float det = dot(a,h);
            if (face.cull ? det <= 1e-7f : std::abs(det) <= 1e-7f) continue;
            const auto offset = ray.origin-origin;
            const float s = dot(offset,h)/det;
            if (s < 0.f || s > 1.f) continue;
            const auto cross_offset = cross(offset,a);
            const float t = dot(ray.direction,cross_offset)/det;
            if (t < 0.f || s+t > 1.f) continue;
            const float at = dot(b,cross_offset)/det;
            const bool front_decal = best && face.decal && !best->decal && std::abs(at-distance) <= .006f;
            if (at <= .001f || (at >= distance && !front_decal)) continue;
            best = &face;
            distance = at; u = s; v = t;
        }
    }
    if (!best || !best->texture || names_[best->texture-1].empty()) return {};
    const auto coords = [&](unsigned i) -> const std::array<float,2>& {
        const auto& point = vertices_[best->vertices[i]];
        return best->decal ? point.decal_uv : point.uv;
    };
    const auto& a = coords(0); const auto& b = coords(1); const auto& c = coords(2);
    return GlowPaintHit{names_[best->texture-1], {a[0]*(1.f-u-v)+b[0]*u+c[0]*v, a[1]*(1.f-u-v)+b[1]*u+c[1]*v}, best->clamp};
}
} // namespace skate3::render
