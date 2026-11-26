// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// HOST mod (local drop-in build, not retail): the street lamps' heads, found in the drawn world, for the Graphics Overhaul's Street
// Lamps (render/host_sky.hpp HostLamps, map.frag host_lamp_light). Retail Skate 3 is always day: no lamp is ever lit and nothing in
// the data marks one, so they are found by shape (research/modding/STREET_LAMPS.md):
//  - a downward-facing surface (its authored normal y < -0.7) of drawn, non-foliage, non-decal geometry;
//  - 3.5 .. 14 m above the ground under it (2.5 m let in the low entrance canopy of the Chan Center, user test) (collision ray) and no ceiling just above it (no front face within 3 m: lamps under a
//    tall canopy count, as University's under the glass building's roof; balconies, eaves and window heads do not);
//  - free-standing: at most two of eight horizontal rays meet a front face within 1.5 m (a lamp head on a pole or arm, not a window
//    sill, cornice or wall lamp, where a wall blocks three or more). The sky and side rays are one-sided: many heads are in the
//    collision themselves, and a ray leaving one from inside meets only its back faces;
//  - with anything solid within 1.5 m above (two-sided), eight two-sided rays half way up must close within 2.5 m on all but two
//    sides: inside a lamp head's own collision box they do, under / inside a roof or canopy slab most stay open;
//  - grouped with such surfaces within 0.6 m; a group is a head when its area is 0.003 .. 0.8 m^2 and it spans 0.2 .. 2.2 m (lone
//    triangles were rock, roof and pergola pieces, single flat strips (span 0.11 .. 0.17) the PCU banner light bars; up to 2.2 m and
//    0.8 m^2 takes in the cobra heads with their arms, whose light sits under the group's highest part, the head; a few simpler lamp models whose head is one triangle, as
//    University's under the glass building's canopy at (239.5, -441.4), are missed: research/modding/STREET_LAMPS.md), and the same head (area within 3 %, span within 0.15 m) is
//    found at least four times in the map: street lamps repeat, overhangs do not.
// Heads within 0.5 m of each other are one light. A light sits 0.1 m under its head. University's four-headed lamps (heads 1.4 m
// long, 0.31 m^2 underside, 5.5 m up) are the reference; the other districts' lamps were not checked one by one.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <exception>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "skate3/assets/skate_map.hpp"
#include "skate3/collision.hpp"
#include "skate3/render/host_sky.hpp"

namespace skate3 {

struct HostLamp { float x{}, y{}, z{}; float area{}; float span{}; std::uint32_t material{}; }; // span: the head's largest extent (m)

// rejected: also the groups that are not heads (negative area; diagnostics, skate3_surfaces_tests --survey-lamps).
inline std::vector<HostLamp> find_host_lamps(const assets::SkateMap& map, const CollisionWorld& world, bool rejected = false) {
    const auto& v = map.geometry.vertices;
    const auto& ix = map.geometry.indices;
    struct Tri { float c[3]; float area; std::uint32_t material; };
    std::vector<Tri> tris;
    std::vector<char> drawn(map.materials.size() + 1, 0);
    for (std::size_t m = 0; m < map.materials.size(); ++m) {
        if (!map.materials[m].retail) continue;
        const std::string& sh = map.materials[m].retail->shader;
        const bool skip = sh.find("tree") != std::string::npos || sh.find("decal") != std::string::npos || sh.starts_with("water") ||
                          sh.starts_with("ocean") || sh.starts_with("sky") || sh.starts_with("proxy") || sh.starts_with("godray") ||
                          sh.find("transparent") != std::string::npos || sh.find("glass") != std::string::npos;
        drawn[m + 1] = skip ? 0 : 1;
    }
    // HOST speed (2026-11-26): each triangle's rays on several threads, in chunks whose finds are put together in triangle order
    // (the same list as one pass: 0.8 s of BerlinXL's load before)
    const std::size_t triangles = ix.size() / 3, grain = 16384, chunks = (triangles + grain - 1) / grain;
    std::vector<std::vector<Tri>> found(chunks);
    std::vector<std::exception_ptr> failed(chunks);
    std::atomic<std::size_t> next_chunk{0};
    const auto scan = [&] { for (std::size_t chunk; (chunk = next_chunk++) < chunks;) try {
    auto& hits = found[chunk];
    for (std::size_t t = chunk * grain * 3; t + 2 < ix.size() && t < (chunk + 1) * grain * 3; t += 3) {
        const auto& a = v[ix[t]];
        const auto& b = v[ix[t + 1]];
        const auto& c = v[ix[t + 2]];
        if (a.material == 0 || a.material >= drawn.size() || !drawn[a.material]) continue;
        if ((a.normal[1] + b.normal[1] + c.normal[1]) / 3.f > -0.7f) continue; // the authored normal decides the facing
        float e1[3], e2[3];
        for (int k = 0; k < 3; ++k) { e1[k] = b.position[k] - a.position[k]; e2[k] = c.position[k] - a.position[k]; }
        const float nx = e1[1] * e2[2] - e1[2] * e2[1], ny = e1[2] * e2[0] - e1[0] * e2[2], nz = e1[0] * e2[1] - e1[1] * e2[0];
        const float area = 0.5f * std::sqrt(nx * nx + ny * ny + nz * nz);
        if (area < 1e-7f || area > 0.6f) continue;
        const Tri tr{{(a.position[0] + b.position[0] + c.position[0]) / 3.f, (a.position[1] + b.position[1] + c.position[1]) / 3.f,
                      (a.position[2] + b.position[2] + c.position[2]) / 3.f}, area, a.material};
        const auto ground = world.debug_raycast({tr.c[0], tr.c[1] - 0.05f, tr.c[2]}, {0.f, -1.f, 0.f}, 40.f, false);
        if (!ground || tr.c[1] - ground->point.y < 3.5f || tr.c[1] - ground->point.y > 14.f) continue;
        // One-sided from here: the head is often in the collision itself, and a ray leaving it from inside meets only back faces.
        if (world.debug_raycast({tr.c[0], tr.c[1] + 0.05f, tr.c[2]}, {0.f, 1.f, 0.f}, 3.f, true)) continue;
        int blocked = 0;
        for (int k = 0; k < 8; ++k) {
            const float angle = static_cast<float>(k) * 0.785398163f;
            blocked += world.debug_raycast({tr.c[0], tr.c[1] + 0.05f, tr.c[2]}, {std::cos(angle), 0.f, std::sin(angle)}, 1.5f, true).has_value();
        }
        if (blocked > 2) continue; // the arm or pole it hangs from may block one side; a wall blocks three or more
        // Inside something solid just above (two-sided: its own collision box, or a roof / canopy slab whose top the one-sided ray
        // above passed through from below): look sideways from inside it. A lamp head's box closes within 2.5 m all round; a slab
        // is open for metres on most sides (a canopy edge: user test).
        if (const auto lid = world.debug_raycast({tr.c[0], tr.c[1] + 0.05f, tr.c[2]}, {0.f, 1.f, 0.f}, 1.5f, false)) {
            const float mid = 0.5f * (tr.c[1] + lid->point.y);
            int open = 0;
            for (int k = 0; k < 8; ++k) {
                const float angle = static_cast<float>(k) * 0.785398163f;
                open += !world.debug_raycast({tr.c[0], mid, tr.c[2]}, {std::cos(angle), 0.f, std::sin(angle)}, 2.5f, false).has_value();
            }
            if (open >= 3) continue;
        }
        hits.push_back(tr);
    }
    } catch (...) { failed[chunk] = std::current_exception(); } };
    {
        std::vector<std::thread> pool;
        const auto threads = std::min<std::size_t>(std::clamp(std::thread::hardware_concurrency(), 1u, 16u), chunks);
        for (std::size_t k = 1; k < threads; ++k) pool.emplace_back(scan);
        scan();
        for (auto& th : pool) th.join();
    }
    for (const auto& e : failed) if (e) std::rethrow_exception(e);
    for (auto& f : found) tris.insert(tris.end(), f.begin(), f.end());
    // group within 0.6 m (a 0.6 m grid: neighbours are in the 27 cells around)
    const auto cell = [](float x) { return static_cast<std::int64_t>(std::floor(x / 0.6f)); };
    const auto key = [](std::int64_t x, std::int64_t y, std::int64_t z) {
        return static_cast<std::uint64_t>((x & 0x1FFFFF) | ((y & 0x1FFFFF) << 21) | ((z & 0x1FFFFF) << 42));
    };
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> grid;
    for (std::size_t i = 0; i < tris.size(); ++i) grid[key(cell(tris[i].c[0]), cell(tris[i].c[1]), cell(tris[i].c[2]))].push_back(i);
    std::vector<int> group(tris.size(), -1);
    std::vector<HostLamp> heads;
    for (std::size_t i = 0; i < tris.size(); ++i) {
        if (group[i] >= 0) continue;
        const int g = static_cast<int>(heads.size());
        double area = 0, x = 0, y = 0, z = 0;
        float lo[3]{1e9f, 1e9f, 1e9f}, hi[3]{-1e9f, -1e9f, -1e9f};
        std::vector<std::size_t> stack{i}, members;
        group[i] = g;
        while (!stack.empty()) {
            const std::size_t k = stack.back();
            stack.pop_back();
            members.push_back(k);
            const Tri& t = tris[k];
            area += t.area; x += t.c[0] * t.area; y += t.c[1] * t.area; z += t.c[2] * t.area;
            for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], t.c[a]); hi[a] = std::max(hi[a], t.c[a]); }
            const auto cx = cell(t.c[0]), cy = cell(t.c[1]), cz = cell(t.c[2]);
            for (std::int64_t dx = -1; dx <= 1; ++dx)
                for (std::int64_t dy = -1; dy <= 1; ++dy)
                    for (std::int64_t dz = -1; dz <= 1; ++dz) {
                        const auto it = grid.find(key(cx + dx, cy + dy, cz + dz));
                        if (it == grid.end()) continue;
                        for (const std::size_t j : it->second) {
                            if (group[j] >= 0) continue;
                            const float ex = tris[j].c[0] - t.c[0], ey = tris[j].c[1] - t.c[1], ez = tris[j].c[2] - t.c[2];
                            if (ex * ex + ey * ey + ez * ez < 0.36f) { group[j] = g; stack.push_back(j); }
                        }
                    }
        }
        HostLamp h{static_cast<float>(x / area), static_cast<float>(y / area) - 0.1f, static_cast<float>(z / area), static_cast<float>(area),
                   std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]}), tris[i].material};
        if (h.span > 1.f) { // a long underside (a cobra head with its arm): the light sits under its highest part, the head at the tip
            double top_area = 0, tx = 0, ty = 0, tz = 0;
            for (const std::size_t k : members)
                if (tris[k].c[1] >= hi[1] - 0.25f) { top_area += tris[k].area; tx += tris[k].c[0] * tris[k].area; ty += tris[k].c[1] * tris[k].area; tz += tris[k].c[2] * tris[k].area; }
            if (top_area > 0) { h.x = static_cast<float>(tx / top_area); h.y = static_cast<float>(ty / top_area) - 0.1f; h.z = static_cast<float>(tz / top_area); }
        }
        if (area < 0.003 || area > 0.8 || h.span < 0.2f || h.span > 2.2f) h.area = -h.area - 1e-6f; // not a head
        heads.push_back(h);
    }
    // repeats: heads of the same shape (area within 3 %, span within 0.15 m), sorted by area so each looks only at its neighbours
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < heads.size(); ++i) if (heads[i].area > 0.f) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return heads[a].area < heads[b].area; });
    std::vector<int> repeats(heads.size(), 0);
    for (std::size_t k = 0; k < order.size(); ++k) {
        const HostLamp& h = heads[order[k]];
        for (std::size_t j = k + 1; j < order.size() && heads[order[j]].area <= h.area * 1.03f; ++j)
            if (std::fabs(heads[order[j]].span - h.span) <= 0.15f) { ++repeats[order[k]]; ++repeats[order[j]]; }
    }
    for (const std::size_t i : order) if (repeats[i] + 1 < 4) heads[i].area = -heads[i].area; // a one-off shape: not a lamp
    std::vector<HostLamp> lamps;
    for (const auto& h : heads) {
        if (h.area < 0.f) { if (rejected) lamps.push_back(h); continue; }
        const bool close = std::any_of(lamps.begin(), lamps.end(), [&](const HostLamp& l) {
            return (l.x - h.x) * (l.x - h.x) + (l.y - h.y) * (l.y - h.y) + (l.z - h.z) * (l.z - h.z) < 0.25f;
        });
        if (!close) lamps.push_back(h);
    }
    return lamps;
}

// The lamps as lights (render::group_lamp_heads): one per lamp, xyz its heads' centre, w its head count.
inline std::vector<std::array<float, 4>> group_host_lamps(const std::vector<HostLamp>& heads) {
    std::vector<std::array<float, 3>> points;
    for (const auto& h : heads) points.push_back({h.x, h.y, h.z});
    return render::group_lamp_heads(points);
}

} // namespace skate3
