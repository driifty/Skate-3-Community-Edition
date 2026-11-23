// Online play: the replay-frame codec (skate2-net `frames.rs`). See frames.hpp. The coding has to match the Rust
// port's bit for bit: the server re-codes every run for each receiver, so it decodes what this sends and this decodes
// what it sends.
#include "skate3/online/frames.hpp"

#include "skate3/online/codec.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>

namespace skate3::online {

namespace {

constexpr std::size_t kept_word(std::size_t index) {
    return KEPT_FROM + index < SPEED_WORD ? KEPT_FROM + index : KEPT_FROM + index + 1;
}

// The bone a pose without a baseline is coded against: unit scale, no rotation, no translation.
constexpr std::array<std::int32_t, BONE_LANES> neutral_bone{1024, 1024, 1024, 1024, 0, 0, 0, 1024, 0, 0, 0, 0};
constexpr float scale_units = 1024.0f;
constexpr float rotation_units = 1024.0f;
constexpr float translation_units = 1024.0f;
constexpr float root_rotation_units = 32768.0f;
constexpr float position_units = 1024.0f;
constexpr float speed_units = 256.0f;
constexpr float twist_units = 4096.0f;
constexpr float camera_position_units = 1024.0f;
constexpr float camera_rotation_units = 16384.0f;
constexpr float camera_fov_units = 256.0f;
constexpr float audio_units = 256.0f;
// A unit quaternion's length in the units of each kind of rotation.
constexpr std::int64_t rotation_one = 1024;
constexpr std::int64_t root_rotation_one = 32768;
constexpr std::int64_t camera_rotation_one = 16384;

constexpr float camera_units(std::size_t value) {
    return value <= 2 ? camera_position_units : value <= 6 ? camera_rotation_units : camera_fov_units;
}

constexpr float lane_units(std::size_t lane) {
    return lane / 4 == 0 ? scale_units : lane / 4 == 1 ? rotation_units : translation_units;
}

constexpr float root_units(std::size_t value) {
    return value < 4 ? root_rotation_units : position_units;
}

float from_bits(std::uint32_t bits) {
    float value;
    std::memcpy(&value, &bits, sizeof value);
    return value;
}

std::uint32_t to_bits(float value) {
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof bits);
    return bits;
}

std::int32_t quantize(float value, float units) {
    if (!std::isfinite(value)) return 0;
    const float scaled = std::round(value * units);
    return static_cast<std::int32_t>(std::clamp(scaled, -2147483648.0f, 2147483520.0f));
}

float dequantize(std::int32_t value, float units) {
    return static_cast<float>(value) / units;
}

// One side of the coding: encoding reads each value, decoding writes it.
struct Channel {
    RangeEncoder* encoder = nullptr;
    RangeDecoder* decoder = nullptr;

    bool decoding() const { return decoder != nullptr; }
    void bit(BitContext& context, bool& value) {
        if (decoder) value = decoder->bit(context);
        else encoder->bit(context, value);
    }
    void direct(std::uint64_t& value, std::uint32_t count) {
        if (decoder) value = decoder->direct(count);
        else encoder->direct(value, count);
    }
    void signed_(IntegerContext& context, std::int64_t& value) {
        if (decoder) value = decoder->signed_(context);
        else encoder->signed_(context, value);
    }
    void unsigned_(IntegerContext& context, std::uint64_t& value) {
        if (decoder) value = decoder->unsigned_(context);
        else encoder->unsigned_(context, value);
    }
};

// Contexts per bucket: the bit length of how far a value's prediction moved it from its baseline, capped.
constexpr std::size_t buckets = 8;

struct Classes {
    std::array<IntegerContext, buckets> contexts;
    IntegerContext& by_step(std::int64_t step) {
        const std::uint64_t magnitude = step < 0 ? std::uint64_t(0) - std::uint64_t(step) : std::uint64_t(step);
        const std::size_t length = std::size_t(64 - std::countl_zero(magnitude));
        return contexts[std::min(length, buckets - 1)];
    }
};

// A list of words' contexts: how many changed, and each one's distance past the last changed.
struct Words {
    IntegerContext changed;
    IntegerContext gap;
};

// The contexts of one run's coding, fresh for each run.
struct Models {
    IntegerContext tick_gap;
    Classes root_rotation;
    IntegerContext root_largest;
    Classes root_position;
    Classes speed;
    Words words;
    Words audio_words;
    Words hud_words;
    BitContext sample;
    BitContext same_length;
    IntegerContext length;
    Classes scale;
    Classes rotation;
    IntegerContext largest;
    Classes translation;
    Classes twist;
    Classes audio_floats;
    Classes camera;
    Classes camera_rotation;
    IntegerContext camera_largest;
};

std::size_t bounded(std::uint64_t count, std::size_t max) {
    if (count > max) throw DecodeError("count out of range");
    return std::size_t(count);
}

// `value` as its residual from `predicted`, in `context`.
void residual(Channel& channel, IntegerContext& context, std::int32_t predicted, std::int32_t& value) {
    std::int64_t difference = std::int64_t(value) - std::int64_t(predicted);
    channel.signed_(context, difference);
    // The decoded difference is any 64-bit value: the sum is checked in two steps.
    const std::int64_t base = predicted;
    if ((difference > 0 && base > std::numeric_limits<std::int64_t>::max() - difference) || (difference < 0 && base < std::numeric_limits<std::int64_t>::min() - difference))
        throw DecodeError("value out of range");
    const std::int64_t sum = base + difference;
    if (sum < std::numeric_limits<std::int32_t>::min() || sum > std::numeric_limits<std::int32_t>::max()) throw DecodeError("value out of range");
    value = std::int32_t(sum);
}

// `value` as its residual from `predicted`, in the context of its prediction's step from `base`.
void stepped(Channel& channel, Classes& classes, std::int32_t base, std::int32_t predicted, std::int32_t& value) {
    residual(channel, classes.by_step(std::int64_t(predicted) - std::int64_t(base)), predicted, value);
}

std::uint64_t integer_sqrt(std::uint64_t value) {
    std::uint64_t root = std::uint64_t(std::sqrt(static_cast<double>(value)));
    while (root * root > value) --root;
    while ((root + 1) * (root + 1) <= value) ++root;
    return root;
}

std::uint32_t unsigned_abs(std::int32_t value) {
    return value < 0 ? std::uint32_t(0) - std::uint32_t(value) : std::uint32_t(value);
}

// A rotation quaternion of `one`-unit lanes against its prediction: the lanes but the prediction's largest as
// residuals, then the largest as its residual from the length the other three leave it, with the prediction's sign.
void quaternion(Channel& channel, std::int32_t* lanes, const std::int32_t* predicted, const std::int32_t* base, Classes& classes, IntegerContext& largest, std::int64_t one) {
    // The last of equally large lanes, as Rust's max_by_key picks.
    std::size_t top = 0;
    for (std::size_t lane = 1; lane < 4; ++lane)
        if (unsigned_abs(predicted[lane]) >= unsigned_abs(predicted[top])) top = lane;
    for (std::size_t lane = 0; lane < 4; ++lane)
        if (lane != top) stepped(channel, classes, base[lane], predicted[lane], lanes[lane]);
    std::uint64_t others = 0;
    for (std::size_t lane = 0; lane < 4; ++lane) {
        if (lane == top) continue;
        const std::uint64_t magnitude = unsigned_abs(lanes[lane]);
        others += magnitude * magnitude;
    }
    const std::uint64_t whole = std::uint64_t(one * one);
    const std::uint64_t left = whole > others ? whole - others : 0;
    std::uint64_t root = integer_sqrt(left);
    if (left - root * root > root) ++root;
    const std::int32_t rounded = root > std::uint64_t(std::numeric_limits<std::int32_t>::max()) ? std::numeric_limits<std::int32_t>::max() : std::int32_t(root);
    residual(channel, largest, predicted[top] < 0 ? -rounded : rounded, lanes[top]);
}

std::int64_t saturating_mul(std::int64_t a, std::int64_t b) {
    if (a == 0 || b == 0) return 0;
    const bool negative = (a < 0) != (b < 0);
    const std::uint64_t ua = a < 0 ? std::uint64_t(0) - std::uint64_t(a) : std::uint64_t(a);
    const std::uint64_t ub = b < 0 ? std::uint64_t(0) - std::uint64_t(b) : std::uint64_t(b);
    const std::uint64_t limit = negative ? std::uint64_t(1) << 63 : std::uint64_t(std::numeric_limits<std::int64_t>::max());
    if (ua > limit / ub) return negative ? std::numeric_limits<std::int64_t>::min() : std::numeric_limits<std::int64_t>::max();
    const std::uint64_t product = ua * ub;
    return negative ? static_cast<std::int64_t>(std::uint64_t(0) - product) : static_cast<std::int64_t>(product);
}

std::int64_t saturating_add(std::int64_t a, std::int64_t b) {
    if (b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) return std::numeric_limits<std::int64_t>::max();
    if (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b) return std::numeric_limits<std::int64_t>::min();
    return a + b;
}

std::int64_t floor_div(std::int64_t a, std::int64_t b) { // b > 0
    const std::int64_t quotient = a / b;
    return (a % b != 0 && a < 0) ? quotient - 1 : quotient;
}

// `value` moved on by `ahead` ticks at the rate it moved from `earlier` over `span` ticks.
std::int32_t extrapolate(std::int32_t value, std::int32_t earlier, std::int64_t ahead, std::int64_t span) {
    const std::int64_t moved = saturating_mul(std::int64_t(value) - std::int64_t(earlier), ahead);
    const std::int64_t result = saturating_add(std::int64_t(value), floor_div(saturating_add(moved, span / 2), span));
    return std::int32_t(std::clamp<std::int64_t>(result, std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()));
}

struct Earlier {
    std::int32_t value;
    std::uint32_t tick;
};

// `last`, of tick `last_tick`, as it would be at `tick` moving on as it moved since `before`.
std::int32_t moved(std::int32_t last, std::uint32_t last_tick, const Earlier* before, std::uint32_t tick) {
    if (!before) return last;
    const std::int64_t span = std::int64_t(std::max<std::uint32_t>(last_tick - before->tick, 1));
    return extrapolate(last, before->value, std::int64_t(std::uint32_t(tick - last_tick)), span);
}

using SampleRef = std::optional<std::pair<std::uint32_t, std::shared_ptr<const QuantSample>>>;

// What a tick is coded from: the two frames before it and the two samples before it, the acknowledged ones and then
// the run's own.
struct Chain {
    std::optional<QuantFrame> before;
    std::optional<QuantFrame> last;
    SampleRef sample_before;
    SampleRef sample;

    explicit Chain(const Baselines& baselines) {
        const auto of = [](const QuantFrame* frame) -> SampleRef {
            if (!frame || !frame->sample) return std::nullopt;
            return std::make_pair(frame->tick, frame->sample);
        };
        if (baselines.frame_before) before = *baselines.frame_before;
        if (baselines.frame) last = *baselines.frame;
        sample_before = of(baselines.sample_before);
        sample = of(baselines.sample);
    }

    void push(const QuantFrame& frame) {
        before = std::move(last);
        last = frame;
        if (frame.sample) {
            sample_before = std::move(sample);
            sample = std::make_pair(frame.tick, frame.sample);
        }
    }
};

// Words against the ones before: how many changed, then each one's distance past the last changed and the bits it
// flipped.
void code_words(Channel& channel, std::uint32_t* words, const std::uint32_t* base, std::size_t count, Words& models) {
    if (channel.decoding()) std::copy(base, base + count, words);
    std::uint64_t changed = 0;
    for (std::size_t i = 0; i < count; ++i) changed += words[i] != base[i] ? 1 : 0;
    channel.unsigned_(models.changed, changed);
    std::size_t at = 0;
    const std::size_t total = bounded(changed, count);
    for (std::size_t n = 0; n < total; ++n) {
        std::uint64_t gap = 0;
        for (std::size_t index = at; index < count; ++index) {
            if (words[index] != base[index]) {
                gap = index - at;
                break;
            }
        }
        channel.unsigned_(models.gap, gap);
        const std::size_t index = at + bounded(gap, count);
        if (index >= count) throw DecodeError("changed word out of range");
        const std::uint32_t flipped = words[index] ^ base[index];
        std::uint64_t top = 31 - std::min<std::uint32_t>(std::uint32_t(std::countl_zero(flipped)), 31);
        channel.direct(top, 5);
        const std::uint32_t top_bit = std::uint32_t(top);
        std::uint64_t rest = std::uint64_t(flipped) & ((std::uint64_t(1) << top_bit) - 1);
        channel.direct(rest, top_bit);
        words[index] = base[index] ^ (std::uint32_t(1) << top_bit) ^ std::uint32_t(rest);
        at = index + 1;
    }
}

// A list's length: the same as its baseline's, or coded.
std::pair<std::size_t, bool> code_length(Channel& channel, std::size_t length, std::optional<std::size_t> base, Models& models, std::size_t max) {
    bool same = base && *base == length;
    if (base) channel.bit(models.same_length, same);
    if (base && same) return {*base, true};
    std::uint64_t coded = length;
    channel.unsigned_(models.length, coded);
    return {bounded(coded, max), false};
}

// A list of up to `max` words against `base`, in `contexts`.
void code_word_list(Channel& channel, std::vector<std::uint32_t>& words, const std::vector<std::uint32_t>& base, Models& models, std::size_t max, Words& contexts) {
    const auto [count, same] = code_length(channel, words.size(), base.size(), models, max);
    if (channel.decoding()) words.assign(count, 0);
    if (same) {
        code_words(channel, words.data(), base.data(), count, contexts);
    } else {
        const std::vector<std::uint32_t> zeros(count, 0);
        code_words(channel, words.data(), zeros.data(), count, contexts);
    }
}

// A tick's header values, audio words and trick HUD record.
void code_header(Channel& channel, QuantFrame& frame, const Chain& chain, Models& models) {
    const std::uint32_t tick = frame.tick;
    const QuantFrame* last = chain.last ? &*chain.last : nullptr;
    const QuantFrame* before = last && chain.before ? &*chain.before : nullptr;
    std::array<std::int32_t, ROOT_VALUES> base{};
    std::array<std::int32_t, ROOT_VALUES> predicted{};
    if (last) {
        base = last->root;
        for (std::size_t value = 0; value < ROOT_VALUES; ++value) {
            const Earlier earlier{before ? before->root[value] : 0, before ? before->tick : 0};
            predicted[value] = moved(last->root[value], last->tick, before ? &earlier : nullptr, tick);
        }
    }
    quaternion(channel, frame.root.data(), predicted.data(), base.data(), models.root_rotation, models.root_largest, root_rotation_one);
    for (std::size_t value = 4; value < ROOT_VALUES; ++value) stepped(channel, models.root_position, base[value], predicted[value], frame.root[value]);
    std::int32_t speed = 0;
    if (last) {
        const Earlier earlier{before ? before->speed : 0, before ? before->tick : 0};
        speed = moved(last->speed, last->tick, before ? &earlier : nullptr, tick);
    }
    stepped(channel, models.speed, last ? last->speed : 0, speed, frame.speed);
    const std::array<std::uint32_t, KEPT_WORDS> no_words{};
    code_words(channel, frame.words.data(), last ? last->words.data() : no_words.data(), KEPT_WORDS, models.words);
    const std::vector<std::uint32_t> none;
    code_word_list(channel, frame.audio_words, last ? last->audio_words : none, models, MAX_VALUES, models.audio_words);
    code_word_list(channel, frame.hud, last ? last->hud : none, models, MAX_HUD_WORDS, models.hud_words);
}

using SamplePair = std::pair<std::uint32_t, std::shared_ptr<const QuantSample>>;

// A sample's pose: each bone's scale and translation lanes and its rotation, predicted on from the two samples
// before.
void code_pose(Channel& channel, std::vector<std::array<std::int32_t, BONE_LANES>>& pose, std::uint32_t tick, const SamplePair* base, const SamplePair* before, Models& models) {
    const auto [count, same] = code_length(channel, pose.size(), base ? std::optional<std::size_t>(base->second->pose.size()) : std::nullopt, models, MAX_BONES);
    if (channel.decoding()) pose.assign(count, neutral_bone);
    if (!same) base = nullptr;
    if (before && before->second->pose.size() != count) before = nullptr;
    for (std::size_t index = 0; index < pose.size(); ++index) {
        auto& bone = pose[index];
        std::array<std::int32_t, BONE_LANES> base_bone = neutral_bone;
        std::array<std::int32_t, BONE_LANES> predicted = neutral_bone;
        if (base) {
            base_bone = base->second->pose[index];
            for (std::size_t lane = 0; lane < BONE_LANES; ++lane) {
                const Earlier earlier{before ? before->second->pose[index][lane] : 0, before ? before->first : 0};
                predicted[lane] = moved(base_bone[lane], base->first, before ? &earlier : nullptr, tick);
            }
        }
        for (std::size_t lane = 0; lane < 4; ++lane) stepped(channel, models.scale, base_bone[lane], predicted[lane], bone[lane]);
        quaternion(channel, bone.data() + 4, predicted.data() + 4, base_bone.data() + 4, models.rotation, models.largest, rotation_one);
        for (std::size_t lane = 8; lane < 12; ++lane) stepped(channel, models.translation, base_bone[lane], predicted[lane], bone[lane]);
    }
}

// The game camera: its position and field of view predicted on from the two samples before, its rotation as a
// quaternion.
void code_camera(Channel& channel, std::vector<std::int32_t>& camera, std::uint32_t tick, const SamplePair* base, const SamplePair* before, Models& models) {
    const auto [count, same] = code_length(channel, camera.size(), base ? std::optional<std::size_t>(base->second->camera.size()) : std::nullopt, models, MAX_VALUES);
    if (channel.decoding()) camera.assign(count, 0);
    if (!same) base = nullptr;
    if (before && before->second->camera.size() != count) before = nullptr;
    std::vector<std::int32_t> base_values(count, 0);
    std::vector<std::int32_t> predicted(count, 0);
    if (base) {
        base_values = base->second->camera;
        for (std::size_t index = 0; index < count; ++index) {
            const Earlier earlier{before ? before->second->camera[index] : 0, before ? before->first : 0};
            predicted[index] = moved(base->second->camera[index], base->first, before ? &earlier : nullptr, tick);
        }
    }
    if (count == CAMERA_VALUES) {
        for (const std::size_t index : {std::size_t(0), std::size_t(1), std::size_t(2), std::size_t(7)}) stepped(channel, models.camera, base_values[index], predicted[index], camera[index]);
        quaternion(channel, camera.data() + 3, predicted.data() + 3, base_values.data() + 3, models.camera_rotation, models.camera_largest, camera_rotation_one);
    } else {
        for (std::size_t index = 0; index < count; ++index) stepped(channel, models.camera, base_values[index], predicted[index], camera[index]);
    }
}

// The values a sample adds.
void code_sample(Channel& channel, QuantSample& sample, std::uint32_t tick, const Chain& chain, Models& models) {
    const SamplePair* base = chain.sample ? &*chain.sample : nullptr;
    const SamplePair* before = base && chain.sample_before ? &*chain.sample_before : nullptr;
    code_pose(channel, sample.pose, tick, base, before, models);
    // The twist ratios and the audio floats are predicted to stay; how far they moved between the two samples before
    // picks their contexts.
    std::array<std::int32_t, 4> twist{};
    if (base) twist = base->second->twist;
    for (std::size_t index = 0; index < 4; ++index) {
        const std::int32_t earlier = before ? before->second->twist[index] : twist[index];
        stepped(channel, models.twist, earlier, twist[index], sample.twist[index]);
    }
    const auto [count, same] = code_length(channel, sample.audio_floats.size(), base ? std::optional<std::size_t>(base->second->audio_floats.size()) : std::nullopt, models, MAX_VALUES);
    if (channel.decoding()) sample.audio_floats.assign(count, 0);
    const std::vector<std::int32_t>* floats = base && same ? &base->second->audio_floats : nullptr;
    const std::vector<std::int32_t>* earlier = before && before->second->audio_floats.size() == count ? &before->second->audio_floats : nullptr;
    for (std::size_t index = 0; index < sample.audio_floats.size(); ++index) {
        const std::int32_t predicted = floats ? (*floats)[index] : 0;
        stepped(channel, models.audio_floats, earlier ? (*earlier)[index] : predicted, predicted, sample.audio_floats[index]);
    }
    code_camera(channel, sample.camera, tick, base, before, models);
}

// A run's ticks in order, each coded against the chain before it.
void code_run(Channel& channel, std::vector<QuantFrame>& frames, const Baselines& baselines) {
    const auto models = std::make_unique<Models>();
    Chain chain(baselines);
    for (std::size_t index = 0; index < frames.size(); ++index) {
        if (index > 0) {
            const std::uint32_t previous = frames[index - 1].tick;
            std::uint64_t gap = std::uint32_t(frames[index].tick - previous - 1);
            channel.unsigned_(models->tick_gap, gap);
            if (gap > 0xffffffffull) throw DecodeError("tick gap");
            frames[index].tick = previous + std::uint32_t(gap) + 1;
        }
        QuantFrame& frame = frames[index];
        code_header(channel, frame, chain, *models);
        bool sampled = frame.sample != nullptr;
        channel.bit(models->sample, sampled);
        if (sampled) {
            auto sample = std::make_shared<QuantSample>(frame.sample ? *frame.sample : QuantSample());
            code_sample(channel, *sample, frame.tick, chain, *models);
            frame.sample = std::move(sample);
        } else {
            frame.sample.reset();
        }
        chain.push(frame);
    }
}

} // namespace

QuantFrame QuantFrame::quantize(const NetFrame& frame) {
    QuantFrame quant;
    quant.tick = frame.tick;
    for (std::size_t value = 0; value < ROOT_VALUES; ++value) quant.root[value] = online::quantize(from_bits(frame.header[ROOT_WORD + value]), root_units(value));
    quant.speed = online::quantize(from_bits(frame.header[SPEED_WORD]), speed_units);
    for (std::size_t word = 0; word < KEPT_WORDS; ++word) quant.words[word] = frame.header[kept_word(word)];
    if (frame.pose) {
        auto sample = std::make_shared<QuantSample>();
        sample->pose.reserve(frame.pose->size());
        for (const Bone& bone : *frame.pose) {
            std::array<std::int32_t, BONE_LANES> lanes;
            for (std::size_t lane = 0; lane < BONE_LANES; ++lane) lanes[lane] = online::quantize(bone[lane], lane_units(lane));
            sample->pose.push_back(lanes);
        }
        for (std::size_t index = 0; index < 4; ++index) sample->twist[index] = online::quantize(frame.twist[index], twist_units);
        sample->audio_floats.reserve(frame.audio_floats.size());
        for (const float value : frame.audio_floats) sample->audio_floats.push_back(online::quantize(value, audio_units));
        sample->camera.reserve(frame.camera.size());
        for (std::size_t index = 0; index < frame.camera.size(); ++index) sample->camera.push_back(online::quantize(frame.camera[index], camera_units(index)));
        quant.sample = std::move(sample);
    }
    quant.audio_words = frame.audio_words;
    quant.hud = frame.hud;
    return quant;
}

bool QuantFrame::operator==(const QuantFrame& other) const {
    if (tick != other.tick || root != other.root || speed != other.speed || words != other.words || audio_words != other.audio_words || hud != other.hud) return false;
    if (!sample || !other.sample) return !sample && !other.sample;
    return *sample == *other.sample;
}

std::optional<EncodedRun> encode_run(const std::vector<QuantFrame>& run, const Baselines& baselines) {
    if (run.empty() || run.size() > MAX_RUN) return std::nullopt;
    for (std::size_t index = 1; index < run.size(); ++index)
        if (!tick_before(run[index - 1].tick, run[index].tick)) return std::nullopt;
    std::vector<QuantFrame> frames = run;
    RangeEncoder encoder;
    Channel channel{&encoder, nullptr};
    try {
        code_run(channel, frames, baselines);
    } catch (const DecodeError&) {
        return std::nullopt;
    }
    EncodedRun encoded;
    encoded.tick = run.front().tick;
    encoded.count = std::uint8_t(run.size());
    if (baselines.frame) encoded.frame = baselines.frame->tick;
    if (baselines.frame_before) encoded.frame_before = baselines.frame_before->tick;
    if (baselines.sample) encoded.sample = baselines.sample->tick;
    if (baselines.sample_before) encoded.sample_before = baselines.sample_before->tick;
    encoded.payload = encoder.finish();
    return encoded;
}

std::vector<QuantFrame> decode_run(const EncodedRun& encoded, const Baselines& baselines) {
    const std::size_t count = encoded.count;
    if (count == 0 || count > MAX_RUN) throw DecodeError("run length");
    std::vector<QuantFrame> frames(count);
    frames[0].tick = encoded.tick;
    RangeDecoder decoder(encoded.payload);
    Channel channel{nullptr, &decoder};
    code_run(channel, frames, baselines);
    return frames;
}

const QuantFrame* FrameRing::get(std::uint32_t tick) const {
    for (auto it = frames_.rbegin(); it != frames_.rend(); ++it)
        if (it->tick == tick) return &*it;
    return nullptr;
}

bool FrameRing::insert(QuantFrame frame) {
    if (get(frame.tick)) return false;
    std::size_t position = 0;
    for (std::size_t index = frames_.size(); index-- > 0;) {
        if (tick_before(frames_[index].tick, frame.tick)) {
            position = index + 1;
            break;
        }
    }
    frames_.insert(frames_.begin() + std::ptrdiff_t(position), std::move(frame));
    while (frames_.size() > HISTORY) frames_.pop_front();
    return true;
}

std::optional<std::pair<std::uint32_t, std::uint32_t>> FrameRing::ack() const {
    if (frames_.empty()) return std::nullopt;
    const std::uint32_t latest = frames_.back().tick;
    std::uint32_t mask = 0;
    for (const QuantFrame& frame : frames_) {
        const std::uint32_t behind = latest - frame.tick;
        if (behind >= 1 && behind <= 32) mask |= std::uint32_t(1) << (behind - 1);
    }
    return std::make_pair(latest, mask);
}

void AckState::update(std::uint32_t latest, std::uint32_t mask) {
    if (!latest_) {
        latest_ = latest;
        mask_ = mask;
        return;
    }
    const std::uint32_t current = *latest_;
    if (tick_before(latest, current)) {
        // An older ack than already seen only adds its bits.
        const std::uint32_t shift = current - latest;
        if (shift <= 32) {
            mask_ |= std::uint32_t(1) << (shift - 1);
            if (shift < 32) mask_ |= mask << shift;
        }
    } else if (current == latest) {
        mask_ |= mask;
    } else {
        const std::uint32_t shift = latest - current;
        const std::uint32_t carried = shift >= 32 ? 0 : (mask_ << shift) | (std::uint32_t(1) << (shift - 1));
        latest_ = latest;
        mask_ = mask | carried;
    }
}

bool AckState::holds(std::uint32_t tick) const {
    if (!latest_) return false;
    const std::uint32_t behind = *latest_ - tick;
    return behind == 0 || (behind >= 1 && behind <= 32 && (mask_ & (std::uint32_t(1) << (behind - 1))) != 0);
}

Baselines AckState::baselines(const FrameRing& ring, std::uint32_t first) const {
    Baselines baselines;
    const auto spans = [](const QuantFrame* newer, std::uint32_t tick, std::uint32_t span) { return newer && std::uint32_t(newer->tick - tick) >= span; };
    const auto& frames = ring.frames();
    for (auto it = frames.rbegin(); it != frames.rend(); ++it) {
        const QuantFrame& frame = *it;
        if (!tick_before(frame.tick, first) || !holds(frame.tick)) continue;
        if (!baselines.frame) baselines.frame = &frame;
        else if (!baselines.frame_before && spans(baselines.frame, frame.tick, FRAME_SPAN)) baselines.frame_before = &frame;
        if (frame.sample) {
            if (!baselines.sample) baselines.sample = &frame;
            else if (!baselines.sample_before && spans(baselines.sample, frame.tick, SAMPLE_SPAN)) baselines.sample_before = &frame;
        }
        if (baselines.frame_before && baselines.sample_before) break;
    }
    return baselines;
}

std::optional<EncodedRun> FrameSender::encode(const std::vector<NetFrame>& frames) {
    std::vector<QuantFrame> run;
    run.reserve(frames.size());
    for (const NetFrame& frame : frames) run.push_back(QuantFrame::quantize(frame));
    if (run.empty()) return std::nullopt;
    auto encoded = encode_run(run, acks_.baselines(ring_, run.front().tick));
    if (!encoded) return std::nullopt;
    for (QuantFrame& frame : run) ring_.insert(std::move(frame));
    return encoded;
}

void FrameSender::reset() {
    ring_.clear();
    acks_.reset();
}

std::optional<std::vector<QuantFrame>> FrameReceiver::decode(const EncodedRun& run) {
    if (ring_.get(run.tick)) return std::nullopt;
    Baselines baselines;
    const auto lookup = [this](const std::optional<std::uint32_t>& tick, const QuantFrame*& out) {
        if (!tick) return true;
        out = ring_.get(*tick);
        return out != nullptr;
    };
    if (!lookup(run.frame, baselines.frame) || !lookup(run.frame_before, baselines.frame_before) || !lookup(run.sample, baselines.sample) || !lookup(run.sample_before, baselines.sample_before))
        return std::nullopt;
    std::vector<QuantFrame> decoded = decode_run(run, baselines);
    for (const QuantFrame& frame : decoded) ring_.insert(frame);
    return decoded;
}

NetFrame FrameReceiver::complete(const QuantFrame& frame) {
    if (frame.sample && (!last_sample_ || tick_before(last_sample_->first, frame.tick))) last_sample_ = std::make_pair(frame.tick, frame.sample);
    NetFrame out;
    out.tick = frame.tick;
    for (std::size_t value = 0; value < ROOT_VALUES; ++value) out.header[ROOT_WORD + value] = to_bits(dequantize(frame.root[value], root_units(value)));
    out.header[SPEED_WORD] = to_bits(dequantize(frame.speed, speed_units));
    for (std::size_t index = 0; index < KEPT_WORDS; ++index) out.header[kept_word(index)] = frame.words[index];
    const QuantSample* carried = frame.sample ? frame.sample.get() : last_sample_ ? last_sample_->second.get() : nullptr;
    if (frame.sample) {
        std::vector<Bone> pose;
        pose.reserve(frame.sample->pose.size());
        for (const auto& lanes : frame.sample->pose) {
            Bone bone;
            for (std::size_t lane = 0; lane < BONE_LANES; ++lane) bone[lane] = dequantize(lanes[lane], lane_units(lane));
            pose.push_back(bone);
        }
        out.pose = std::move(pose);
        out.camera.reserve(frame.sample->camera.size());
        for (std::size_t index = 0; index < frame.sample->camera.size(); ++index) out.camera.push_back(dequantize(frame.sample->camera[index], camera_units(index)));
    }
    if (carried) {
        for (std::size_t index = 0; index < 4; ++index) out.twist[index] = dequantize(carried->twist[index], twist_units);
        out.audio_floats.reserve(carried->audio_floats.size());
        for (const std::int32_t value : carried->audio_floats) out.audio_floats.push_back(dequantize(value, audio_units));
    }
    out.audio_words = frame.audio_words;
    out.hud = frame.hud;
    return out;
}

void FrameReceiver::reset() {
    ring_.clear();
    last_sample_.reset();
}

} // namespace skate3::online
