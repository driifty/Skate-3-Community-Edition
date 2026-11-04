#include "skate3/collision.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace skate3 {
namespace {
Vec3 subtract(Vec3 a, Vec3 b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
float dot(Vec3 a, Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
float axis(Vec3 v, std::size_t i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
Vec3 minimum(Vec3 a, Vec3 b) { return {std::min(a.x,b.x), std::min(a.y,b.y), std::min(a.z,b.z)}; }
Vec3 maximum(Vec3 a, Vec3 b) { return {std::max(a.x,b.x), std::max(a.y,b.y), std::max(a.z,b.z)}; }
bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
bool box_hit(Vec3 lo, Vec3 hi, Vec3 origin, Vec3 direction, float distance) {
    float near_distance = 0, far_distance = distance;
    for (std::size_t a = 0; a < 3; ++a) {
        const float d = axis(direction,a), o = axis(origin,a), low = axis(lo,a), high = axis(hi,a);
        if (d == 0) { if (o < low || o > high) return false; continue; }
        float first = (low-o)/d, last = (high-o)/d;
        if (first > last) std::swap(first,last);
        near_distance = std::max(near_distance,first); far_distance = std::min(far_distance,last);
        if (near_distance > far_distance) return false;
    }
    return true;
}
std::optional<RayHit> triangle_hit(const Triangle& triangle, std::uint32_t index, Vec3 origin, Vec3 direction, float distance, bool one_sided) {
    const auto edge1 = subtract(triangle.points[1],triangle.points[0]);
    const auto edge2 = subtract(triangle.points[2],triangle.points[0]);
    const auto p = cross(direction,edge2); const float determinant = dot(edge1,p);
    constexpr float epsilon = 1e-8f; // debug-query tolerance, not a retail contact constant
    if (one_sided && triangle.one_sided ? determinant <= epsilon : std::abs(determinant) <= epsilon) return {};
    const float inverse = 1.f/determinant;
    const auto relative = subtract(origin,triangle.points[0]);
    const float u = dot(relative,p)*inverse;
    if (u < 0 || u > 1) return {};
    const auto q = cross(relative,edge1); const float v = dot(direction,q)*inverse;
    if (v < 0 || u+v > 1) return {};
    const float t = dot(edge2,q)*inverse;
    if (t < 0 || t > distance) return {};
    const auto n = cross(edge1,edge2); const float length = std::sqrt(dot(n,n));
    if (!(length > 0)) return {};
    return RayHit{t, {origin.x+direction.x*t,origin.y+direction.y*t,origin.z+direction.z*t}, {n.x/length,n.y/length,n.z/length}, index};
}
}
std::vector<std::uint32_t> CollisionWorld::query_bounds(Vec3 low, Vec3 high) const {
    if(!finite(low)||!finite(high)||low.x>high.x||low.y>high.y||low.z>high.z)
        throw std::invalid_argument("Invalid broadphase bounds");
    std::vector<std::uint32_t> result,stack;
    if(!nodes_.empty())stack.push_back(0);
    while(!stack.empty()) {
        const auto index=stack.back();stack.pop_back();const auto& n=nodes_[index];
        if(n.bounds.minimum.x>high.x||n.bounds.minimum.y>high.y||n.bounds.minimum.z>high.z||
           low.x>n.bounds.maximum.x||low.y>n.bounds.maximum.y||low.z>n.bounds.maximum.z)continue;
        if(!n.count){stack.push_back(n.right);stack.push_back(n.left);}
        else for(unsigned i=0;i<n.count;++i)result.push_back(order_[n.first+i]);
    }
    for(std::size_t i=static_count_;i<asset_.triangles.size();++i){ // dynamic (object dropper) triangles: linear AABB test
        const auto& p=asset_.triangles[i].points;
        const Vec3 mn=minimum(minimum(p[0],p[1]),p[2]),mx=maximum(maximum(p[0],p[1]),p[2]);
        if(mn.x>high.x||mn.y>high.y||mn.z>high.z||low.x>mx.x||low.y>mx.y||low.z>mx.z)continue;
        result.push_back(static_cast<std::uint32_t>(i));
    }
    std::sort(result.begin(),result.end());return result;
}
CollisionWorld::CollisionWorld(CollisionAsset asset) : asset_(std::move(asset)) {
    if (asset_.triangles.size() > std::numeric_limits<std::uint32_t>::max()/2) throw std::runtime_error("Too many collision triangles");
    for (const auto& triangle : asset_.triangles) for (const auto point : triangle.points)
        if (!finite(point)) throw std::runtime_error("Nonfinite collision world");
    order_.resize(asset_.triangles.size()); std::iota(order_.begin(),order_.end(),0u);
    if (!order_.empty()) build(0,static_cast<std::uint32_t>(order_.size()));
    static_count_ = asset_.triangles.size();
}
void CollisionWorld::set_dynamic(std::vector<Triangle> triangles) {
    for (const auto& t : triangles) for (const auto point : t.points)
        if (!finite(point)) throw std::runtime_error("Nonfinite dynamic collision triangle");
    asset_.triangles.resize(static_count_);
    asset_.triangles.insert(asset_.triangles.end(), triangles.begin(), triangles.end());
}
std::uint32_t CollisionWorld::build(std::uint32_t begin, std::uint32_t end) {
    const float infinity = std::numeric_limits<float>::infinity();
    Bounds bounds{{infinity,infinity,infinity},{-infinity,-infinity,-infinity}};
    for (auto i = begin; i < end; ++i) for (auto point : asset_.triangles[order_[i]].points) {
        bounds.minimum = minimum(bounds.minimum,point); bounds.maximum = maximum(bounds.maximum,point);
    }
    const auto node_index = static_cast<std::uint32_t>(nodes_.size());
    nodes_.push_back({bounds,begin,end-begin,0,0});
    if (end-begin <= 8) return node_index;
    const auto extent = subtract(bounds.maximum,bounds.minimum);
    const std::size_t split_axis = extent.x >= extent.y && extent.x >= extent.z ? 0 : extent.y >= extent.z ? 1 : 2;
    const auto middle = begin+(end-begin)/2;
    auto centroid = [&](std::uint32_t i) {
        const auto& p = asset_.triangles[i].points;
        return (axis(p[0],split_axis)+axis(p[1],split_axis)+axis(p[2],split_axis))/3.f;
    };
    std::nth_element(order_.begin()+begin,order_.begin()+middle,order_.begin()+end,[&](auto a, auto b) {
        const auto ca = centroid(a), cb = centroid(b); return ca == cb ? a < b : ca < cb;
    });
    const auto left = build(begin,middle), right = build(middle,end);
    nodes_[node_index].left = left; nodes_[node_index].right = right; nodes_[node_index].count = 0;
    return node_index;
}
std::optional<RayHit> CollisionWorld::debug_raycast(Vec3 origin, Vec3 direction, float max_distance, bool respect_one_sided) const {
    if (!finite(origin) || !finite(direction) || !std::isfinite(max_distance) || max_distance < 0 || std::abs(dot(direction,direction)-1.f) > 1e-4f)
        throw std::runtime_error("Debug ray requires finite origin, unit direction, and nonnegative range");
    std::vector<std::uint32_t> stack; std::optional<RayHit> best;
    if (!nodes_.empty()) stack.push_back(0);
    float limit = max_distance;
    while (!stack.empty()) {
        const auto index = stack.back(); stack.pop_back(); const auto& node = nodes_[index];
        if (!box_hit(node.bounds.minimum,node.bounds.maximum,origin,direction,limit)) continue;
        if (node.count == 0) { stack.push_back(node.right); stack.push_back(node.left); continue; }
        for (std::uint32_t i = 0; i < node.count; ++i) {
            const auto tri = order_[node.first+i];
            auto hit = triangle_hit(asset_.triangles[tri],tri,origin,direction,limit,respect_one_sided);
            if (hit && (!best || hit->distance < best->distance || (hit->distance == best->distance && tri < best->triangle))) {
                best = hit; limit = hit->distance;
            }
        }
    }
    for (std::size_t i = static_count_; i < asset_.triangles.size(); ++i) { // dynamic (object dropper) triangles
        const auto tri = static_cast<std::uint32_t>(i);
        auto hit = triangle_hit(asset_.triangles[tri],tri,origin,direction,limit,respect_one_sided);
        if (hit && (!best || hit->distance < best->distance)) { best = hit; limit = hit->distance; }
    }
    return best;
}
}
