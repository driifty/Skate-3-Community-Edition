// TU3 grind leaves (skate-core); provenance and policy in grind_core.hpp.
#include "grind_core.hpp"
#include "skeleton_root.hpp"
#include "skate3/anim/input/native_math.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace skate3::viewer::reference::grind {
namespace math {

float dot3(const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V add(const V& a, const V& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
V sub(const V& a, const V& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
V scale(const V& a, float s) { return {a[0] * s, a[1] * s, a[2] * s, a[3] * s}; }
V madd(const V& a, float s, const V& b) {
    return {std::fma(a[0], s, b[0]), std::fma(a[1], s, b[1]), std::fma(a[2], s, b[2]), std::fma(a[3], s, b[3])};
}
V cross(const V& a, const V& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]), 0.f};
}
V cross4(const V& a, const V& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]),
            std::fma(-a[3], b[3], a[3] * b[3])};
}
float clamp_rs(float x, float lo, float hi) {
    if (x < lo) x = lo;
    if (x > hi) x = hi;
    return x;
}
float native_cos(float angle) {
    const float turns = std::nearbyint(angle * std::bit_cast<float>(0x3E22F983u));
    const float x = std::fma(-std::bit_cast<float>(0x40C90FDBu), turns, angle);
    const float x2 = x * x;
    const float x4 = x2 * x2;
    const float x6 = x4 * x2;
    const float x8 = x4 * x4;
    const float x10 = x6 * x4;
    const float x12 = x6 * x6;
    const float x14 = x8 * x6;
    const float x16 = x8 * x8;
    const float x18 = x10 * x8;
    const float x22 = x12 * x10;
    const float x20 = x10 * x10;
    float value = std::fma(-0.5f, x2, 1.f);
    const std::pair<float, std::uint32_t> terms[] = {{x4, 0x3d2aaaabu},  {x6, 0xbab60b61u},  {x8, 0x37d00d01u},
                                                     {x10, 0xb493f27eu}, {x12, 0x310f76c8u}, {x14, 0xad49cba5u},
                                                     {x16, 0x29573f9fu}, {x18, 0xa53413c3u}, {x20, 0x20f2a15du},
                                                     {x22, 0x9c8671cbu}};
    for (const auto& [power, coefficient] : terms) value = std::fma(std::bit_cast<float>(coefficient), power, value);
    return value;
}
float native_acos(float value) { return reference::native_acos(value); }
std::pair<float, float> native_sin_cos(float angle) { return reference::sin_cos(angle); }
float reciprocal(float value) {
    float r = anim::input::reciprocal_estimate(value);
    for (int i = 0; i < 2; ++i) {
        const float error = std::fma(-r, value, 1.f);
        r = std::fma(r, error, r);
    }
    return r;
}
float inverse_square_root(float value) {
    float r = anim::input::reciprocal_square_root_estimate(value);
    for (int i = 0; i < 2; ++i) {
        const float square = r * r;
        const float half = r * 0.5f;
        const float error = std::fma(-value, square, 1.f);
        r = std::fma(half, error, r);
    }
    return r;
}
float square_root(float value) {
    const float result = value * inverse_square_root(value);
    return value == 0.f ? 0.f : result;
}
float t_inverse_length(float square) {
    float v = anim::input::reciprocal_square_root_estimate(square);
    for (int i = 0; i < 2; ++i) v = std::fma(v * 0.5f, std::fma(-square, v * v, 1.f), v);
    return v;
}
float t_length(const V& a) {
    const float square = dot3(a, a);
    return square == 0.f ? 0.f : square * t_inverse_length(square);
}
V t_normalize(const V& a) {
    const float square = dot3(a, a);
    const float inverse = t_inverse_length(square);
    const float len = square == 0.f ? 0.f : square * inverse;
    return len > std::bit_cast<float>(0x358637bdu) ? scale(a, inverse) : V{};
}
float t_angle_between(const V& a, const V& b) {
    const float aa = dot3(a, a);
    const float bb = dot3(b, b);
    if (!(aa > std::bit_cast<float>(0x38d1b717u) && bb > std::bit_cast<float>(0x38d1b717u))) return 0.f;
    const auto unit = [](const V& v, float square) {
        const float r = anim::input::reciprocal_square_root_estimate(square);
        return scale(v, std::fma(r * 0.5f, std::fma(-square, r * r, 1.f), r));
    };
    return native_acos(std::fmin(std::fmax(dot3(unit(a, aa), unit(b, bb)), -1.f), 1.f));
}

} // namespace math

namespace {
using namespace math;
constexpr float fb(std::uint32_t w) { return std::bit_cast<float>(w); }
constexpr V kUpV{0.f, 1.f, 0.f, 0.f};
const float kStep = fb(0x3C888889u);
std::int32_t to_i32(float v) {
    if (std::isnan(v)) return 0;
    if (v >= 2147483648.f) return std::numeric_limits<std::int32_t>::max();
    if (v <= -2147483648.f) return std::numeric_limits<std::int32_t>::min();
    return static_cast<std::int32_t>(v);
}
V neg(const V& v) { return {-v[0], -v[1], -v[2], -v[3]}; }
} // namespace

// ================================================================ grind_contact.rs
std::optional<V> segment_triangle(const V& start, const V& end, const std::array<V, 3>& triangle) {
    const auto& [a, b, c] = triangle;
    const V ac = sub(c, a);
    const V ab = sub(b, a);
    const V direction = sub(end, start);
    const V normal = cross(ab, ac);
    const float denominator = -dot3(direction, normal);
    if (denominator == 0.f) return std::nullopt;
    const V from = sub(start, a);
    const float inverse = 1.f / denominator;
    const float t = inverse * dot3(from, normal);
    if (t < 0.f || t > 1.f) return std::nullopt;
    const V side = cross(from, direction);
    const float u = inverse * dot3(ac, side);
    const float v = (1.f / -denominator) * dot3(ab, side);
    if (u + v > 1.f || u < 0.f || v < 0.f) return std::nullopt;
    return V{std::fma(direction[0], t, start[0]), std::fma(direction[1], t, start[1]), std::fma(direction[2], t, start[2]),
             std::fma(direction[3], t, start[3])};
}

std::optional<TruckContact> deck_contact(const Frame4& board, std::uint32_t flags_2484, float above, float below,
                                         float deck_center_to_truck, const std::vector<Primitive>& primitives) {
    if (flags_2484 & 0x00200000u) return std::nullopt;
    const V centre = add(board[3], scale(board[1], above));
    const V along = scale(board[2], deck_center_to_truck);
    const V down = scale(board[1], -(above + below));
    const V a = add(centre, along);
    const V b = sub(centre, along);
    const V c = add(a, down);
    const V d = add(b, down);
    std::optional<TruckContact> best;
    float distance = 1000000.f;
    for (std::size_t primitive = 0; primitive < primitives.size(); ++primitive) {
        const auto& edge = primitives[primitive];
        const auto first = segment_triangle(edge.start, edge.end, {a, b, c});
        const auto second = segment_triangle(edge.start, edge.end, {d, b, c});
        if (const auto position = first ? first : second) {
            const V delta = sub(*position, board[3]);
            const float square = dot3(delta, delta);
            if (square < distance) {
                distance = square;
                best = TruckContact{*position, primitive};
            }
        }
    }
    return best;
}

std::optional<FiftyFiftyCandidate> boardslide_candidate(const Frame4& board, const TruckContact& contact, const Primitive& edge,
                                                        const V& velocity, std::uint32_t category, std::int32_t manager_frames,
                                                        std::uint32_t flags_2476, float deck_center_to_truck,
                                                        float truck_to_wheel, const Admission& admission) {
    if (flags_2476 & 0x40000000u) return std::nullopt;
    const V delta = sub(edge.end, edge.start);
    const V direction = scale(delta, reciprocal(square_root(dot3(delta, delta))));
    if (dot3(upright_normal(direction), board[1]) <= 0.65f) return std::nullopt;
    if (!admission.test(400, direction, false).allowed) return std::nullopt;
    const float depth = dot3(sub(board[3], contact.position), board[1]);
    const V projected = scale(board[1], depth);
    if (dot3(projected, projected) >= fb(0x3b6bedfau)) return std::nullopt;
    if (category == 100 && std::fabs(dot3(velocity, direction)) <= 0.75f && manager_frames <= 10) return std::nullopt;
    V horizontal = sub(delta, scale(board[1], dot3(delta, board[1])));
    const float length = square_root(dot3(horizontal, horizontal));
    if (!(length > 0.f)) return std::nullopt;
    horizontal = scale(horizontal, reciprocal(length));
    const float alignment = std::fabs(dot3(horizontal, board[2]));
    const V from = sub(contact.position, board[3]);
    const V across = sub(from, scale(board[1], dot3(from, board[1])));
    const float remaining = deck_center_to_truck - square_root(dot3(across, across));
    const float clearance = alignment > 0.f ? remaining / alignment * square_root(1.f - alignment * alignment) : 999.f;
    if (!(clearance > truck_to_wheel)) return std::nullopt;
    return FiftyFiftyCandidate{direction, contact.position, edge.end, edge.start, contact.primitive};
}

std::optional<FiftyFiftyCandidate> fifty_fifty_candidate_on_splines(const Frame4& board, std::array<float, 2> balance,
                                                                    const std::array<std::optional<TruckContact>, 2>& contacts,
                                                                    const std::vector<Primitive>& primitives) {
    if (!contacts[0] || !contacts[1]) return std::nullopt;
    const TruckContact front = *contacts[0], rear = *contacts[1];
    if (std::fmax(std::fabs(balance[0]), std::fabs(balance[1])) >= 0.9f) return std::nullopt;
    if (front.primitive != rear.primitive) {
        if (front.primitive >= primitives.size()) return std::nullopt;
        const auto& edge = primitives[front.primitive];
        const V delta = sub(edge.end, edge.start);
        const V direction = scale(delta, inverse_square_root(dot3(delta, delta)));
        const V across = cross(upright_normal(direction), direction);
        // 820641A8. This comparison is signed in the original routine.
        if (dot3(sub(front.position, rear.position), across) > 0.1f) return std::nullopt;
    }
    const float front_depth = dot3(sub(board[3], front.position), board[1]);
    const float rear_depth = dot3(sub(board[3], rear.position), board[1]);
    if (std::fmax(front_depth, rear_depth) >= 0.13f) return std::nullopt;
    const V difference = sub(front.position, rear.position);
    return FiftyFiftyCandidate{scale(difference, inverse_square_root(dot3(difference, difference))),
                               scale(add(front.position, rear.position), 0.5f), front.position, rear.position, front.primitive};
}

V upright_normal(const V& direction) {
    const V cross_up = cross(kUpV, direction);
    const V normal = cross(cross_up, direction);
    float length = square_root(dot3(normal, normal));
    if (length <= 0.f) return {1.f, 0.f, 0.f, 0.f};
    if (normal[1] < 0.f) length = -length;
    return scale(normal, reciprocal(length));
}

bool within_approach_angle(const V& direction, const V& velocity, float degrees) {
    const V normal = upright_normal(direction);
    const V projected = sub(velocity, scale(normal, dot3(velocity, normal)));
    const float length = square_root(dot3(projected, projected));
    if (length <= 0.001f) return true;
    const float alignment = std::fabs(dot3(scale(projected, reciprocal(length)), direction));
    return alignment > native_cos(degrees * fb(0x3c8efa35u));
}

std::array<std::optional<TruckContact>, 2> truck_contacts(const Frame4& board, std::uint32_t flags_2484, float truck_to_wheel,
                                                          float deck_center_to_truck, const std::vector<Primitive>& primitives) {
    if (flags_2484 & 0x00200000u) return {};
    const auto& [right, up, forward, position] = board;
    // 821659F8 / 8208EA7C: .02 below the board, another .20 down its up axis.
    const V centre{std::fma(up[0], -0.02f, position[0]), std::fma(up[1], -0.02f, position[1]), std::fma(up[2], -0.02f, position[2]),
                   std::fma(up[3], -0.02f, position[3])};
    const V side = scale(right, truck_to_wheel);
    const V along = scale(forward, deck_center_to_truck);
    const V down = scale(up, -0.2f);
    const std::array<V, 2> centres{add(centre, along), sub(centre, along)};
    std::array<std::optional<TruckContact>, 2> result{};
    std::array<float, 2> distance{1000000.f, 1000000.f};
    for (std::size_t primitive = 0; primitive < primitives.size(); ++primitive) {
        const auto& edge = primitives[primitive];
        for (std::size_t truck = 0; truck < 2; ++truck) {
            const V a = add(centres[truck], side);
            const V b = sub(centres[truck], side);
            const V c = add(b, down);
            const V d = add(a, down);
            const auto first = segment_triangle(edge.start, edge.end, {a, b, c});
            const auto second = segment_triangle(edge.start, edge.end, {a, d, c});
            if (const auto hit = first ? first : second) {
                const V delta = sub(*hit, centres[truck]);
                const float squared = dot3(delta, delta);
                if (distance[truck] > squared) {
                    distance[truck] = squared;
                    result[truck] = TruckContact{*hit, primitive};
                }
            }
        }
    }
    return result;
}

// ---- admission.rs ----
namespace {
float slope_sine(const V& tangent, const V& velocity, float dead_zone) {
    const V transverse = sub(velocity, scale(tangent, dot3(velocity, tangent)));
    const float length = square_root(dot3(transverse, transverse));
    return length <= dead_zone ? 0.f : reciprocal(length) * transverse[1];
}
} // namespace
float approach_slope_sine(const V& tangent, const V& velocity) { return slope_sine(tangent, velocity, 0.01f); }
float engagement_slope_sine(const V& tangent, const V& velocity) { return slope_sine(tangent, velocity, 0.001f); }

Decision Admission::test(std::uint32_t requested_state, const V& tangent, bool allows_drop_in) const {
    EntryKind kind;
    if (category == 400 || state == 701) {
        kind = state == requested_state || (requested_state == 402 && state == 404) ? EntryKind::StayInGrind : EntryKind::ChangeGrind;
    } else if (category == 100) {
        if (allows_drop_in && speed < 1.45f) {
            kind = EntryKind::DropIn;
        } else {
            const float slope = approach_slope_sine(tangent, velocity);
            kind = slope > 0.96f ? EntryKind::RideIntoCoping : slope > 0.25f ? EntryKind::RideFromBelow : EntryKind::RideFromAbove;
        }
    } else {
        kind = EntryKind::AirToGrind;
    }
    bool allowed = false;
    switch (kind) {
    case EntryKind::RideFromAbove: allowed = within_approach_angle(tangent, velocity, 17.f); break;
    case EntryKind::StayInGrind: allowed = within_approach_angle(tangent, velocity, 90.f); break;
    case EntryKind::ChangeGrind: allowed = within_approach_angle(tangent, velocity, 24.f); break;
    case EntryKind::AirToGrind:
    case EntryKind::DropIn: allowed = true; break;
    case EntryKind::RideFromBelow:
    case EntryKind::RideIntoCoping: {
        const float square_speed = dot3(velocity, velocity);
        const V transverse = sub(scale(tangent, dot3(velocity, tangent)), velocity);
        const float square_transverse = dot3(transverse, transverse);
        const float ratio = square_speed <= 0.002f ? 1.f : square_root(square_transverse / square_speed);
        const float slope = approach_slope_sine(tangent, velocity);
        const float multiplier = threshold_vs_slope->evaluate(slope);
        const float limit = std::fma(1.f - ratio, 2.4f, 2.8f) * multiplier;
        allowed = square_transverse < limit * limit;
        break;
    }
    }
    return {kind, allowed};
}

// ---- families.rs ----
namespace {
std::optional<TruckContact> rectangle(const V& a, const V& b, const V& c, const V& d, const V& reference,
                                      const std::vector<Primitive>& edges) {
    std::optional<TruckContact> best;
    float distance = 1000000.f;
    for (std::size_t primitive = 0; primitive < edges.size(); ++primitive) {
        const auto& edge = edges[primitive];
        auto position = segment_triangle(edge.start, edge.end, {a, b, c});
        if (!position) position = segment_triangle(edge.start, edge.end, {d, a, c});
        if (position) {
            const V delta = sub(*position, reference);
            const float square = dot3(delta, delta);
            if (square < distance) {
                distance = square;
                best = TruckContact{*position, primitive};
            }
        }
    }
    return best;
}
FiftyFiftyCandidate family_geometry(const TruckContact& hit, const Primitive& edge) {
    const V delta = sub(edge.end, edge.start);
    return {scale(delta, inverse_square_root(dot3(delta, delta))), hit.position, edge.end, edge.start, hit.primitive};
}
} // namespace

std::optional<TruckContact> inverted_contact(const Frame4& board, std::uint32_t flags, float epsilon, float depth,
                                             const std::vector<Primitive>& edges) {
    if ((flags & 0x00200000u) == 0) return std::nullopt;
    Frame4 inverted = board;
    inverted[1] = scale(board[1], -1.f);
    return deck_contact(inverted, 0, epsilon, depth, 0.3f, edges);
}

std::array<std::optional<TruckContact>, 2> tip_contacts(const Frame4& board, std::uint32_t flags_2484, std::uint32_t state,
                                                        std::uint32_t flags_2468, float truck_distance,
                                                        const std::vector<Primitive>& edges) {
    if (flags_2484 & 0x00200000u) return {};
    std::array<std::optional<TruckContact>, 2> out{};
    for (std::size_t i = 0; i < 2; ++i) {
        if ((state == 402 || state == 404) && (((flags_2468 & 0x200u) != 0) != (i == 0))) continue;
        const float sign = i == 0 ? 1.f : -1.f;
        const V centre = add(board[3], scale(board[1], 0.02f));
        const V a = add(centre, scale(board[2], sign * truck_distance));
        const V b = add(add(centre, scale(board[2], sign * (truck_distance + 0.215f))), scale(board[1], 0.03f));
        const V c = add(b, scale(board[1], -0.2f));
        const V d = add(a, scale(board[1], -0.2f));
        out[i] = rectangle(a, b, c, d, scale(add(a, b), 0.5f), edges);
    }
    return out;
}

std::optional<Contact> darkslide(const Frame4& board, const TruckContact& hit, const Primitive& edge, const V& velocity,
                                 std::uint32_t category, std::uint32_t low_wheel_frames, const Admission& admission) {
    FiftyFiftyCandidate g = family_geometry(hit, edge);
    const V delta = sub(edge.end, edge.start);
    g.direction = scale(delta, reciprocal(square_root(dot3(delta, delta))));
    if (dot3(upright_normal(g.direction), scale(board[1], -1.f)) <= 0.45f) return std::nullopt;
    // 82D8907C deliberately tests state 400, even for darkslide kind 5.
    const Decision decision = admission.test(400, g.direction, false);
    if (!decision.allowed) return std::nullopt;
    const float depth = dot3(sub(board[3], hit.position), board[1]);
    if (dot3(scale(board[1], depth), scale(board[1], depth)) >= 0.005625f) return std::nullopt;
    if (category == 100 && std::fabs(dot3(velocity, g.direction)) <= 0.75f && low_wheel_frames <= 10) return std::nullopt;
    return Contact{g, false, 5, decision.kind};
}

std::optional<Contact> five_o(const Frame4& board, const std::array<std::optional<TruckContact>, 2>& hits,
                              const std::vector<Primitive>& edges, const V& velocity, std::uint32_t flags_2476,
                              std::uint32_t flags_2472, std::uint32_t ground_frames, float translation, const Admission& admission) {
    if (flags_2476 & 0x40000000u) return std::nullopt;
    std::array<std::optional<std::pair<FiftyFiftyCandidate, EntryKind>>, 2> valid{};
    for (std::size_t i = 0; i < 2; ++i) {
        if (!hits[i]) continue;
        const TruckContact hit = *hits[i];
        const FiftyFiftyCandidate g = family_geometry(hit, edges[hit.primitive]);
        const float depth = dot3(sub(board[3], hit.position), board[1]);
        const V projected = scale(board[1], depth);
        if (dot3(projected, projected) >= fb(0x3c8a71deu)) continue;
        const Decision decision = admission.test(403, g.direction, true);
        if (!decision.allowed || std::fabs(dot3(board[0], g.direction)) >= 0.906f || std::fabs(dot3(board[1], g.direction)) >= 0.46f)
            continue;
        valid[i] = std::make_pair(g, decision.kind);
    }
    const bool forwards = dot3(board[2], velocity) > 0.f;
    const std::size_t leading = forwards ? 0 : 1;
    const std::size_t trailing = 1 - leading;
    bool take_leading = false, take_trailing = false;
    if (valid[leading] && valid[trailing]) {
        const bool lead = ground_frames > 30 ? (flags_2472 & 0x1000u) != 0 : translation > 0.68f;
        take_leading = lead;
        take_trailing = !lead;
    } else if (!valid[leading] && valid[trailing]) {
        take_trailing = true;
    } else if (valid[leading] && !valid[trailing]) {
        take_leading = ground_frames <= 30 || (flags_2472 & 0x1000u) != 0;
    }
    std::size_t index;
    if (take_trailing) index = trailing;
    else if (take_leading) index = leading;
    else return std::nullopt;
    if (!valid[index]) return std::nullopt;
    return Contact{valid[index]->first, index == 0, 3, valid[index]->second};
}

std::optional<Contact> tipslide(const Frame4& board, const std::array<std::optional<TruckContact>, 2>& hits,
                                const std::vector<Primitive>& edges, const V& velocity, std::uint32_t category,
                                std::uint32_t flags_2476, std::uint32_t flags_2472, std::uint32_t ground_frames, float balance,
                                const V& reference_right, const Admission& admission) {
    if (flags_2476 & 0x40000000u) return std::nullopt;
    const bool front = hits[0].has_value();
    const auto& chosen = front ? hits[0] : hits[1];
    if (!chosen) return std::nullopt;
    const TruckContact hit = *chosen;
    const FiftyFiftyCandidate g = family_geometry(hit, edges[hit.primitive]);
    const Decision decision = admission.test(402, g.direction, true);
    if (!decision.allowed) return std::nullopt;
    if ((decision.kind == EntryKind::DropIn || (velocity[1] < 0.f && category != 400)) && board[3][1] <= hit.position[1])
        return std::nullopt;
    const V delta = sub(board[3], hit.position);
    const float depth = dot3(delta, board[1]);
    const V projected = scale(board[1], depth);
    if (dot3(projected, projected) >= fb(0x3b6bedfau)) return std::nullopt;
    const V perpendicular = sub(velocity, scale(g.direction, dot3(g.direction, velocity)));
    if (dot3(perpendicular, perpendicular) < 9.f) {
        if (std::fabs(balance) > 0.f) {
            if (dot3(sub(hit.position, board[3]), reference_right) >= 0.f) return std::nullopt;
        } else if (ground_frames > 30) {
            const bool toward = dot3(sub(hit.position, board[3]), velocity) > 0.f;
            if (((flags_2472 & 0x1000u) != 0) != toward) return std::nullopt;
        }
    }
    return Contact{g, front, 2, decision.kind};
}

// ---- investigator.rs ----
Investigation investigate(const InvestigatorQuery& q, const std::vector<Primitive>& edges) {
    if (edges.empty()) return {};
    const Admission& a = q.admission;
    const auto trucks = truck_contacts(q.board, q.flags_2484, q.truck_to_wheel, q.deck_to_truck, edges);
    const auto tips = tip_contacts(q.board, q.flags_2484, q.tip_state, q.flags_2468, q.deck_to_truck, edges);
    const auto deck = deck_contact(q.board, q.flags_2484, q.test_above, q.test_below, q.deck_to_truck, edges);
    const auto inverted = inverted_contact(q.board, q.flags_2484, q.test_above, q.test_below, edges);
    if (!q.forbidden) {
        const auto fifty = [&]() -> std::optional<Contact> {
            const auto geometry = fifty_fifty_candidate_on_splines(q.board, {q.translation, q.stability_nudge}, trucks, edges);
            if (!geometry) return std::nullopt;
            const Decision decision = a.test(401, geometry->direction, false);
            if (!decision.allowed) return std::nullopt;
            return Contact{*geometry, false, 0, decision.kind};
        };
        const auto five = [&]() {
            return five_o(q.board, trucks, edges, a.velocity, q.flags_2476, q.flags_2472, q.ground_frames, q.translation, a);
        };
        const auto tip = [&]() {
            return tipslide(q.board, tips, edges, a.velocity, a.category, q.flags_2476, q.flags_2472, q.ground_frames, q.balance,
                            q.reference_right, a);
        };
        const auto slide = [&]() -> std::optional<Contact> {
            if (!deck) return std::nullopt;
            const auto geometry = boardslide_candidate(q.board, *deck, edges[deck->primitive], a.velocity, a.category,
                                                       static_cast<std::int32_t>(q.low_wheel_frames), q.flags_2476, q.deck_to_truck,
                                                       q.truck_to_wheel, a);
            if (!geometry) return std::nullopt;
            return Contact{*geometry, false, 1, a.test(400, geometry->direction, false).kind};
        };
        const auto dark = [&]() -> std::optional<Contact> {
            if (!inverted) return std::nullopt;
            return darkslide(q.board, *inverted, edges[inverted->primitive], a.velocity, a.category, q.low_wheel_frames, a);
        };
        // The original retries the truck family as 50-50 first, even in 403.
        std::optional<Contact> retained;
        switch (a.state) {
        case 401:
        case 403: retained = fifty(); if (!retained) retained = five(); break;
        case 402:
        case 404: retained = tip(); break;
        case 400: retained = slide(); break;
        case 405: retained = dark(); break;
        default: break;
        }
        if (!retained) retained = fifty();
        if (!retained) retained = five();
        if (!retained) retained = tip();
        if (!retained) retained = slide();
        if (!retained) retained = dark();
        if (retained) return Investigation{retained, std::nullopt};
    }
    // 82D87C5C..82D87E60: keep contact-only metadata even when entry is denied.
    std::optional<Proximity> proximity;
    if (trucks[0]) proximity = Proximity{*trucks[0], false};
    else if (trucks[1]) proximity = Proximity{*trucks[1], false};
    else if (deck) proximity = Proximity{*deck, true};
    else if (inverted) proximity = Proximity{*inverted, false};
    else if (tips[0]) proximity = Proximity{*tips[0], false};
    else if (tips[1]) proximity = Proximity{*tips[1], false};
    return Investigation{std::nullopt, proximity};
}

// ---- manager.rs ----
V directed_tangent(const V& start, const V& end, const V& velocity, const V& previous) {
    const V delta = sub(end, start);
    V direction = scale(delta, reciprocal(square_root(dot3(delta, delta))));
    const float speed = dot3(direction, velocity);
    if (speed < 0.f) direction = scale(direction, -1.f);
    if (std::fabs(speed) < 0.1f && dot3(previous, direction) < -0.9f) direction = scale(direction, -1.f);
    return direction;
}
namespace {
bool manager_is_backslash(const GeometryInput& i) {
    if (i.family != 2 || i.current_state == 402 || (i.geometry_flags & 0x80000000u) != 0) return false;
    const std::array<V, 2> offsets{sub(i.far_points[0], i.point), sub(i.far_points[1], i.point)};
    const std::array<float, 2> heights{dot3(offsets[0], i.upmost), dot3(offsets[1], i.upmost)};
    if (std::fabs(heights[0] - heights[1]) <= i.deck_to_truck * 0.1f) return false;
    const V high = heights[0] > heights[1] ? offsets[0] : offsets[1];
    return dot3(sub(i.board_position, i.point), high) > 0.f;
}
} // namespace
GeometryOutput tweak_geometry(const GeometryInput& i, std::uint32_t& avoid_five_o_frames) {
    GeometryOutput o{i.valid, i.family, i.flags};
    if (i.geometry_kind == 3 || (i.family == 2 && (i.geometry_flags & 0x10000000u) != 0 && i.category != 400 && i.air_frames < 20) ||
        (i.family == 1 && (i.geometry_flags & 0x10000000u) != 0))
        o.valid = false;
    if (o.valid && manager_is_backslash(i)) o.family = 4;
    if (o.valid && i.previous_exit_angle > 0.f && i.geometry_kind != 2 && dot3(i.previous_exit_direction, i.high_side) < 0.f)
        o.valid = false;
    if (o.valid && i.geometry_kind != 0) {
        V transverse = sub(scale(i.direction, dot3(i.direction, i.velocity)), i.velocity);
        transverse[1] = 0.f;
        if (dot3(transverse, transverse) > 12.25f && dot3(i.velocity, i.high_side) < 0.f) o.valid = false;
    }
    // Source executes this branch even if an earlier check rejected validity.
    if (o.family == 3 && i.geometry_kind == 2) {
        if (static_cast<std::int32_t>(avoid_five_o_frames) > 0) {
            o.valid = false;
        } else {
            const V hanging = (o.flags & 0x20000000u) != 0 ? scale(i.board_forward, -1.f) : i.board_forward;
            if (dot3(hanging, i.high_side) > 0.f) {
                const float vertical = dot3(hanging, i.upmost);
                o.flags = (o.flags & ~0x10000000u) | (vertical < 0.19f ? 0x10000000u : 0u);
                if (vertical < 0.f) {
                    o.valid = false;
                    avoid_five_o_frames = 30;
                }
            }
        }
    }
    return o;
}
float gravity_relief(float& timer, bool valid, std::uint32_t category, const V& tangent, const V& velocity, float dt,
                     const PointGraph<4>& vertical, const PointGraph<4>& linear) {
    if (valid && category == 100 && engagement_slope_sine(tangent, velocity) > 0.85f)
        timer = vertical.evaluate(velocity[1]) * linear.evaluate(std::fabs(dot3(tangent, velocity)));
    const float next = timer - dt;
    timer = -next >= 0.f ? 0.f : next;
    return timer;
}
std::uint32_t Jumper::update(const std::optional<JumpGeometry>& next_geometry, std::uint32_t published_family) {
    launched = false;
    const std::uint32_t next = cooldown - 1u;
    cooldown = static_cast<std::int32_t>(next) < 0 ? 0u : next;
    if (next_geometry) geometry = *next_geometry;
    if (published_family != 0xFFFFFFFFu) family = published_family;
    const float e = energy + 0.0035f;
    energy = 1.f - e >= 0.f ? e : 1.f;
    return cooldown > 0 ? 0x02000000u : 0u;
}

// ================================================================ grind_surface.rs
GrindSurface GrindSurface::not_submitted(const InvestigationInput& input) {
    const float distance = input.deck_center_to_truck;
    const V x{1.f, 0.f, 0.f, 0.f};
    const V z{0.f, 0.f, 1.f, 0.f};
    GrindSurface s;
    s.center = input.reference;
    s.far_points = {madd(x, distance, input.reference), sub(input.reference, scale(x, distance))};
    s.upmost_normal = z;
    s.direction = z;
    s.high_side = z;
    s.normal_limits = {0.f, 0.f};
    s.kind = GeometryType::Impossible;
    s.audio_surface = 3;
    s.physics_surface = 1;
    s.flags = INVALID;
    s.tilted_upmost_normal = tilted_normal(z, z, {0.f, 0.f});
    return s;
}
std::optional<SurfacePlan> prepare_surface(const InvestigationInput& input) {
    const V delta = sub(input.end, input.start);
    const V raw_up = cross(delta, cross(kUpV, delta));
    const float up_length = t_length(raw_up);
    const auto retain_normalized = [](const V& v) {
        const float square = dot3(v, v);
        const float inverse = t_inverse_length(square);
        const float magnitude = square == 0.f ? 0.f : square * inverse;
        return magnitude > fb(0x358637bdu) ? scale(v, inverse) : v;
    };
    const V up = retain_normalized(raw_up);
    const V direction = retain_normalized(delta);
    if (up_length < fb(0x3727c5acu)) return std::nullopt;
    const V projected = madd(direction, dot3(sub(input.reference, input.start), direction), input.start);
    const V center = sub(input.reference, sub(input.reference, projected));
    const V side = cross(up, direction);
    const V short_up = scale(up, fb(0x3d23d70au));
    const V near_side = scale(side, fb(0x3db851ecu));
    const V far_side = scale(side, input.deck_center_to_truck);
    const V far_up = scale(up, input.deck_center_to_truck * fb(0x3f87ae14u));
    const V raised = scale(up, fb(0x3db851ecu));
    const auto line = [](const V& at, const V& half, float radius) { return Probe{add(at, half), sub(at, half), radius}; };
    SurfacePlan plan;
    plan.center = center;
    plan.upmost_normal = up;
    plan.direction = direction;
    plan.probes = {line(add(center, near_side), short_up, 0.f), line(sub(center, near_side), short_up, 0.f),
                   line(add(center, far_side), far_up, 0.f),    line(sub(center, far_side), far_up, 0.f),
                   line(center, short_up, 0.f),                 line(add(center, raised), near_side, fb(0x3a83126fu))};
    if (input.optional_probe) plan.probes.push_back(Probe{*input.optional_probe, add(*input.optional_probe, V{0.f, -6.f, 0.f, 0.f}), 0.f});
    return plan;
}
namespace {
bool is_curb(const std::optional<ProbeHit>& a, const std::optional<ProbeHit>& b, const V& up, const V& center) {
    if (!a || !b) return false;
    if (!(dot3(up, a->normal) > 0.99f && dot3(up, b->normal) > 0.99f)) return false;
    const float ah = dot3(sub(a->position, center), up);
    const float bh = dot3(sub(b->position, center), up);
    const float high = ah >= bh ? ah : bh;
    const float low = ah >= bh ? bh : ah;
    return high > -0.035f && high < 0.035f && low > -0.24f && low < -0.2f;
}
bool optional_normal_test(const ProbeHit& hit, const V& center, const V& direction) {
    const float component = dot3(hit.normal, t_normalize(direction));
    const V projected = component > 0.f ? sub(hit.normal, scale(direction, component)) : hit.normal;
    const V normal = t_normalize(projected);
    if (!(fb(0x3f666666u) > normal[1])) return false;
    V offset = sub(hit.position, center);
    offset[1] = 0.f;
    return dot3(offset, normal) > 0.f;
}
std::pair<std::uint32_t, std::uint32_t> unpack(std::uint32_t surface) { return {surface & 0x7fu, (surface >> 7) & 0x1fu}; }
std::pair<std::uint32_t, std::uint32_t> surface_info(GeometryType kind, bool curb, const std::array<std::optional<ProbeHit>, 5>& hits) {
    if (curb) return {4, 2};
    if (kind == GeometryType::ThinRail) return {hits[4] ? hits[4]->packed_surface & 0x7fu : 11u, 4};
    // Pair priority 0/1, then 2/3, then 4. Equal heights select the second.
    for (const std::size_t pair : {std::size_t(0), std::size_t(2)}) {
        std::optional<ProbeHit> selected;
        if (hits[pair] && hits[pair + 1]) selected = hits[pair]->position[1] > hits[pair + 1]->position[1] ? hits[pair] : hits[pair + 1];
        else selected = hits[pair] ? hits[pair] : hits[pair + 1];
        if (selected) return unpack(selected->packed_surface);
    }
    return hits[4] ? unpack(hits[4]->packed_surface) : std::pair<std::uint32_t, std::uint32_t>{3, 1};
}
} // namespace
GrindSurface resolve_surface(const SurfacePlan& plan, const HitArray& hits, std::uint32_t previous_flags) {
    const auto& h0 = hits[0];
    const auto& h1 = hits[1];
    const auto& h2 = hits[2];
    const auto& h3 = hits[3];
    const auto& h4 = hits[4];
    const auto& h5 = hits[5];
    const std::optional<ProbeHit> h6 = plan.probes.size() == 7 ? hits[6] : std::nullopt;
    const bool blocked = (h0 && h1) || h5.has_value();
    GeometryType kind;
    if (blocked) kind = GeometryType::Impossible;
    else if (h0) kind = h2 && h2->fraction < fb(0x3f266666u) ? GeometryType::Ledge : GeometryType::FatRail;
    else if (h1) kind = h3 && h3->fraction < fb(0x3f266666u) ? GeometryType::Ledge : GeometryType::FatRail;
    else kind = GeometryType::ThinRail;
    // Native result high side uses unguarded normalization, not NormalizeSafe.
    V side = cross(kUpV, plan.direction);
    side = scale(side, t_inverse_length(dot3(side, side)));
    const V high_side = !blocked && !h0 && h1 ? scale(side, -1.f) : side;
    const bool curb = kind == GeometryType::Ledge && is_curb(h2, h3, plan.upmost_normal, plan.center);
    bool stair = false;
    for (const auto* h : {&h0, &h1})
        if (*h && ((*h)->packed_surface & 0xf80u) == 0x400u) stair = true;
    const bool optional_normal = h6 && optional_normal_test(*h6, plan.center, plan.direction);
    const bool optional_drop = !h6 || !(h6->position[1] - plan.center[1] > -1.f);
    std::uint32_t flags = previous_flags & ~(GrindSurface::INVALID | GrindSurface::CURB | GrindSurface::STAIR |
                                             GrindSurface::OPTIONAL_NORMAL_TEST | GrindSurface::OPTIONAL_DROP_TEST);
    if (blocked) flags |= GrindSurface::BLOCKED_CROSS_SECTION;
    if (curb) flags |= GrindSurface::CURB;
    if (stair) flags |= GrindSurface::STAIR;
    if (optional_normal) flags |= GrindSurface::OPTIONAL_NORMAL_TEST;
    if (optional_drop) flags |= GrindSurface::OPTIONAL_DROP_TEST;
    const auto [audio_surface, physics_surface] = surface_info(kind, curb, {h0, h1, h2, h3, h4});
    const std::array<V, 2> far_points{h2 ? h2->position : plan.probes[2].end, h3 ? h3->position : plan.probes[3].end};
    const V negative_up = scale(plan.upmost_normal, -1.f);
    std::array<float, 2> angles{};
    for (std::size_t k = 0; k < 2; ++k) {
        const V delta = sub(far_points[k], plan.center);
        const V unit = scale(delta, reciprocal(t_length(delta)));
        angles[k] = native_acos(std::fmin(std::fmax(dot3(negative_up, unit), -1.f), 1.f));
    }
    const float half_pi = fb(0x3fc90fdbu);
    const float clearance = fb(0x3e8efa35u);
    const std::array<float, 2> normal_limits{(angles[0] + half_pi) + clearance, ((fb(0x40c90fdbu) - angles[1]) - half_pi) - clearance};
    GrindSurface s;
    s.center = plan.center;
    s.far_points = far_points;
    s.upmost_normal = plan.upmost_normal;
    s.direction = plan.direction;
    s.high_side = high_side;
    s.normal_limits = normal_limits;
    s.kind = kind;
    s.audio_surface = audio_surface;
    s.physics_surface = physics_surface;
    s.flags = flags;
    s.tilted_upmost_normal = tilted_normal(plan.direction, plan.upmost_normal, normal_limits);
    return s;
}
GrindSurface investigate_surface(const InvestigationInput& input, const ProbeQuery& query) {
    const auto plan = prepare_surface(input);
    if (!plan) return GrindSurface::not_submitted(input);
    HitArray hits{};
    for (std::size_t index = 0; index < plan->probes.size(); ++index) hits[index] = query(index, plan->probes[index]);
    return resolve_surface(*plan, hits, 0);
}
V surface_rotate(const V& axis, const V& value, float angle) {
    const auto [sin, cos] = native_sin_cos(angle * 0.5f);
    const V q = scale(axis, sin);
    return madd(cross(q, madd(value, cos, cross(q, value))), 2.f, value);
}
V tilted_normal(const V& direction, const V& up, const std::array<float, 2>& limits) {
    const float lo = limits[0], hi = limits[1];
    const float pi = fb(0x40490fdbu);
    float angle;
    if (lo < hi) {
        if (lo < pi && hi > pi) return up;
        angle = std::fabs(pi - lo) < std::fabs(pi - hi) ? lo : hi;
    } else {
        angle = (hi + lo) * 0.5f;
    }
    return surface_rotate(direction, scale(up, -1.f), angle);
}
void update_landing_orientation(const GrindSurface* surface, const V& takeoff_position, const V& grind_position, V& up,
                                LandingOrientation& out) {
    const auto xor_negate = [](const V& v) {
        V r{};
        for (int i = 0; i < 4; ++i) r[i] = std::bit_cast<float>(std::bit_cast<std::uint32_t>(v[i]) ^ 0x80000000u);
        return r;
    };
    if (!surface) {
        out.kind = GeometryType::Impossible;
        out.garbage = true;
        return;
    }
    if (surface->flags & GrindSurface::INVALID) {
        const V x{1.f, 0.f, 0.f, 0.f};
        up = {0.f, 1.f, 0.f, 0.f};
        out.kind = GeometryType::ThinRail;
        out.garbage = true;
        out.boardslide_dir = x;
        out.tipslide_dir = x;
        out.backslash_dir = xor_negate(x);
        out.high_side = x;
        return;
    }
    up = tilted_normal(surface->direction, surface->upmost_normal, surface->normal_limits);
    out.kind = surface->kind;
    out.garbage = false;
    out.high_side = surface->high_side;
    const V side = cross(surface->upmost_normal, surface->direction);
    const float tipslide_angle = fb(0x3eb2b8c3u); // 822F8618
    if (surface->kind == GeometryType::ThinRail) {
        out.boardslide_dir = side;
        const V oriented = dot3(side, sub(takeoff_position, grind_position)) > 0.f ? side : xor_negate(side);
        const V axis = cross(oriented, surface->upmost_normal);
        out.tipslide_dir = surface_rotate(axis, oriented, tipslide_angle);
        out.backslash_dir = surface_rotate(axis, oriented, fb(0x401a25c2u)); // 822F93B8
    } else {
        const V axis = cross(side, surface->upmost_normal);
        out.boardslide_dir = surface->kind == GeometryType::FatRail ? side : cross(up, surface->direction);
        const float sign = dot3(side, surface->high_side) > 0.f ? 1.f : -1.f;
        out.backslash_dir = surface_rotate(scale(axis, sign), scale(side, sign), fb(0x3f3ba866u)); // 822F8614
        out.tipslide_dir = surface_rotate(scale(axis, -sign), scale(side, -sign), tipslide_angle);
    }
}

// ================================================================ balance.rs
namespace {
float magnitude(const V& v) { return square_root(dot3(v, v)); }
V weighted(const V& a, float a_weight, const V& b, float b_weight) {
    return {std::fma(a[0], a_weight, b[0] * b_weight), std::fma(a[1], a_weight, b[1] * b_weight), std::fma(a[2], a_weight, b[2] * b_weight),
            std::fma(a[3], a_weight, b[3] * b_weight)};
}
V retain_side(const V& previous, const V& side) { return dot3(previous, side) > 0.f ? side : neg(side); }
V balance_rotate(const V& axis, const V& value, float angle) {
    const auto [sin, cos] = native_sin_cos(angle * 0.5f);
    const V q = scale(axis, sin);
    const V first_cross = cross(q, value);
    V intermediate{};
    for (int i = 0; i < 4; ++i) intermediate[i] = std::fma(value[i], cos, first_cross[i]);
    const V second_cross = cross(q, intermediate);
    V out{};
    for (int i = 0; i < 4; ++i) out[i] = std::fma(second_cross[i], 2.f, value[i]);
    return out;
}
} // namespace
void balance_update_target_up(BalanceState& s, const TargetUpInput& input, const BalanceContact* contact, BalanceVectors& vectors) {
    if (!contact) return;
    const GrindSurface& surface = *contact->surface;
    V normal;
    if (input.category != 400) normal = input.board_up;
    else if (input.previous_state == 402 || input.previous_state == 404)
        normal = weighted(s.previous_normal, 0.85f, surface.upmost_normal, fb(0x3e199998u));
    else normal = weighted(s.previous_normal, 0.925f, surface.tilted_upmost_normal, fb(0x3d999998u));
    const V& direction = contact->directed_grind_direction;
    const V projected = cross(cross(direction, normal), direction);
    const float length = magnitude(projected);
    vectors.grind_normal = length <= 0.001f ? surface.upmost_normal : scale(projected, reciprocal(length));
    s.previous_normal = vectors.grind_normal;
    const V target = weighted(input.board_up, 0.8f, surface.upmost_normal, fb(0x3e4ccccc));
    vectors.target_up = scale(target, reciprocal(magnitude(target)));
    const float alignment = std::fmin(std::fmax(dot3(vectors.grind_normal, vectors.target_up), -1.f), 1.f);
    const float max_angle = fb(0x3e7a35ddu);
    if (native_acos(alignment) > max_angle) {
        const V axis = cross(vectors.grind_normal, vectors.target_up);
        const float axis_length = magnitude(axis);
        vectors.target_up = axis_length <= 0.001f ? vectors.grind_normal
                                                  : balance_rotate(scale(axis, reciprocal(axis_length)), vectors.grind_normal, max_angle);
    }
}
float balance_update_exit_lean(BalanceState& s, const ExitLeanInput& input, const BalanceContact* contact,
                               const PointGraph<8>& exit_lean_angle_vs_time, BalanceVectors& vectors) {
    const bool active = input.category == 400 || input.current_state == 701 || contact != nullptr;
    s.frames_away = active ? 0 : static_cast<std::int32_t>(static_cast<std::uint32_t>(s.frames_away) + 1u);
    bool droppable = false;
    if (contact) {
        if (contact->kind == 2) droppable = active && contact->surface->kind != GeometryType::ThinRail;
        else droppable = contact->surface->kind == GeometryType::Ledge;
    }
    bool started = false;
    if (s.frames_away > 20) {
        s.exit_angle_degrees = 0.f;
        s.elapsed = 0.f;
        s.entry_delay = 2.f;
    } else if (s.elapsed > 0.f || (active && droppable && contact)) {
        if (s.elapsed == 0.f) {
            if (contact) {
                switch (contact->entry_kind) {
                case EntryKind::RideFromBelow: s.entry_delay = 0.8f; break;
                case EntryKind::RideIntoCoping: s.entry_delay = 0.1f; break;
                default: s.entry_delay = 2.f; break;
                }
            }
            started = true;
        }
        if (input.grind_substate != 2) s.elapsed = input.timestep + s.elapsed;
    }
    if (s.elapsed <= 0.f) return s.exit_angle_degrees;
    const float time = s.elapsed - s.entry_delay;
    s.exit_angle_degrees = time <= 0.f ? 0.f : exit_lean_angle_vs_time.evaluate(time);
    if (contact) {
        const GrindSurface& surface = *contact->surface;
        if (surface.kind == GeometryType::ThinRail) s.exit_direction = retain_side(s.exit_direction, cross(surface.upmost_normal, contact->primitive_direction));
        else if (started) s.exit_direction = surface.high_side;
        else s.exit_direction = retain_side(s.exit_direction, surface.high_side);
        if (s.exit_angle_degrees > 0.f) {
            const V& direction = contact->directed_grind_direction;
            const V axis = cross(direction, s.exit_direction)[1] > 0.f ? direction : neg(direction);
            const float radians = s.exit_angle_degrees * fb(0x3c8efa35u);
            vectors.target_up = balance_rotate(axis, vectors.target_up, radians);
            vectors.grind_normal = balance_rotate(axis, vectors.grind_normal, radians);
        }
    }
    return s.exit_angle_degrees;
}
void balance_update_force_exit(const BalanceState& s, const V& primitive_location, std::uint32_t& investigation_flags,
                               const ForceExitLine& world_line) {
    bool force_exit;
    if (s.exit_angle_degrees > 28.f) force_exit = true;
    else if (s.exit_angle_degrees > 15.f) {
        const V start = sub(primitive_location, scale(s.exit_direction, 0.1f));
        const V end = add(start, V{0.f, -5.f, 0.f, 0.f});
        const auto hit = world_line(start, end);
        force_exit = hit ? dot3(s.exit_direction, *hit) > -0.1f : true;
    } else force_exit = false;
    investigation_flags = (investigation_flags & 0x7fffffffu) | (static_cast<std::uint32_t>(force_exit) << 31);
}

// ================================================================ entry.rs
EntryOutput Engagement::update(const EntryInput& input) {
    if (input.valid && input.kind == 2 && (input.previous_state_2504 == 701 || input.previous_state_2504 == 403) && input.speed > 1.8f) {
        tipslide_frames = 8;
    } else {
        const std::uint32_t next = tipslide_frames - 1u;
        tipslide_frames = static_cast<std::int32_t>(next) < 0 ? 0u : next;
    }
    EntryOutput out;
    out.valid = input.valid;
    out.flags = (input.flags & ~0x02000000u) | (tipslide_frames > 0 ? 0x02000000u : 0u);
    out.entry_velocity = input.previous_entry_velocity;
    out.impact_speed = 0.f;
    if (!out.valid) return out;
    out.flags &= ~0x40000000u;
    if (input.category != 100 && input.category != 200) return out;
    if (std::fabs(dot3(input.up, input.direction)) > 0.5f) {
        out.valid = false;
        if (input.category == 200) out.wipeout_reasons.push_back(13);
        return out;
    }
    out.flags |= 0x40000000u;
    const V initial = input.category == 100 ? input.board_velocity : input.air_velocity;
    out.entry_velocity = input.category == 100 ? grounded_velocity(input.kind, input.direction, input.board_velocity, input.balance_2720,
                                                                   input.speed, *input.vertical_help)
                                               : airborne_velocity(input.kind, input.direction, input.normal, input.air_velocity);
    const V delta = sub(out.entry_velocity, initial);
    out.impact_speed = square_root(dot3(delta, delta));
    if (out.impact_speed > input.max_delta) out.wipeout_reasons.push_back(9);
    const float along = dot3(input.board_velocity, input.direction);
    V transverse{};
    for (int i = 0; i < 4; ++i) transverse[i] = input.direction[i] * along - input.board_velocity[i];
    transverse[1] = 0.f;
    if (dot3(transverse, transverse) > 49.f && (input.surface_kind == 0 || dot3(input.board_velocity, input.high_side) > 0.f))
        out.wipeout_reasons.push_back(14);
    if (!out.wipeout_reasons.empty()) out.valid = false;
    return out;
}
V grounded_velocity(std::uint32_t kind, const V& direction, const V& velocity, float balance, float speed,
                    const PointGraph<4>& vertical_help) {
    float base;
    if (kind == 1) base = 0.1f;
    else if ((kind == 2 || kind == 4) && balance != 0.f && speed < 1.45f) base = 1.f;
    else if (kind == 2) base = 0.4f;
    else if (kind == 0 || kind == 3 || kind == 4 || kind == 5) base = 0.2f;
    else base = 0.f;
    const float help = vertical_help.evaluate(engagement_slope_sine(direction, velocity));
    float amount = std::fma(help, 1.f - base, base);
    amount = 1.f - amount >= 0.f ? amount : 1.f;
    const float along = dot3(velocity, direction);
    V out{};
    for (int i = 0; i < 4; ++i) out[i] = std::fma(direction[i] * along, amount, velocity[i] * (1.f - amount));
    return out;
}
V airborne_velocity(std::uint32_t kind, const V& direction, const V& normal, const V& velocity) {
    const V across = cross(normal, direction);
    const float d = dot3(velocity, across);
    const V removed = scale(across, d);
    float amount;
    switch (kind) {
    case 0: case 3: amount = 0.4f; break;
    case 1: case 5: amount = 0.2f; break;
    case 2: case 4: amount = 0.8f; break;
    default: amount = 0.f; break;
    }
    V out{};
    for (int i = 0; i < 4; ++i) out[i] = std::fma(velocity[i] - removed[i], amount, velocity[i] * (1.f - amount));
    return out;
}

// ================================================================ control.rs
namespace {
float deadzone(float v) {
    if (v > 0.25f) return (v - 0.25f) * (4.f / 3.f);
    if (v < -0.25f) return (v + 0.25f) * (4.f / 3.f);
    return 0.f;
}
} // namespace
void Control::update(std::uint32_t kind, const V& board_forward, const V& normal, bool front, bool switched, bool hanging_back,
                     float translation, float nudge, float up_down, float grab_min_height) {
    float target_yaw, target_pitch;
    bool modified;
    if (kind == 0) {
        target_yaw = 0.f;
        target_pitch = up_down * up_down * up_down;
        modified = false;
    } else if (kind == 3) {
        const bool selected = front != switched;
        const float tilt = dot3(normal, board_forward);
        const float height = (selected ? -tilt : tilt) * (switched ? -1.f : 1.f);
        float input = up_down;
        if (height > 0.f && std::fabs(up_down) <= 0.01f && height > -0.25f) input = selected ? -0.71f : 0.71f;
        float target = input;
        if (std::fabs(tilt) > 0.26f) target = selected ? std::fmin(input, 0.f) : std::fmax(input, 0.f);
        if (height < -0.25f) target = selected ? std::fmax(input, 0.f) : std::fmin(input, 0.f);
        const float sign = (front ? 1.f : -1.f) * (switched ? -1.f : 1.f);
        if (grab_min_height > 0.f && height <= grab_min_height) {
            const float value = (grab_min_height - height) * sign * 10.f;
            target = sign > 0.f ? std::fmin(value, sign) : std::fmax(value, sign);
        }
        if (hanging_back) target = clamp_rs(target + sign * 0.5f, -1.f, 1.f);
        // 82D8A238/240: round the nudge product, then fused translation.
        const float y = clamp_rs(std::fma(deadzone(translation), 0.85f, deadzone(nudge) * 0.79f), -0.85f, 0.85f);
        target_yaw = y * y * y;
        target_pitch = target * target * target;
        modified = target != input;
    } else {
        target_yaw = 0.f;
        target_pitch = 0.f;
        modified = false;
    }
    const float response = modified ? 0.76f : 0.91f;
    yaw = std::fma(yaw, 0.91f, target_yaw * fb(0x3db851e8u));
    pitch = std::fma(1.f - response, target_pitch, pitch * response);
    if (std::fabs(yaw) < 0.0001f) yaw = 0.f;
    if (std::fabs(pitch) < 0.0001f) pitch = 0.f;
}

// ================================================================ air/trajectory/grind.rs
std::vector<std::size_t> trajectory_box_filter(const std::vector<std::size_t>& indices, const std::vector<Primitive>& primitives,
                                               const V& takeoff) {
    std::vector<V> directions;
    directions.reserve(indices.size());
    for (const std::size_t i : indices) {
        const V d = sub(primitives[i].end, primitives[i].start);
        directions.push_back(scale(d, t_inverse_length(dot3(d, d))));
    }
    std::vector<std::size_t> accepted;
    for (std::size_t i = 0; i < indices.size(); ++i) {
        const Primitive& a = primitives[indices[i]];
        bool keep = true;
        for (std::size_t j = 0; j < indices.size(); ++j) {
            if (i == j) continue;
            const V crossed = cross(directions[i], directions[j]);
            if (!(dot3(crossed, crossed) < fb(0x38d1b717u))) continue;
            const Primitive& b = primitives[indices[j]];
            const V delta = sub(b.start, a.start);
            const V perpendicular = sub(delta, scale(directions[j], dot3(directions[j], delta)));
            const float distance = dot3(perpendicular, perpendicular);
            if (!(distance > fb(0x38d1b717u) && distance < fb(0x3c23d70bu))) continue;
            const V middle = scale(add(a.start, a.end), 0.5f);
            const V from = sub(b.start, middle);
            if (!(dot3(from, sub(b.end, middle)) < 0.f)) continue;
            const V up = t_normalize(cross(cross(directions[i], kUpV), directions[i]));
            const float height = dot3(delta, up);
            const V alternative = add(middle, sub(from, scale(directions[j], dot3(directions[j], from))));
            const V first = sub(middle, takeoff);
            const V second = sub(alternative, takeoff);
            if ((height > -0.02f && dot3(first, first) > dot3(second, second)) || height > 0.02f) keep = false;
        }
        if (keep) accepted.push_back(indices[i]);
    }
    return accepted;
}
std::optional<float> descending_plane_time(const trajectory::Trajectory& t, const V& point, const V& normal) {
    const float c = dot3(normal, t.position) - dot3(point, normal);
    const float b = dot3(normal, t.velocity);
    const float a = dot3(normal, scale(t.acceleration, reciprocal(2.f)));
    const float discriminant = b * b - (4.f * a) * c;
    if (discriminant < 0.f) return std::nullopt;
    const float inverse = reciprocal(2.f * a);
    if (discriminant > 0.f) {
        const float root = discriminant * t_inverse_length(discriminant);
        return std::fmax(inverse * (-b + root), inverse * (-b - root));
    }
    const float time = inverse * -b;
    if (time > 0.f) return time;
    return std::nullopt;
}
namespace {
float folded_approach_angle(const V& a, const V& b, const V& normal) {
    float angle = t_angle_between(a, b);
    const float aa = dot3(a, a);
    const float bb = dot3(b, b);
    if (aa > fb(0x38d1b717u) && bb > fb(0x38d1b717u)) {
        const auto unit = [](const V& v, float square) {
            const float r = anim::input::reciprocal_square_root_estimate(square);
            return scale(v, std::fma(r * 0.5f, std::fma(-square, r * r, 1.f), r));
        };
        if (dot3(cross(unit(a, aa), unit(b, bb)), normal) < 0.f) angle = fb(0x40c90fdbu) - angle;
    }
    const float turns = angle * fb(0x3e22f983u);
    const float fraction = turns - std::floor(turns);
    const float wrapped = (fraction - (fraction > 0.5f ? 1.f : 0.f)) * fb(0x40c90fdbu);
    const float sign = wrapped > 0.f ? 1.f : -1.f;
    const float magnitude = wrapped * sign;
    const float folded = magnitude > fb(0x3fc90fdbu) ? magnitude - fb(0x40490fdbu) : magnitude;
    return std::fabs(sign * folded);
}
} // namespace
std::optional<GrindTrajectoryCandidate> consider_grind_primitive(const trajectory::Prediction& prediction, const Primitive& edge,
                                                                 std::size_t primitive, float padding) {
    V delta = sub(edge.end, edge.start);
    const V normal_unscaled = cross(delta, cross(kUpV, delta));
    const V normal = scale(normal_unscaled, t_inverse_length(dot3(normal_unscaled, normal_unscaled)));
    const float rail_length = t_length(delta);
    if (rail_length > 1.f) delta = scale(delta, reciprocal(rail_length));
    const V offset = madd(normal, prediction.request.radius, scale(normal, padding));
    const auto& trajectory = prediction.request.trajectory;
    const auto time = descending_plane_time(trajectory, add(edge.start, offset), normal);
    if (!time) return std::nullopt;
    const V trajectory_point = sub(trajectory.position_at(*time), offset);
    const V direction = t_normalize(delta);
    const V difference = sub(trajectory_point, edge.start);
    const float distance = t_length(cross(difference, direction));
    const V point = madd(direction, dot3(direction, difference), edge.start);
    const V extension = scale(delta, 0.1f);
    if (!(dot3(sub(point, sub(edge.start, extension)), sub(point, add(edge.end, extension))) < 0.f)) return std::nullopt;
    const V velocity = trajectory.velocity;
    const V approach = t_normalize(sub(velocity, scale(normal, dot3(normal, velocity))));
    V horizontal = sub(point, trajectory.position);
    horizontal[1] = 0.f;
    GrindTrajectoryCandidate c;
    c.point = point;
    c.trajectory_point = trajectory_point;
    c.direction = direction;
    c.approach = approach;
    c.distance = distance;
    c.time = *time;
    c.angle = folded_approach_angle(horizontal, direction, normal);
    c.frame = to_i32(*time * fb(0x426fffffu));
    c.primitive = primitive;
    return c;
}
std::optional<GrindTrajectoryCandidate> take_best_grind(std::vector<GrindTrajectoryCandidate>& candidates,
                                                        float difficulty_distance, const PointGraph<8>& height_penalty) {
    std::optional<std::size_t> chosen;
    float fallback = 1000.f;
    float best_angle = fb(0x40490fdbu);
    float height = -10000.f;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto& candidate = candidates[i];
        if (candidate.distance < difficulty_distance) {
            const float benefit = best_angle - candidate.angle;
            if (benefit > height_penalty.evaluate(candidate.point[1] - height)) {
                height = candidate.point[1];
                fallback = -1.f;
                best_angle = candidate.angle;
                chosen = i;
            }
        } else if (candidate.distance < fallback) {
            fallback = candidate.distance;
            chosen = i;
        }
    }
    if (!chosen) return std::nullopt;
    const GrindTrajectoryCandidate out = candidates[*chosen];
    candidates.erase(candidates.begin() + static_cast<std::ptrdiff_t>(*chosen));
    return out;
}
namespace {
V clamp_angle(const V& target, const V& reference_vector, float limit) {
    const V a = t_normalize(target);
    const V b = t_normalize(reference_vector);
    const V axis = cross(a, b);
    const float angle = native_acos(clamp_rs(dot3(a, b), -1.f, 1.f));
    const float turns = std::floor(std::fma(angle, fb(0x3e22f983u), 0.5f));
    const float wrapped = std::fma(-turns, fb(0x40c90fdbu), angle);
    if (std::fabs(wrapped) < limit || fb(0x37800000u) > dot3(axis, axis)) return target;
    const V unit = t_normalize(axis);
    const auto [sin, cos] = native_sin_cos(-limit * 0.5f);
    const V q = scale(unit, sin);
    return scale(madd(cross(q, madd(reference_vector, cos, cross(q, reference_vector))), 2.f, reference_vector), t_length(target));
}
} // namespace
V grind_landing_normal(const V& direction, const V& velocity, const V& support, float velocity_scalar, float maximum_angle_degrees) {
    const V across = sub(velocity, scale(direction, dot3(direction, velocity)));
    const V target = madd(across, -velocity_scalar, kUpV);
    const V limited = clamp_angle(target, support, maximum_angle_degrees * fb(0x3c8efa35u));
    const float component = dot3(limited, t_normalize(direction));
    return t_normalize(component > 0.f ? sub(limited, scale(direction, component)) : limited);
}
void apply_admitted_target(trajectory::Prediction& prediction, const GrindTrajectoryCandidate& candidate, const V& correction,
                           const V& support_normal, const V& reference_velocity, float maximum_adjust,
                           float landing_velocity_scalar, float landing_max_angle) {
    trajectory::adjust_trajectory_82d609e0(prediction.request.trajectory, candidate.frame, correction, maximum_adjust);
    prediction.result.contact_frame = candidate.frame;
    prediction.result.contact_time = static_cast<float>(candidate.frame) * kStep;
    prediction.result.contact_normal =
        grind_landing_normal(candidate.direction, reference_velocity, support_normal, landing_velocity_scalar, landing_max_angle);
}
std::optional<V> admitted_displacement(const trajectory::Prediction& prediction, const GrindTrajectoryCandidate& candidate,
                                       const Primitive& edge, const V& reference_velocity, const V& processed_592,
                                       const GrindSurfaceEvidence& surface, const GrindAssistLimits& limits,
                                       std::optional<float>& effective_lock_distance) {
    const V natural_landing = prediction.request.trajectory.position_at(prediction.result.contact_time);
    if (candidate.point[1] - natural_landing[1] < fb(0xbecccccdu) || candidate.direction[1] > 0.9f) return std::nullopt;
    const V direction = t_normalize(sub(edge.end, edge.start));
    const V perpendicular = sub(reference_velocity, scale(direction, dot3(direction, reference_velocity)));
    if (std::fabs(perpendicular[1] * (1.f - std::fabs(direction[1]))) > limits.max_downward_speed) return std::nullopt;
    if (surface.kind == 3) return std::nullopt;
    V horizontal = perpendicular;
    horizontal[1] = 0.f;
    const float max_speed = surface.kind == 2 ? limits.max_speed_squared_ledge : limits.max_speed_squared_rail;
    if (dot3(horizontal, horizontal) > max_speed) return std::nullopt;
    const V delta = sub(candidate.trajectory_point, candidate.point);
    float lock_distance;
    if (surface.kind == 2) {
        const bool incoming = dot3(delta, surface.side) > 0.f;
        const bool body = dot3(sub(processed_592, edge.start), surface.side) > 0.f;
        lock_distance = limits.lock_distance * limits.ledge_scalars[(incoming ? 0 : 2) + (body ? 0 : 1)];
    } else {
        lock_distance = limits.lock_distance;
    }
    lock_distance = std::fmax(lock_distance, 0.1f);
    effective_lock_distance = lock_distance;
    if (candidate.distance >= lock_distance) return std::nullopt;
    const V miss = sub(candidate.trajectory_point, edge.start);
    V correction = scale(sub(miss, scale(candidate.direction, dot3(candidate.direction, miss))), -1.f);
    const float distance = t_length(correction);
    if (distance >= limits.lock_distance) {
        const float half_dimension = std::fma(limits.deck_dimensions[1], 0.5f, limits.deck_dimensions[0] * 0.5f);
        correction = scale(correction, std::fma(-limits.tip_scalar, half_dimension, distance) / distance);
    }
    const V original = prediction.request.trajectory.velocity;
    const V adjusted = madd(correction, reciprocal(candidate.time), original);
    const float angle = dot3(original, original) * dot3(adjusted, adjusted) > fb(0x38d1b717u) ? t_angle_between(original, adjusted) : 0.f;
    if (angle > limits.maximum_adjust_angle * fb(0x3c8efa35u)) return std::nullopt;
    return correction;
}

// ================================================================ foot_ik/math.rs interpolate
namespace {
float fk_reciprocal(float value, int refinements) {
    float inverse = anim::input::reciprocal_estimate(value);
    for (int i = 0; i < refinements; ++i) {
        const float error = std::fma(-inverse, value, 1.f);
        inverse = std::fma(inverse, error, inverse);
    }
    return inverse;
}
float fk_length(const V& value) {
    const float squared = dot3(value, value);
    const float result = squared * reference::inverse_length_squared(squared, 2);
    return squared == 0.f ? 0.f : result;
}
V fk_normalize(const V& value) { return scale(value, reference::inverse_length_squared(dot3(value, value), 2)); }
V half_turn_axis(const Frame4& rotation) {
    std::size_t selected;
    if (rotation[0][0] > rotation[1][1]) selected = rotation[0][0] > rotation[2][2] ? 0 : 2;
    else selected = rotation[1][1] > rotation[2][2] ? 1 : 2;
    V axis{};
    for (std::size_t lane = 0; lane < 3; ++lane) {
        if (lane == selected) {
            const float diagonal = 1.f + rotation[selected][selected];
            axis[lane] = diagonal * diagonal;
        } else {
            axis[lane] = rotation[selected][lane] + rotation[lane][selected];
        }
    }
    axis[3] = axis[0];
    return fk_normalize(axis);
}
std::pair<V, float> rotation_axis_angle(const Frame4& rotation) {
    const V skew{rotation[1][2] - rotation[2][1], rotation[2][0] - rotation[0][2], rotation[0][1] - rotation[1][0], 0.f};
    const float sine_twice = fk_length(skew);
    const float cosine_twice = ((rotation[0][0] + rotation[1][1]) + rotation[2][2]) - 1.f;
    V axis{};
    if (sine_twice > 0.f) {
        const float inverse = fk_reciprocal(sine_twice, 2) * 1.f;
        axis = scale(skew, inverse);
    }
    const float ratio = std::fma(sine_twice, fk_reciprocal(cosine_twice, 1), 0.f);
    float angle = anim::input::native_atan(ratio);
    if (cosine_twice < 0.f) angle += std::copysign(fb(0x40490FDBu), sine_twice);
    if (cosine_twice == 0.f) angle = std::copysign(fb(0x3FC90FDBu), sine_twice);
    if (sine_twice <= fb(0x00200000u) && cosine_twice <= 0.f) axis = half_turn_axis(rotation);
    return {axis, angle};
}
Frame4 axis_rotation(const V& axis, float angle) {
    const auto [sine, cosine] = native_sin_cos(angle);
    const float complement = 1.f - cosine;
    const float x = axis[0], y = axis[1], z = axis[2];
    const float sx = sine * x, sy = sine * y, sz = sine * z;
    const float tx = complement * x, ty = complement * y, tz = complement * z;
    const float xx = std::fma(tx, x, cosine);
    const float yy = std::fma(ty, y, cosine);
    const float zz = std::fma(tz, z, cosine);
    const float xy_positive = std::fma(tx, y, sz);
    const float xy_negative = ty * x - sz;
    const float xz_positive = std::fma(tz, x, sy);
    const float xz_negative = tx * z - sy;
    const float yz_positive = std::fma(ty, z, sx);
    const float yz_negative = tz * y - sx;
    return Frame4{V{xx, xy_positive, xz_negative, xx}, V{xy_negative, yy, yz_positive, xy_negative},
                  V{xz_positive, yz_negative, zz, xz_positive}, V{}};
}
} // namespace
std::pair<Frame4, float> interpolate_native(const Frame4& a, const Frame4& b, float weight) {
    if (weight >= 1.f) return {b, 0.f};
    Frame4 relative{V{1.f, 0.f, 0.f, 0.f}, V{0.f, 1.f, 0.f, 0.f}, V{0.f, 0.f, 1.f, 0.f}, V{0.f, 0.f, 0.f, 1.f}};
    for (std::size_t column = 0; column < 3; ++column)
        for (std::size_t lane = 0; lane < 4; ++lane) {
            const float x = a[0][column] * b[0][lane];
            const float y = std::fma(a[1][column], b[1][lane], x);
            relative[column][lane] = std::fma(a[2][column], b[2][lane], y);
        }
    const auto [axis, angle] = rotation_axis_angle(relative);
    if (weight <= 0.f) return {a, angle};
    Frame4 output{V{1.f, 0.f, 0.f, 0.f}, V{0.f, 1.f, 0.f, 0.f}, V{0.f, 0.f, 1.f, 0.f}, V{0.f, 0.f, 0.f, 1.f}};
    if (angle < fb(0x3D0EFA35u)) {
        for (std::size_t column = 0; column < 3; ++column) {
            V v{};
            for (std::size_t lane = 0; lane < 4; ++lane) v[lane] = std::fma(b[column][lane] - a[column][lane], weight, a[column][lane]);
            output[column] = fk_normalize(v);
        }
    } else {
        const Frame4 rotation = axis_rotation(axis, angle * weight);
        for (std::size_t column = 0; column < 3; ++column)
            for (std::size_t lane = 0; lane < 4; ++lane) {
                const float x = a[column][0] * rotation[0][lane];
                const float y = std::fma(a[column][1], rotation[1][lane], x);
                output[column][lane] = std::fma(a[column][2], rotation[2][lane], y);
            }
    }
    for (std::size_t lane = 0; lane < 4; ++lane) output[3][lane] = std::fma(b[3][lane] - a[3][lane], weight, a[3][lane]);
    return {output, angle - angle * weight};
}

// ================================================================ grind_forces.rs
namespace forces {
namespace {
float f_length(const V& v) {
    const float square = dot3(v, v);
    if (square == 0.f) return 0.f;
    return square * reference::inverse_length_squared(square, 2);
}
float f_reciprocal(float value) {
    float inverse = 1.f / value;
    for (int i = 0; i < 2; ++i) {
        const float correction = std::fma(-inverse, value, 1.f);
        inverse = std::fma(inverse, correction, inverse);
    }
    return inverse;
}
V signed_v(const V& v, bool positive) { return positive ? v : scale(v, -1.f); }
V f_rotate(const V& axis, const V& value, float angle) {
    const auto [sine, cosine] = native_sin_cos(angle * 0.5f);
    const V q = scale(axis, sine);
    const V first = cross4(q, value);
    V inner{};
    for (int i = 0; i < 4; ++i) inner[i] = std::fma(cosine, value[i], first[i]);
    const V second = cross4(q, inner);
    V out{};
    for (int i = 0; i < 4; ++i) out[i] = std::fma(2.f, second[i], value[i]);
    return out;
}
Frame4 orthonormal(const Frame4& input) {
    Frame4 output{};
    for (int axis = 2; axis >= 0; --axis) {
        V value = input[axis];
        for (int previous = 2; previous > axis; --previous)
            value = sub(value, scale(output[previous], dot3(output[previous], input[axis])));
        output[axis] = scale(value, reference::inverse_length_squared(dot3(value, value), 2));
    }
    return output;
}
Frame4 truck(const OrientationInput& i) {
    const float yaw = i.yaw_1504 * -0.68f;
    V forward = i.board[2];
    if (std::fabs(yaw) > 0.f) forward = f_rotate(i.normal, forward, yaw);
    V right = cross4(i.normal, forward);
    const float m = f_length(right);
    if (m <= 0.001f) return i.board;
    right = scale(right, f_reciprocal(m));
    V up = cross4(forward, right);
    const float pitch = (i.switched ? -i.pitch_1508 : i.pitch_1508) * 0.68f;
    if (std::fabs(pitch) > 0.f) {
        forward = f_rotate(right, forward, pitch);
        up = cross4(forward, right);
    }
    return {right, up, forward, i.board[3]};
}
} // namespace

std::optional<V> lateral_pin(const Frame4& board, const V& point, const V& across, const V& velocity, float strength,
                             float forward_offset, float up_offset, bool forward_selected, float slope_multiplier) {
    const V direction = forward_selected ? board[2] : scale(board[2], -1.f);
    V reference_point{};
    for (int i = 0; i < 4; ++i) reference_point[i] = std::fma(direction[i], forward_offset, board[3][i]) - board[1][i] * up_offset;
    const V force = scale(across, dot3(sub(point, reference_point), across) * strength);
    const float length = f_length(force);
    if (!(length > 0.f)) return std::nullopt;
    const V axis = scale(force, f_reciprocal(length));
    const V damping = scale(axis, strength * fb(0x3e083127u) * dot3(velocity, axis));
    return scale(sub(force, damping), slope_multiplier);
}
V friction(const V& velocity, const V& grind_normal, const V& support, float time_multiplier, bool flagged_surface,
           float surface_multiplier, std::uint32_t geometry_kind, const std::array<float, 3>& strengths) {
    const V tangent_velocity = sub(velocity, scale(grind_normal, dot3(velocity, grind_normal)));
    const float speed = f_length(tangent_velocity);
    if (speed <= 0.001f) return V{};
    const float strength = strengths[geometry_kind == 0 ? 0 : geometry_kind == 1 ? 1 : 2];
    const float load = std::fmax(support[1], 0.f);
    const float surface_flag_multiplier = flagged_surface ? 1.9f : 1.f;
    const float multiplier =
        load / speed * time_multiplier * surface_flag_multiplier * surface_multiplier * strength * fb(0xbef5c28fu);
    return scale(tangent_velocity, multiplier);
}
bool friction_applies(const V& velocity, const V& normal) {
    const V planar = sub(velocity, scale(normal, dot3(velocity, normal)));
    return f_length(planar) > 0.001f;
}
float material_multiplier(std::uint32_t material) {
    switch (material) {
    case 2: case 13: return 1.7f;
    case 3: return 2.6f;
    case 4: return 0.6f;
    case 5: return 4.f;
    case 6: return 5.f;
    default: return 1.3f;
    }
}
float pin_slope(const V& normal, const V& upmost_normal, float gravity_relief, const PointGraph<4>& pin_vs_slope) {
    return gravity_relief > 0.f ? 1.f : pin_vs_slope.evaluate(dot3(normal, upmost_normal));
}
std::optional<V> pin(const V& normal, float gravity_relief) {
    if (!(gravity_relief > 0.f)) return std::nullopt;
    V force = scale(normal, -40.f);
    force[1] = 0.f;
    return force;
}
std::optional<V> coping(const V& upmost, const V& velocity, float gravity_relief) {
    if (gravity_relief > 0.f && dot3(upmost, velocity) < 0.f) return V{0.f, 120.f, 0.f, 0.f};
    return std::nullopt;
}
std::optional<V> exit_lean(const V& high_side, float angle_1500, const PointGraph<4>& graph) {
    if (angle_1500 > 0.f) return scale(high_side, graph.evaluate(angle_1500) * -65.f);
    return std::nullopt;
}
V truck_compensation(const V& normal, float pitch_1508) { return scale(normal, std::fabs(pitch_1508) * -600.f); }

OrientationTarget orientation_target(std::uint32_t family, const OrientationInput& i) {
    Frame4 frame;
    if (family == 0 && std::fabs(i.pitch_1508) <= 0.12f) {
        const V forward = signed_v(i.direction, dot3(i.direction, i.board[2]) > 0.f);
        frame = {cross4(i.normal, forward), i.normal, forward, i.board[3]};
    } else if (family == 0 || family == 3) {
        frame = truck(i);
    } else if (family == 1 || family == 5) {
        const V right = signed_v(i.direction, dot3(i.direction, i.board[0]) > 0.f);
        const V up = family == 5 ? scale(i.normal, -1.f) : i.normal;
        frame = {right, up, cross4(right, up), i.board[3]};
    } else if (family == 2 || family == 4) {
        const V across = cross4(i.direction, i.normal);
        const V axis = signed_v(i.direction, !(dot3(across, sub(i.board[3], i.point)) > 0.f));
        // Original 822F8618 / 822F8614, 20 / 42 degrees expressed in radians.
        const float angle = fb(family == 4 ? 0x3f3ba866u : 0x3eb2b8c3u);
        const V up = f_rotate(axis, i.normal, angle);
        const V right = signed_v(i.direction, dot3(i.direction, i.board[0]) > 0.f);
        frame = {right, up, cross4(right, up), i.board[3]};
    } else {
        throw std::runtime_error("Unknown physical grind family");
    }
    return {frame, family == 0 ? 0.f : 0.09f};
}
Frame4 orientation_blend(const Frame4& current, const Frame4& target) {
    return interpolate_native(orthonormal(current), orthonormal(target), 0.1f).first;
}
std::array<float, 3> noise_angles(float speed, float amount, const std::array<std::uint32_t, 3>& samples) {
    const float speed_factor = std::fmin(speed * 0.5f, 1.f);
    const float amplitude = speed_factor * amount * 0.06f;
    const float width = amplitude * 2.f;
    std::array<float, 3> out{};
    for (std::size_t k = 0; k < 3; ++k) {
        const float unit = static_cast<float>(samples[k] % 100000u) * 0.00001f;
        out[k] = std::fma(unit, width, -amplitude);
    }
    return out;
}
Frame4 noise_apply(const Frame4& frame, float speed, float amount, const std::array<std::uint32_t, 3>& samples) {
    const auto [x, y, z] = noise_angles(speed, amount, samples);
    const auto [sx, cx] = native_sin_cos(x);
    const auto [sy, cy] = native_sin_cos(y);
    const auto [sz, cz] = native_sin_cos(z);
    const float sx_cz = sx * cz;
    const float cx_sz = cx * sz;
    const float cx_cz = cx * cz;
    const float sx_sz = sx * sz;
    const std::array<std::array<float, 3>, 3> columns{
        std::array<float, 3>{cy * cz, cy * sz, -sy},
        std::array<float, 3>{sy * sx_cz - cx_sz, std::fma(sy, sx_sz, cx_cz), cy * sx},
        std::array<float, 3>{std::fma(sy, cx_cz, sx_sz), sy * cx_sz - sx_cz, cy * cx}};
    Frame4 result = frame;
    for (std::size_t column = 0; column < 3; ++column) {
        const auto& v = columns[column];
        for (std::size_t lane = 0; lane < 4; ++lane)
            result[column][lane] = std::fma(v[2], frame[2][lane], std::fma(v[1], frame[1][lane], v[0] * frame[0][lane]));
    }
    return result;
}
std::vector<V> slide_control(Slide slide, const SlideInput& input) {
    const float offset = dot3(sub(input.position, input.point), input.across);
    const V inward = scale(input.across, offset > 0.f ? -1.f : 1.f);
    if (input.preparing_jump) {
        if (std::fabs(offset) > 0.12f) return {scale(inward, input.inward_scale != 1.f ? 201.f * input.inward_scale : 201.f)};
        return {};
    }
    const float translation_strength = slide == Slide::Boardslide ? 25.f : (1.f - std::fabs(offset) * 6.25f) * 40.f;
    const V translate = scale(input.across, input.translation_2796 * translation_strength);
    if (input.geometry_kind == 2) return {translate};
    const V perpendicular = sub(input.velocity, scale(input.direction, dot3(input.velocity, input.direction)));
    if (std::fabs(offset) > 0.16f) {
        std::vector<V> out{scale(inward, input.inward_scale != 1.f ? 10.f * input.inward_scale : 10.f)};
        if (dot3(inward, perpendicular) < 0.f) {
            V stop = scale(perpendicular, -(input.total_mass_2660 * input.update_frequency));
            stop[1] = 0.f;
            out.push_back(stop);
        }
        return out;
    }
    V damping = scale(perpendicular, -20.f);
    damping[1] = 0.f;
    return {translate, damping};
}
std::optional<V> release_force(const ReleaseInput& input) {
    const V outward = input.force_across || input.geometry_kind == 0
                          ? scale(input.across, dot3(input.across, sub(input.position, input.point)) > 0.f ? 1.f : -1.f)
                          : scale(input.high_side, -1.f);
    if (!(dot3(input.velocity, outward) < input.speed_limit)) return std::nullopt;
    const V lateral = scale(outward, input.strength);
    if (!input.enable_lift) return lateral;
    const float upward = std::fmax(input.normal[1], 0.f) * input.lift;
    V out{};
    for (int i = 0; i < 4; ++i) out[i] = std::fma(input.normal[i], upward, lateral[i]);
    return out;
}
LaunchOutput launch(Jumper jumper, const LaunchInput& input) {
    const JumpGeometry geometry = jumper.geometry;
    V normal = geometry.normal;
    V candidate{};
    if (jumper.family == 2 || jumper.family == 4) {
        const V across = cross4(normal, geometry.direction);
        const V outward = dot3(across, sub(input.position_112, geometry.point)) > 0.f ? across : scale(across, -1.f);
        const float amount = jumper.family == 4 ? -0.1093f : 0.291f;
        for (int i = 0; i < 4; ++i) candidate[i] = normal[i] + outward[i] * amount;
    } else {
        for (int i = 0; i < 4; ++i) candidate[i] = std::fma(geometry.upmost[i], 0.5f, normal[i] * 0.5f);
    }
    const float m = f_length(candidate);
    if (m > 0.1f) normal = scale(candidate, f_reciprocal(m));
    const V planar = sub(input.velocity_400, scale(normal, dot3(input.velocity_400, normal)));
    const float vertical = input.vertical_jump * 1.03f;
    V base{};
    for (int i = 0; i < 4; ++i) base[i] = std::fma(normal[i], vertical, planar[i]);
    const V across = cross4(geometry.direction, normal);
    float balance = input.balance_2800;
    const bool low_energy = jumper.energy < 0.31f;
    if (low_energy) {
        if (balance < 0.f) {
            if (balance - -0.42f >= 0.f) balance = -0.42f;
        } else if (balance > 0.f) {
            if (!(balance - 0.42f >= 0.f)) balance = 0.42f;
        } else {
            balance = dot3(sub(input.position_112, input.current_point_1120), across) > 0.f ? 0.42f : -0.42f;
        }
        jumper.cooldown = 10;
    }
    const float side = geometry.geometry_kind != 0 ? input.geometry_side_jump : 0.f;
    V lateral = sub(scale(across, balance * 1.8f), scale(geometry.high_side, side));
    const float lm = f_length(lateral);
    if (lm > 1.8f) lateral = scale(lateral, 1.8f / lm);
    V velocity{};
    for (int i = 0; i < 4; ++i) velocity[i] = base[i] + lateral[i];
    jumper.launched = true;
    const float energy = jumper.energy - 0.6f;
    jumper.energy = -energy >= 0.f ? 0.f : energy;
    return {velocity, jumper, low_energy ? 0x02000000u : 0u};
}
} // namespace forces

} // namespace skate3::viewer::reference::grind
