#include "skate3/anim/playback_tree.hpp"
#include <algorithm>
#include <bit>
#include <cfloat>
#include <cmath>
#include <stdexcept>

namespace skate3::anim {
namespace {
float as_float(std::uint32_t w) { return std::bit_cast<float>(w); }
std::uint32_t bits(float f) { return std::bit_cast<std::uint32_t>(f); }
std::uint32_t lane_word(const AttributePayload& p, std::size_t i, const char* what) {
    if (!p[i]) throw std::runtime_error(what);
    return *p[i];
}
std::span<const std::size_t> numeric_lanes(std::uint8_t kind) {
    static constexpr std::size_t scalar[] = {0}, vector[] = {0, 1, 2, 3}, six[] = {5};
    switch (kind) {
    case 0: case 2: return scalar;
    case 1: return vector;
    case 3: return six;
    default: return {};
    }
}
template <class... F> struct Overload : F... { using F::operator()...; };
template <class... F> Overload(F...) -> Overload<F...>;
} // namespace

// ---- names ----
AttributeName encode_name(std::string_view text) {
    AttributeName name;
    std::size_t position = 0;
    while (position < 30 && position < text.size() && text[position] != 0) {
        std::uint32_t weight = 79235168u; // 38^5, exactly the native first weight.
        const std::size_t word = position / 6;
        int count = 0;
        while (count < 6 && position < text.size() && text[position] != 0) {
            const int byte = static_cast<int>(static_cast<signed char>(text[position]));
            const int digit = byte >= 97 ? byte - 86 : byte > 90 ? byte - 58 : byte > 57 ? byte - 54 : byte - 47;
            name.words[word] += static_cast<std::uint32_t>(digit) * weight; // wrapping word arithmetic
            weight /= 38;
            ++count;
            ++position;
        }
    }
    return name;
}

// ---- attributes ----
void AnimationAttribute::copy_from(const AnimationAttribute& source) {
    kind = source.kind;
    name = source.name;
    begin_time = source.begin_time;
    end_time = source.end_time;
    status = source.status;
    sequence_id = source.sequence_id;
    const std::size_t lanes = kind == 0 || kind == 2 ? 1 : kind == 1 ? 4 : kind == 3 ? 6 : 0;
    for (std::size_t i = 0; i < lanes; ++i) payload[i] = source.payload[i];
}
AnimationAttribute MotionGraphAttribute::to_animation() const {
    AnimationAttribute a;
    a.payload[0] = bits(value);
    a.name = name;
    a.status = 6;
    a.kind = 0;
    return a;
}
void SettableAttributes::set(const SettableAttribute& attribute) {
    for (auto& entry : entries_)
        if (entry.name == attribute.name && entry.sequence_id == attribute.sequence_id) {
            entry = attribute;
            return;
        }
    entries_.push_back(attribute);
}
void AttributeMirror::apply(AnimationAttribute& attribute) const {
    if (attribute.kind == 1) {
        attribute.payload[0] = lane_word(attribute.payload, 0, "Uninitialized mirrored vector attribute") ^ 0x80000000u;
    } else if (attribute.kind == 3) {
        AttributeName bone;
        for (std::size_t i = 0; i < 5; ++i) bone.words[i] = lane_word(attribute.payload, i, "Uninitialized mirrored bone reference");
        const auto found = std::find_if(pairs.begin(), pairs.end(), [&](const auto& p) { return p.first == bone; });
        if (found == pairs.end()) throw std::runtime_error("Animation event bone is absent from its hierarchy");
        for (std::size_t i = 0; i < 5; ++i) attribute.payload[i] = found->second.words[i];
    }
}
void blend_attribute(AnimationAttribute& left, const AnimationAttribute& right, float weight) {
    const float left_weight = 1.f - weight;
    if (left.status & 2) {
        left.begin_time = -1.f;
        left.end_time = -1.f;
    } else {
        // Time fields use separate multiply/add instructions, not fused math.
        left.begin_time = right.begin_time * weight + left.begin_time * left_weight;
        left.end_time = right.end_time * weight + left.end_time * left_weight;
    }
    for (const auto i : numeric_lanes(left.kind)) {
        const float l = as_float(lane_word(left.payload, i, "Uninitialized blended attribute payload"));
        const float r = as_float(lane_word(right.payload, i, "Uninitialized blended attribute payload"));
        left.payload[i] = bits(std::fma(r, weight, l * left_weight));
    }
}
void scale_attribute(AnimationAttribute& attribute, float weight) {
    if (attribute.status & 2) {
        attribute.begin_time = -1.f;
        attribute.end_time = -1.f;
    } else {
        attribute.begin_time *= weight;
        attribute.end_time *= weight;
    }
    for (const auto i : numeric_lanes(attribute.kind))
        attribute.payload[i] = bits(as_float(lane_word(attribute.payload, i, "Uninitialized weighted attribute")) * weight);
}
void add_weighted_attribute(AnimationAttribute& left, const AnimationAttribute& right, float weight) {
    if (!(left.status & 2)) {
        left.begin_time += right.begin_time * weight;
        left.end_time += right.end_time * weight;
    }
    for (const auto i : numeric_lanes(left.kind)) {
        const float a = as_float(lane_word(left.payload, i, "Uninitialized weighted attribute"));
        const float b = as_float(lane_word(right.payload, i, "Uninitialized weighted attribute"));
        left.payload[i] = bits(std::fma(b, weight, a));
    }
}
std::vector<AnimationAttribute> intersect_attributes(std::vector<AnimationAttribute> left,
                                                     std::span<const AnimationAttribute> right, float weight) {
    // Forward-only intersection retaining left order/metadata (82D161B0).
    std::vector<AnimationAttribute> result;
    std::size_t next = 0;
    for (auto& attribute : left) {
        while (next < right.size() && right[next].name < attribute.name) ++next;
        if (next >= right.size()) break;
        if (right[next].name == attribute.name) {
            blend_attribute(attribute, right[next], weight);
            result.push_back(attribute);
        }
    }
    return result;
}

// ---- clock ----
void ClipClock::set_time(float t) {
    time = t;
    previous_time = t;
    loops_since_evaluation = 0;
}
void ClipClock::set_speed(float new_speed) {
    // Preserve the native multiply/divide order when changing playback rate.
    const float new_rate = base_speed * new_speed;
    const float old_rate = speed * base_speed;
    const float frames_per_second = fps * base_speed;
    const float inverse_new_rate = 1.f / new_rate;
    time = (time * old_rate) * inverse_new_rate;
    previous_time = (previous_time * old_rate) * inverse_new_rate;
    length = (frames - 1.f) / (frames_per_second * new_speed);
    speed = new_speed;
}
float ClipClock::sample_time() const { return length - time >= 0.f ? time : length; }
void ClipClock::advance(float delta_seconds, float phase, AdvanceResult& result) {
    if (phase_controlled) {
        previous_time = time;
        const float lower = -phase >= 0.f ? 0.f : phase;
        const float p = 1.f - lower >= 0.f ? lower : 1.f;
        time = length * p;
        loops_since_evaluation = time < previous_time ? 1u : 0u;
        return; // the native phase branch does not touch the AdvanceResult fields
    }
    time += delta_seconds;
    result.remaining_before_wrap = length - time;
    if (!(time > length)) {
        result.crossed_end = false;
    } else if (looping) {
        if (!(length > 0.f) || !std::isfinite(time)) throw std::runtime_error("invalid looping clip clock");
        while (time > length) {
            result.crossed_end = true;
            result.overshoot = time - length;
            const float next = time - length;
            if (!(next < time)) throw std::runtime_error("clip clock cannot advance at this precision");
            time = next;
            ++loops_since_evaluation;
        }
    } else {
        result.crossed_end = true;
        result.overshoot = time - length;
    }
}
void ClipClock::commit_evaluation() {
    previous_time = time;
    loops_since_evaluation = 0;
}
std::uint8_t ClipClock::attribute_status(float begin, float end) const {
    if (begin == -1.f) return 6;
    const float b = length * begin, e = length * end;
    const bool intersects = loops_since_evaluation == 0 ? (e > previous_time && b <= time) : (e > previous_time || b <= time);
    if (!intersects) return 17;
    if (time < b || time > e) return 9;
    return 5;
}

// ---- clip ----
PlaybackClip::PlaybackClip(float frames, float fps, float base_speed, std::uint32_t flags, std::vector<PlaybackClipAttribute> attrs)
    : attributes(std::move(attrs)) {
    clock.frames = frames;
    clock.fps = fps;
    clock.base_speed = base_speed;
    clock.speed = 1.f;
    clock.length = (frames - 1.f) / ((1.f * base_speed) * fps);
    clock.looping = (flags & 0x10000000u) != 0;
    clock.phase_controlled = (flags & 0x40000000u) != 0;
}
std::vector<AnimationAttribute> PlaybackClip::attribute_list(std::uint32_t mask) const {
    // The untimed bulk path passes status 4, unlike GetAttributeStatus's status 6.
    std::vector<AnimationAttribute> output;
    for (const auto& a : attributes) {
        const std::uint8_t status = a.begin == -1.f ? 4 : clock.attribute_status(a.begin, a.end);
        if (a.begin != -1.f && (((mask & 0x1cu & status) == 0) || ((mask & 3u & status) == 0))) continue;
        output.push_back(materialize(a, status));
    }
    return output;
}
std::optional<AnimationAttribute> PlaybackClip::attribute(const AttributeName& name, std::uint32_t mask) const {
    // 82D25CA0 uses status 6 for untimed records and returns the first valid match.
    for (const auto& a : attributes) {
        if (a.name != name) continue;
        const std::uint8_t status = clock.attribute_status(a.begin, a.end);
        if (((mask & 0x1cu & status) == 0) || ((mask & 3u & status) == 0)) continue;
        return materialize(a, status);
    }
    return std::nullopt;
}
AnimationAttribute PlaybackClip::materialize(const PlaybackClipAttribute& a, std::uint8_t status) const {
    AnimationAttribute out;
    const std::size_t lanes = a.kind == 0 ? 1 : a.kind == 1 ? 4 : a.kind == 3 ? 6 : 0;
    if (a.payload.size() < lanes) throw std::runtime_error("Truncated clip attribute payload");
    for (std::size_t i = 0; i < lanes; ++i) out.payload[i] = a.payload[i];
    if (a.kind == 2) {
        // The source multiplies time*fps*playback_speed; base_speed is not a factor here.
        const float frame = (clock.time * clock.fps) * clock.speed;
        out.payload[0] = bits(sample_curve(a.payload, frame));
    }
    out.name = a.name;
    out.kind = a.kind;
    out.status = status;
    out.sequence_id = -1;
    out.begin_time = (status & 2) ? -1.f : a.begin * clock.length;
    out.end_time = (status & 2) ? -1.f : a.end * clock.length;
    return out;
}
float sample_curve(std::span<const std::uint32_t> words, float time) {
    if (words.size() < 2) throw std::runtime_error("Missing animation curve count");
    const std::size_t count = words[1];
    if (count == 0 || count > (words.size() - 2) / 2) throw std::runtime_error("Truncated/empty animation curve");
    const auto point = [&](std::size_t i) { return std::pair{as_float(words[2 + 2 * i]), as_float(words[3 + 2 * i])}; };
    std::size_t low = 0, high = count - 1;
    auto [low_x, low_y] = point(low);
    auto [high_x, high_y] = point(high);
    if (!(time > low_x)) return low_y;
    if (!(time < high_x)) return high_y;
    while (!(low_x > high_x)) {
        const std::size_t middle = (low + high) / 2;
        const auto [x, y] = point(middle);
        if (time > x) {
            low = middle + 1;
            if (low >= count) throw std::runtime_error("Malformed animation curve search bounds");
            std::tie(low_x, low_y) = point(low);
        } else if (time < x) {
            if (middle == 0) throw std::runtime_error("Malformed animation curve search bounds");
            high = middle - 1;
            std::tie(high_x, high_y) = point(high);
        } else {
            return y;
        }
    }
    const float slope = (low_y - high_y) / (low_x - high_x);
    return std::fma(slope, time - high_x, high_y);
}

// ---- TreeBox ----
TreeBox::TreeBox(PlaybackTree tree) : ptr_(std::make_unique<PlaybackTree>(std::move(tree))) {}
TreeBox::TreeBox(const TreeBox& other) : ptr_(other.ptr_ ? std::make_unique<PlaybackTree>(*other.ptr_) : nullptr) {}
TreeBox& TreeBox::operator=(const TreeBox& other) {
    if (this != &other) ptr_ = other.ptr_ ? std::make_unique<PlaybackTree>(*other.ptr_) : nullptr;
    return *this;
}
TreeBox::~TreeBox() = default;

// ---- PhaseBlend ----
PhaseBlend::PhaseBlend(AttributeName param, std::vector<PlaybackTree> kids) : parameter(param), children(std::move(kids)) {
    if (children.size() < 2) throw std::runtime_error("PhaseBlend requires at least two authored children");
    length = children[0].length();
    for (std::size_t i = 0; i < children.size(); ++i) order.push_back(i);
    values.assign(children.size(), 0.f);
    parameter_value = FLT_MAX;
}
void PhaseBlend::set_time(float t) {
    const float p = t / length;
    children[left].set_time(children[left].length() * p);
    children[right].set_time(children[right].length() * p);
    time = t;
}
float PhaseBlend::phase() const { return time / (-length >= 0.f ? 1.f : length); }
void PhaseBlend::update_length(float p) {
    length = std::fma(children[right].length(), weight, children[left].length() * (1.f - weight));
    set_time(length * p);
}
void PhaseBlend::set_speed(float speed) {
    const float p = phase();
    for (const auto i : order) children[i].set_speed(speed);
    update_length(p);
}
void PhaseBlend::advance(float dt, float p, AdvanceResult& property) {
    const float left_length = children[left].length();
    const float right_length = children[right].length();
    const float fraction = dt / length;
    children[left].advance(fraction * left_length, p, property);
    AdvanceResult discarded;
    children[right].advance(fraction * right_length, p, discarded);
    const float inverse_left = 1.f / left_length;
    time = (children[left].time() * inverse_left) * length;
    property.remaining_before_wrap = (property.remaining_before_wrap * inverse_left) * length;
    property.overshoot = (inverse_left * length) * property.overshoot;
}
bool PhaseBlend::set_attributes(std::span<const SettableAttribute> attributes) {
    bool changed = false;
    for (const auto i : order) changed |= children[i].set_attributes(attributes);
    for (const auto& a : attributes)
        if (a.name == parameter) {
            if (a.normalized != normalized || !(std::fabs(a.value - parameter_value) < std::bit_cast<float>(0x38d1b717u))) {
                parameter_value = a.value;
                normalized = a.normalized;
                changed = true;
            }
            break;
        }
    if (!changed) return false;
    for (const auto i : order) {
        auto attribute = MotionGraphAttribute{parameter, 0.f}.to_animation();
        // Native ignores success; partial nested output stays, a complete miss keeps zero.
        children[i].query_attribute(parameter, 15, attribute);
        values[i] = as_float(lane_word(attribute.payload, 0, "Uninitialized PhaseBlend parameter"));
    }
    for (std::size_t end = order.size() - 1; end >= 1; --end) {
        for (std::size_t i = 0; i < end; ++i)
            if (values[order[i + 1]] < values[order[i]]) std::swap(order[i], order[i + 1]);
        if (end == 1) break;
    }
    const float minimum = values[order.front()], maximum = values[order.back()];
    const float target = normalized ? std::fma(maximum - minimum, parameter_value, minimum) : parameter_value;
    std::size_t low = 0, count = order.size();
    while (count != 0) {
        const std::size_t step = count / 2, middle = low + step;
        if (values[order[middle]] < target) {
            low = middle + 1;
            count -= step + 1;
        } else {
            count = step;
        }
    }
    const std::size_t upper = std::clamp<std::size_t>(low, 1, order.size() - 1);
    const std::size_t l = order[upper - 1], r = order[upper];
    const float lower_value = values[l], upper_value = values[r];
    const float delta = upper_value - lower_value;
    const float lower = lower_value - target >= 0.f ? lower_value : target;
    const float clamped = upper_value - lower >= 0.f ? lower : upper_value;
    const float w = (clamped - lower_value) / (delta == 0.f ? 1.f : delta);
    const float low_w = -w >= 0.f ? 0.f : w;
    weight = 1.f - low_w >= 0.f ? low_w : 1.f;
    const float p = phase();
    left = l;
    right = r;
    update_length(p);
    return true;
}
std::vector<AnimationAttribute> PhaseBlend::attributes(std::uint32_t mask) const {
    if (weight < cull_threshold) return children[left].attributes(mask);
    if (weight > 1.f - cull_threshold) return children[right].attributes(mask);
    return intersect_attributes(children[left].attributes(mask), children[right].attributes(31), weight);
}
bool PhaseBlend::query_attribute(const AttributeName& name, std::uint32_t mask, AnimationAttribute& output) const {
    if (weight < cull_threshold) return children[left].query_attribute(name, mask, output);
    if (weight > 1.f - cull_threshold) return children[right].query_attribute(name, mask, output);
    const bool found_left = children[left].query_attribute(name, mask, output);
    auto other = MotionGraphAttribute{name, 0.f}.to_animation();
    const bool found_right = children[right].query_attribute(name, 31, other);
    if (found_left && found_right) {
        blend_attribute(output, other, weight);
        return true;
    }
    return false;
}
bool PhaseBlend::evaluate(const Evaluation& parameters, bool enabled, std::vector<PoseCommand>& output) {
    cull_threshold = parameters.cull_threshold;
    if (parameters.packed_phase_blend) {
        // DIAGNOSTIC: the packed-job slot 82D24F38 (not the pose path; see
        // research/ANIMATION_GRAPH.md): fixed .rdata window 0.3 (820D06C0) ..
        // 0.7 (821161AC), scale 822F8FF4 (40200001); the end-shaped value only
        // gates which children run, the emitted blend (82D21E28) uses the
        // rescaled t, the right child and the blend need weight above 0.
        const float lower = 0.3f - weight >= 0.f ? 0.3f : weight;
        const float clamped = 0.7f - lower >= 0.f ? lower : 0.7f;
        const float t = (clamped - 0.3f) * std::bit_cast<float>(0x40200001u);
        const float square = t * t;
        float gate = weight;
        if (!(t > 0.5f)) {
            if (left == order.front()) gate = std::fma(-t, 4.f, 4.f) * square; // fnmsubs 82D24FC4
        } else if (right == order.back()) {
            const float four = t * 4.f;
            gate = std::fma(8.f - four, square, -four) + 1.f; // fmsubs 82D24FFC, fadds
        }
        if (gate >= 1.f) return children[right].evaluate(parameters, enabled, output);
        const bool l = children[left].evaluate(parameters, enabled, output);
        if (!(weight > 0.f)) return l;
        const bool r = children[right].evaluate(parameters, enabled, output);
        if (l && r) output.push_back({.kind = PoseCommand::Kind::Blend, .weight = t});
        return l || r;
    }
    const float c = parameters.cull_threshold;
    const float lower = c - weight >= 0.f ? c : weight;
    const float upper = 1.f - c;
    const float clamped = upper - lower >= 0.f ? lower : upper;
    const float t = (clamped - c) / std::fma(-c, 2.f, 1.f);
    const float square = t * t;
    float w = weight;
    if (!(t > 0.5f) && left == order.front()) w = std::fma(-t, 4.f, 4.f) * square;
    else if (t > 0.5f && right == order.back()) {
        const float four = t * 4.f;
        w = std::fma(8.f - four, square, -four) + 1.f;
    }
    const bool l = children[left].evaluate(parameters, enabled && w < 1.f, output);
    const bool r = children[right].evaluate(parameters, enabled && w > 0.f, output);
    if (l && r) output.push_back({.kind = PoseCommand::Kind::Blend, .weight = w});
    return l || r;
}

// ---- BlendSpace ----
std::vector<float> Simplex::coordinates(std::span<const float> point) const {
    std::vector<float> out;
    for (std::size_t i = 0; i < children.size(); ++i) {
        const auto& anchor = vertices[(i + 1) % children.size()];
        float even = 0.f, odd = 0.f;
        const std::size_t pairs = point.size() / 2;
        for (std::size_t j = 0; j < pairs; ++j) {
            even = std::fma(normals[i][j * 2], point[j * 2] - anchor[j * 2], even);
            odd = std::fma(normals[i][j * 2 + 1], point[j * 2 + 1] - anchor[j * 2 + 1], odd);
        }
        float dot = even + odd;
        if (point.size() % 2 != 0) {
            const std::size_t j = point.size() - 1;
            dot += normals[i][j] * (point[j] - anchor[j]);
        }
        out.push_back(dot * scales[i]);
    }
    return out;
}
std::vector<float> Simplex::project(std::span<const float> point) const {
    auto matrix = vertices;
    std::vector<float> projected;
    for (const float target : point) {
        const std::size_t count = matrix.size() - 1;
        std::vector<std::vector<float>> sliced;
        bool done = false;
        for (std::size_t i = 0; i < count && !done; ++i)
            for (std::size_t j = i + 1; j < matrix.size(); ++j) {
                if (sliced.size() == count) { done = true; break; }
                const auto& a = matrix[i];
                const auto& b = matrix[j];
                if ((a[0] < target) == (b[0] < target)) continue;
                const float delta = b[0] - a[0];
                if (std::fabs(delta) <= std::bit_cast<float>(0x3727c5acu)) { // 8219B100
                    sliced.emplace_back(a.begin() + 1, a.end());
                    if (sliced.size() < count) sliced.emplace_back(b.begin() + 1, b.end());
                } else {
                    const float t = (target - a[0]) / delta;
                    std::vector<float> row;
                    for (std::size_t k = 1; k < a.size(); ++k) row.push_back(std::fma(b[k] - a[k], t, a[k]));
                    sliced.push_back(std::move(row));
                }
            }
        if (sliced.empty()) {
            std::size_t nearest = 0;
            float distance = FLT_MAX;
            for (std::size_t i = 0; i < matrix.size(); ++i) {
                const float d = (matrix[i][0] - target) * (matrix[i][0] - target);
                if (d < distance) { distance = d; nearest = i; }
            }
            projected.insert(projected.end(), matrix[nearest].begin(), matrix[nearest].end());
            break;
        }
        projected.push_back(target);
        while (sliced.size() < count) sliced.push_back(sliced.back());
        matrix = std::move(sliced);
    }
    return projected;
}
BlendSpace::BlendSpace(std::vector<AttributeName> params, std::vector<PlaybackTree> kids, std::vector<Simplex> s)
    : parameters(std::move(params)), children(std::move(kids)), simplexes(std::move(s)) {
    const std::size_t d = parameters.size();
    const auto bad_vec = [&](const std::vector<float>& v) {
        return v.size() != d || std::any_of(v.begin(), v.end(), [](float x) { return !std::isfinite(x); });
    };
    bool bad = d == 0 || d > 4 || children.size() < d + 1 || simplexes.empty();
    for (const auto& x : simplexes) {
        if (bad) break;
        bad = x.children.size() != d + 1 || x.vertices.size() != d + 1 || x.normals.size() != d + 1 || x.scales.size() != d + 1 ||
              std::any_of(x.children.begin(), x.children.end(), [&](std::size_t i) { return i >= children.size(); }) ||
              std::any_of(x.vertices.begin(), x.vertices.end(), bad_vec) || std::any_of(x.normals.begin(), x.normals.end(), bad_vec) ||
              std::any_of(x.scales.begin(), x.scales.end(), [](float v) { return !std::isfinite(v); });
    }
    if (bad) throw std::runtime_error("Invalid authored BlendSpace topology");
    weights.assign(d + 1, 0.f);
    weights[0] = 1.f;
    values.assign(d, 0.f);
}
float BlendSpace::length() const {
    float sum = 0.f;
    const auto& s = simplexes[current];
    for (std::size_t k = 0; k < s.children.size(); ++k) sum = std::fma(weights[k], children[s.children[k]].length(), sum);
    return sum;
}
void BlendSpace::set_time(float t) {
    const float p = t / length();
    for (const auto i : simplexes[current].children) children[i].set_time(p * children[i].length());
    // 82D24AB0 updates child clocks; the cached time is written by Advance.
}
void BlendSpace::set_speed(float speed) {
    for (auto& c : children) c.set_speed(speed);
}
void BlendSpace::advance(float dt, float p, AdvanceResult& property) {
    const float l = length();
    const auto& indices = simplexes[current].children;
    const std::size_t first = indices[0];
    const float first_length = children[first].length();
    for (std::size_t slot = 0; slot < indices.size(); ++slot) {
        auto& child = children[indices[slot]];
        AdvanceResult result;
        child.advance((child.length() * (1.f / l)) * dt, p, result);
        if (slot == 0) property = result;
    }
    const float scale = l / first_length;
    property.overshoot *= scale;
    property.remaining_before_wrap *= scale;
    time = children[first].time() * scale;
}
namespace {
void normalize(std::vector<float>& w) {
    float sum = 0.f;
    for (const float v : w) sum += v;
    if (!std::isfinite(sum) || sum <= 0.f) throw std::runtime_error("Degenerate BlendSpace weights");
    const float inverse = 1.f / sum;
    for (auto& v : w) v *= inverse;
}
} // namespace
bool BlendSpace::set_attributes(std::span<const SettableAttribute> attributes) {
    bool changed = false;
    for (const auto& a : attributes) {
        const auto it = std::find(parameters.begin(), parameters.end(), a.name);
        if (it == parameters.end()) continue;
        if (!std::isfinite(a.value)) throw std::runtime_error("Nonfinite BlendSpace parameter");
        values[static_cast<std::size_t>(it - parameters.begin())] = a.value;
        changed = true;
    }
    if (!changed) return false;
    std::optional<std::pair<std::size_t, std::vector<float>>> selected;
    float closest = FLT_MAX;
    for (std::size_t index = 0; index < simplexes.size(); ++index) {
        const auto& simplex = simplexes[index];
        auto w = simplex.coordinates(values);
        if (std::all_of(w.begin(), w.end(), [](float v) { return v >= 0.f; })) {
            selected.emplace(index, std::move(w));
            break;
        }
        w = simplex.coordinates(simplex.project(values));
        for (auto& v : w)
            if (v < 0.f) v = 0.f;
        normalize(w);
        float distance = 0.f;
        for (std::size_t j = 0; j < values.size(); ++j) {
            float projected = 0.f;
            for (std::size_t k = 0; k < simplex.vertices.size(); ++k) projected = std::fma(simplex.vertices[k][j], w[k], projected);
            distance = std::fma(projected - values[j], projected - values[j], distance);
        }
        if (distance < closest) {
            closest = distance;
            selected.emplace(index, std::move(w));
        }
    }
    if (!selected) throw std::runtime_error("BlendSpace has no finite projection");
    auto& [index, w] = *selected;
    for (auto& v : w) v = std::clamp(v, 0.f, 1.f);
    normalize(w);
    if (index != current) {
        const auto& old = children[simplexes[current].children[0]];
        const float p = old.time() / old.length();
        for (const auto i : simplexes[index].children) children[i].set_time(p * children[i].length());
        current = index;
    }
    weights = std::move(w);
    return true;
}
std::vector<AnimationAttribute> BlendSpace::attributes(std::uint32_t mask) const {
    const auto& indices = simplexes[current].children;
    auto output = children[indices[0]].attributes(mask);
    for (auto& a : output) scale_attribute(a, weights[0]);
    for (std::size_t slot = 1; slot < indices.size(); ++slot) {
        const auto right = children[indices[slot]].attributes(mask);
        std::size_t next = 0;
        std::vector<AnimationAttribute> combined;
        for (auto& a : output) {
            while (next < right.size() && right[next].name < a.name) ++next;
            if (next < right.size() && right[next].name == a.name) {
                add_weighted_attribute(a, right[next], weights[slot]);
                combined.push_back(a);
            }
        }
        output = std::move(combined);
    }
    return output;
}
bool BlendSpace::query_attribute(const AttributeName& name, std::uint32_t mask, AnimationAttribute& output) const {
    // 82D24580 indexes the first d+1 authored children directly (unlike GetAttributes).
    if (!children[0].query_attribute(name, mask, output)) return false;
    scale_attribute(output, weights[0]);
    for (std::size_t i = 1; i < weights.size(); ++i) {
        auto other = MotionGraphAttribute{name, 0.f}.to_animation();
        if (!children[i].query_attribute(name, 15, other)) return false;
        add_weighted_attribute(output, other, weights[i]);
    }
    return true;
}
bool BlendSpace::evaluate(const Evaluation& evaluation, bool enabled, std::vector<PoseCommand>& output) {
    if (!enabled) return false;
    for (const auto i : simplexes[current].children)
        if (!children[i].evaluate(evaluation, true, output)) throw std::runtime_error("BlendSpace child produced no pose");
    output.push_back({.kind = PoseCommand::Kind::WeightedBlend, .weights = weights});
    return true;
}

// ---- SelectionSpace ----
SelectionSpace::SelectionSpace(std::vector<SelectionParameter> p, std::vector<SelectionCandidate> c)
    : parameters(std::move(p)), candidates(std::move(c)) {
    if (parameters.size() > 10 || candidates.empty() ||
        std::any_of(candidates.begin(), candidates.end(), [&](const auto& x) { return x.values.size() != parameters.size(); }))
        throw std::runtime_error("Invalid native selection space dimensions");
    values.assign(parameters.size(), std::nullopt);
}
PlaybackTree* SelectionSpace::current() { return selected ? &candidates[*selected].tree : nullptr; }
const PlaybackTree* SelectionSpace::current() const { return selected ? &candidates[*selected].tree : nullptr; }
void SelectionSpace::set_time(float t) {
    requested_time = t;
    if (auto* c = current()) c->set_time(t);
}
void SelectionSpace::set_speed(float s) {
    speed = s;
    if (auto* c = current()) c->set_speed(s);
}
void SelectionSpace::select(std::span<const SettableAttribute> attributes) {
    for (const auto& a : attributes)
        for (std::size_t i = 0; i < parameters.size(); ++i)
            if (parameters[i].name == a.name) values[i] = a.value;
    if (selected) return;
    std::vector<float> v;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (!values[i]) throw std::runtime_error("SelectionSpace parameter " + std::to_string(i) + " has no source producer");
        v.push_back(*values[i]);
    }
    float best = FLT_MAX;
    std::optional<std::size_t> chosen;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const float d = selection_distance(parameters, v, candidates[i].values);
        if (d < best) {
            best = d;
            chosen = i;
        }
    }
    if (!chosen) throw std::runtime_error("SelectionSpace has no finite native minimum");
    // 82D26EE4..F88 resolves the first child record with the chosen name.
    for (std::size_t i = 0; i < candidates.size(); ++i)
        if (candidates[i].name == candidates[*chosen].name) {
            selected = i;
            break;
        }
}
bool SelectionSpace::set_attributes(std::span<const SettableAttribute> attributes) {
    select(attributes);
    if (auto* c = current()) {
        c->set_attributes(attributes);
        c->set_speed(speed);
    }
    return true;
}
float selection_distance(std::span<const SelectionParameter> parameters, std::span<const float> values, std::span<const float> candidate) {
    const auto delta = [](const SelectionParameter& p, float value, float c) {
        const float range = p.maximum - p.minimum;
        if (range > std::bit_cast<float>(0x37800000u)) {
            c /= range;
            value /= range;
        }
        if (p.mode == 1 && value > c) return (1.f - value) + c;
        if (p.mode == 2) {
            const float difference = std::fabs(value - c);
            const float wrapped = 1.f - difference;
            return difference - wrapped >= 0.f ? wrapped : difference;
        }
        return c - value;
    };
    // Two accumulators with FMA for pairs, separate multiply/multiply/add for an odd tail.
    float even = 0.f, odd = 0.f;
    const std::size_t pairs = parameters.size() / 2 * 2;
    for (std::size_t i = 0; i < pairs; i += 2) {
        float d = delta(parameters[i], values[i], candidate[i]);
        even = std::fma(parameters[i].weight * d, d, even);
        d = delta(parameters[i + 1], values[i + 1], candidate[i + 1]);
        odd = std::fma(parameters[i + 1].weight * d, d, odd);
    }
    const float sum = odd + even;
    if (pairs < parameters.size()) {
        const float d = delta(parameters[pairs], values[pairs], candidate[pairs]);
        return sum + (parameters[pairs].weight * d) * d;
    }
    return sum + 0.f;
}

// ---- Transition ----
PlaybackTransition::PlaybackTransition(PlaybackTree f, PlaybackTree t, TransitionSettings s)
    : from(std::move(f)), to(std::move(t)), settings(s) {}
bool PlaybackTransition::complete() const { return settings.kind == 4 ? sequence_complete : elapsed > settings.seconds; }
void PlaybackTransition::advance(float dt, float phase, AdvanceResult& property) {
    AdvanceResult discarded;
    if (settings.kind == 4) {
        if (sequence_complete) {
            to->advance(dt, phase, property);
        } else {
            from->advance(dt, phase, discarded);
            if (discarded.crossed_end) {
                sequence_complete = true;
                to->advance(discarded.overshoot, phase, property);
            } else {
                property.crossed_end = false;
                property.remaining_before_wrap = to->length() + discarded.remaining_before_wrap;
            }
        }
        return;
    }
    if (settings.matching != 1) from->advance(dt, phase, discarded);
    if (settings.matching == 3) {
        const float length = to->length(), t = from->time();
        to->set_time(t - length >= 0.f ? length : t);
    } else if (settings.matching == 2 && from->length() > 0.f) {
        to->set_time(to->length() * (from->time() / from->length()));
    } else {
        to->advance(dt, phase, property);
    }
    elapsed += dt;
}
bool PlaybackTransition::set_attributes(std::span<const SettableAttribute> attributes) {
    const bool result = to->set_attributes(attributes);
    if (settings.kind == 4 && !sequence_complete) return from->set_attributes(attributes);
    return result;
}
std::vector<AnimationAttribute> PlaybackTransition::attributes(std::uint32_t mask) const {
    return (settings.kind == 4 && !sequence_complete ? *from : *to).attributes(mask);
}
bool PlaybackTransition::query_attribute(const AttributeName& name, std::uint32_t mask, AnimationAttribute& output) const {
    return (settings.kind == 4 && !sequence_complete ? *from : *to).query_attribute(name, mask, output);
}
float PlaybackTransition::weight() const {
    const float value = elapsed / settings.seconds;
    const float lower = -value >= 0.f ? 0.f : value;
    const float w = 1.f - lower >= 0.f ? lower : 1.f;
    if (settings.seconds < std::bit_cast<float>(0x3d4ccccdu) || w > 1.f || w < 0.f) return w;
    const float square = w * w, cube = square * w;
    return std::fma(square, 3.f, -(cube * 2.f));
}
bool PlaybackTransition::evaluate(const Evaluation& parameters, bool enabled, std::vector<PoseCommand>& output) {
    if (settings.kind == 4) return sequence_complete ? to->evaluate(parameters, enabled, output) : from->evaluate(parameters, enabled, output);
    const float w = weight();
    const bool f = from->evaluate(parameters, enabled, output);
    const bool t = to->evaluate(parameters, enabled, output);
    if (enabled && f && t)
        output.push_back(settings.kind == 3
                             ? PoseCommand{.kind = PoseCommand::Kind::ChannelBlend, .weight = w, .flag = settings.use_channels_from_weights}
                             : PoseCommand{.kind = PoseCommand::Kind::Blend, .weight = w});
    return f || t;
}

// ---- PlaybackTree dispatch ----
float PlaybackTree::length() const {
    return std::visit(Overload{[](const ClipNode& c) { return c.clip.clock.length; }, [](const PhaseBlend& t) { return t.length; },
                               [](const BlendSpace& t) { return t.length(); },
                               [](const SelectionSpace& t) { return t.current() ? t.current()->length() : 0.f; },
                               [](const PlaybackTransition& t) { return t.to->length(); },
                               [](const BindPose& t) { return t.motion->length(); }},
                      node);
}
float PlaybackTree::time() const {
    return std::visit(Overload{[](const ClipNode& c) { return c.clip.clock.sample_time(); }, [](const PhaseBlend& t) { return t.time; },
                               [](const BlendSpace& t) { return t.time; },
                               [](const SelectionSpace& t) { return t.current() ? t.current()->time() : 0.f; },
                               [](const PlaybackTransition& t) { return t.to->time(); },
                               [](const BindPose& t) { return t.motion->time(); }},
                      node);
}
void PlaybackTree::set_time(float t) {
    std::visit(Overload{[&](ClipNode& c) { c.clip.clock.set_time(t); }, [&](PhaseBlend& x) { x.set_time(t); },
                        [&](BlendSpace& x) { x.set_time(t); }, [&](SelectionSpace& x) { x.set_time(t); },
                        [&](PlaybackTransition& x) { x.to->set_time(t); }, [&](BindPose& x) { x.motion->set_time(t); }},
               node);
}
void PlaybackTree::set_speed(float s) {
    std::visit(Overload{[&](ClipNode& c) { c.clip.clock.set_speed(s); }, [&](PhaseBlend& x) { x.set_speed(s); },
                        [&](BlendSpace& x) { x.set_speed(s); }, [&](SelectionSpace& x) { x.set_speed(s); },
                        [&](PlaybackTransition& x) { x.to->set_speed(s); }, [&](BindPose& x) { x.motion->set_speed(s); }},
               node);
}
void PlaybackTree::advance(float dt, float phase, AdvanceResult& property) {
    std::visit(Overload{[&](ClipNode& c) { c.clip.clock.advance(dt, phase, property); },
                        [&](PhaseBlend& x) { x.advance(dt, phase, property); }, [&](BlendSpace& x) { x.advance(dt, phase, property); },
                        [&](SelectionSpace& x) {
                            if (auto* c = x.current()) c->advance(dt, phase, property);
                        },
                        [&](PlaybackTransition& x) { x.advance(dt, phase, property); },
                        [&](BindPose& x) { x.motion->advance(dt, phase, property); }},
               node);
}
bool PlaybackTree::set_attributes(std::span<const SettableAttribute> a) {
    return std::visit(Overload{[](ClipNode&) { return false; }, [&](PhaseBlend& x) { return x.set_attributes(a); },
                               [&](BlendSpace& x) { return x.set_attributes(a); }, [&](SelectionSpace& x) { return x.set_attributes(a); },
                               [&](PlaybackTransition& x) { return x.set_attributes(a); },
                               [&](BindPose& x) { return x.motion->set_attributes(a); }},
                      node);
}
std::vector<AnimationAttribute> PlaybackTree::attributes(std::uint32_t mask) const {
    return std::visit(
        Overload{[&](const ClipNode& c) { return c.clip.attribute_list(mask); }, [&](const PhaseBlend& x) { return x.attributes(mask); },
                 [&](const BlendSpace& x) { return x.attributes(mask); },
                 [&](const SelectionSpace& x) {
                     if (!x.current()) throw std::runtime_error("SelectionSpace attributes requested before native selection");
                     return x.current()->attributes(mask);
                 },
                 [&](const PlaybackTransition& x) { return x.attributes(mask); },
                 [&](const BindPose& x) {
                     auto list = x.motion->attributes(mask);
                     for (std::size_t m = 0; m < x.mirror_modes.size(); ++m)
                         for (auto& a : list) x.attribute_mirror->apply(a);
                     return list;
                 }},
        node);
}
std::optional<AnimationAttribute> PlaybackTree::attribute(const AttributeName& name, std::uint32_t mask) const {
    auto output = MotionGraphAttribute{name, 0.f}.to_animation();
    if (query_attribute(name, mask, output)) return output;
    return std::nullopt;
}
bool PlaybackTree::query_attribute(const AttributeName& name, std::uint32_t mask, AnimationAttribute& output) const {
    return std::visit(Overload{[&](const ClipNode& c) {
                                   const auto found = c.clip.attribute(name, mask);
                                   if (found) output.copy_from(*found);
                                   return found.has_value();
                               },
                               [&](const PhaseBlend& x) { return x.query_attribute(name, mask, output); },
                               [&](const BlendSpace& x) { return x.query_attribute(name, mask, output); },
                               [&](const SelectionSpace& x) {
                                   if (!x.current()) throw std::runtime_error("SelectionSpace attribute requested before native selection");
                                   return x.current()->query_attribute(name, mask, output);
                               },
                               [&](const PlaybackTransition& x) { return x.query_attribute(name, mask, output); },
                               [&](const BindPose& x) {
                                   // 825476D0 leaves a child's partial output untouched on false.
                                   const bool found = x.motion->query_attribute(name, mask, output);
                                   if (found)
                                       for (std::size_t m = 0; m < x.mirror_modes.size(); ++m) x.attribute_mirror->apply(output);
                                   return found;
                               }},
                      node);
}
bool PlaybackTree::evaluate(const Evaluation& parameters, bool enabled, std::vector<PoseCommand>& output) {
    return std::visit(
        Overload{[&](PhaseBlend& x) { return x.evaluate(parameters, enabled, output); },
                 [&](BlendSpace& x) { return x.evaluate(parameters, enabled, output); },
                 [&](SelectionSpace& x) {
                     if (!enabled) return false;
                     if (!x.current()) throw std::runtime_error("SelectionSpace evaluated before native selection");
                     return x.current()->evaluate(parameters, true, output);
                 },
                 [&](PlaybackTransition& x) { return x.evaluate(parameters, enabled, output); },
                 [&](BindPose& x) {
                     const bool produced = x.motion->evaluate(parameters, enabled, output);
                     if (produced) {
                         if (x.posture) {
                             output.push_back({.kind = PoseCommand::Kind::Pose, .name = *x.posture});
                             output.push_back({.kind = PoseCommand::Kind::Add, .flag = true});
                         }
                         output.push_back({.kind = PoseCommand::Kind::Pose, .name = "RIG_TPOSE"});
                         output.push_back({.kind = PoseCommand::Kind::Add, .flag = true});
                         if (x.board_backwards) {
                             output.push_back({.kind = PoseCommand::Kind::Pose, .name = "BOARD_BACKWARDS"});
                             output.push_back({.kind = PoseCommand::Kind::Add, .flag = false});
                             output.push_back({.kind = PoseCommand::Kind::Pose, .name = "BOARD_BACKWARDS_IK"});
                             output.push_back({.kind = PoseCommand::Kind::Add, .flag = true});
                         }
                         for (const auto mode : x.mirror_modes) output.push_back({.kind = PoseCommand::Kind::Mirror, .trajectory_mode = mode});
                     }
                     return produced;
                 },
                 [&](ClipNode& c) {
                     auto& clock = c.clip.clock;
                     const float rate = clock.base_speed * clock.speed;
                     const float limit = (clock.frames - 1.f) / clock.fps;
                     const auto bound = [&](float t) {
                         const float lower = -t >= 0.f ? 0.f : t;
                         return limit - lower >= 0.f ? lower : limit;
                     };
                     float previous_time = bound(clock.previous_time * rate);
                     const float time = bound(clock.sample_time() * rate);
                     if (clock.loops_since_evaluation == 0 && previous_time > time) previous_time = time;
                     if (enabled)
                         output.push_back({.kind = PoseCommand::Kind::Clip, .name = c.name, .previous_time = previous_time, .time = time,
                                           .loops = clock.loops_since_evaluation});
                     if (parameters.update_history) clock.commit_evaluation();
                     return enabled;
                 }},
        node);
}

} // namespace skate3::anim
