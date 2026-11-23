#pragma once
// Online play: the replay frames players send each other, as the Skate 2 Rust port codes them (skate2-net
// `frames.rs`): each simulation tick of a skater as the replay recorder keeps it (the 208-byte
// SkaterPresentation::Data header, the pose, the cloth twist ratios, the game camera and the audio record).
//
// Only what a remote skater's restore reads travels: the header's root rotation, world position, board speed and its
// words from 39 on every tick, and on sample ticks the pose, twist ratios, the audio record's floats and the camera.
// Each tick is quantized, then coded against frames the receiver has acknowledged and the run's ticks before it with
// the adaptive range coder (range.hpp). Acks name the newest frame received and which of the 32 before it arrived.
#include "skate3/online/range.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <vector>

namespace skate3::online {

inline constexpr std::size_t HEADER_WORDS = 52;      // SkaterPresentation::Data: 208 bytes as words
inline constexpr std::size_t BONE_LANES = 12;        // an AndaleSqt: scale, rotation and translation lanes
inline constexpr std::uint32_t PLAYING_INTERVAL = 2; // ticks a run spans while the skater plays a challenge round
inline constexpr std::uint32_t INTERVAL = 3;         // ticks a run spans otherwise: 20 runs a second
inline constexpr std::uint32_t FRAME_SPAN = 2;
inline constexpr std::uint32_t SAMPLE_SPAN = 8;
inline constexpr std::size_t MAX_RUN = 8;            // the most ticks one run holds
inline constexpr std::size_t CAMERA_VALUES = 8;      // position, rotation quaternion, vertical field of view
inline constexpr std::size_t HISTORY = 64;           // frames each side keeps as baselines
inline constexpr std::size_t MAX_BONES = 512;
inline constexpr std::size_t MAX_VALUES = 1024;
inline constexpr std::size_t MAX_HUD_WORDS = 64;

// Header words 32 to 38: the root rotation quaternion (x, y, z, w) and world position.
inline constexpr std::size_t ROOT_WORD = 32;
inline constexpr std::size_t ROOT_VALUES = 7;
inline constexpr std::size_t SPEED_WORD = 46; // the board speed
inline constexpr std::size_t KEPT_FROM = ROOT_WORD + ROOT_VALUES;
inline constexpr std::size_t KEPT_WORDS = HEADER_WORDS - KEPT_FROM - 1;

using Bone = std::array<float, BONE_LANES>;

// One tick of a skater, in the units the game records it in.
struct NetFrame {
    std::uint32_t tick = 0;
    std::array<std::uint32_t, HEADER_WORDS> header{};
    std::optional<std::vector<Bone>> pose; // on sample ticks
    std::array<float, 4> twist{};
    std::vector<float> camera; // on sample ticks: position, rotation (x, y, z, w), vertical FOV in degrees
    std::vector<float> audio_floats;
    std::vector<std::uint32_t> audio_words;
    std::vector<std::uint32_t> hud; // the tick's trick HUD record; empty without one
};

// The values a sample tick adds.
struct QuantSample {
    std::vector<std::array<std::int32_t, BONE_LANES>> pose;
    std::array<std::int32_t, 4> twist{};
    std::vector<std::int32_t> audio_floats;
    std::vector<std::int32_t> camera;
    bool operator==(const QuantSample&) const = default;
};

// A frame on the quantized grid both sides code against.
struct QuantFrame {
    std::uint32_t tick = 0;
    std::array<std::int32_t, ROOT_VALUES> root{};
    std::int32_t speed = 0;
    std::array<std::uint32_t, KEPT_WORDS> words{};
    std::shared_ptr<const QuantSample> sample;
    std::vector<std::uint32_t> audio_words;
    std::vector<std::uint32_t> hud;

    static QuantFrame quantize(const NetFrame& frame);
    bool has_pose() const { return sample != nullptr; }
    bool operator==(const QuantFrame& other) const;
};

// A run of a sender's ticks, oldest first, coded together against the frames the receiver holds.
struct EncodedRun {
    std::uint32_t tick = 0; // the run's first tick
    std::uint8_t count = 0;
    std::optional<std::uint32_t> frame, frame_before, sample, sample_before;
    std::vector<std::uint8_t> payload;
};

// The acknowledged frames a run is coded against.
struct Baselines {
    const QuantFrame* frame = nullptr;
    const QuantFrame* frame_before = nullptr;
    const QuantFrame* sample = nullptr;
    const QuantFrame* sample_before = nullptr;
};

// `run` coded against `baselines`; nullopt for a run of no frames, more than MAX_RUN, or ticks out of order.
std::optional<EncodedRun> encode_run(const std::vector<QuantFrame>& run, const Baselines& baselines);
// The run from its coding; throws DecodeError for a malformed payload.
std::vector<QuantFrame> decode_run(const EncodedRun& encoded, const Baselines& baselines);

// Whether tick `a` precedes `b`, across the counter's wrap.
inline bool tick_before(std::uint32_t a, std::uint32_t b) { return std::uint32_t(b - a - 1) < (1u << 31); }

// The last HISTORY frames of one sender, oldest first.
class FrameRing {
public:
    const QuantFrame* get(std::uint32_t tick) const;
    const QuantFrame* latest() const { return frames_.empty() ? nullptr : &frames_.back(); }
    bool insert(QuantFrame frame); // false for a tick already held
    // The newest frame held and a bit per each of the 32 ticks before it (bit i for tick latest - 1 - i).
    std::optional<std::pair<std::uint32_t, std::uint32_t>> ack() const;
    void clear() { frames_.clear(); }
    const std::deque<QuantFrame>& frames() const { return frames_; }

private:
    std::deque<QuantFrame> frames_;
};

// Which of the sender's ticks the receiver reported holding.
class AckState {
public:
    void update(std::uint32_t latest, std::uint32_t mask);
    bool holds(std::uint32_t tick) const;
    Baselines baselines(const FrameRing& ring, std::uint32_t first) const;
    void reset() { *this = AckState(); }

private:
    std::optional<std::uint32_t> latest_;
    std::uint32_t mask_ = 0;
};

// The sending side of one skater's frames.
class FrameSender {
public:
    std::optional<EncodedRun> encode(const std::vector<NetFrame>& frames);
    void acknowledge(std::uint32_t latest, std::uint32_t mask) { acks_.update(latest, mask); }
    void reset();

private:
    FrameRing ring_;
    AckState acks_;
};

// The receiving side of one skater's frames.
class FrameReceiver {
public:
    // Decodes a run, keeping its frames as future baselines. nullopt for a duplicate or a run coded against a frame
    // no longer held; throws DecodeError for a malformed payload.
    std::optional<std::vector<QuantFrame>> decode(const EncodedRun& run);
    // A decoded frame as the game's values, its missing twist and audio floats carried from the newest sample.
    NetFrame complete(const QuantFrame& frame);
    std::optional<std::pair<std::uint32_t, std::uint32_t>> ack() const { return ring_.ack(); }
    void reset();

private:
    FrameRing ring_;
    std::optional<std::pair<std::uint32_t, std::shared_ptr<const QuantSample>>> last_sample_;
};

} // namespace skate3::online
