#pragma once
// Complete TU3 82DB5BE0: AnimOutPhysIn -> ProcessedPhysIn publication, called
// by physical input stage 82DB4048. Inputs are produced by animation; this is
// not a gamepad mapping. Port of skate-core input/animation_packet.rs.
// Provenance: RECOVERED per reference.
#include <array>
#include <cstdint>

namespace skate3::anim::input {

// Byte flags use their low bit, including noncanonical bytes; matrix/vector
// words are copied without numerical conversion.
struct AnimationPacketFields {
    std::uint8_t stance_byte{};                              // +10368 -> 2468 bit 20
    float timestep{}, scalar_10388{};                        // +10384 / +10388
    std::array<std::uint8_t, 3> flags_10375_10496_10784{};   // -> 2468 bits 3, 2, 1
    std::array<std::uint32_t, 4> vector_10480{};
    std::array<std::array<std::uint32_t, 4>, 4> matrix_10704{};
    std::uint8_t byte_10768{};
    float truck_tightness{}, scalar_10792{};                 // +10788 / +10792
    std::uint8_t flag_10371{};                               // -> 2476 bit 20
};

// Seed flag words from the preceding native reset/publication stages; unrelated
// bits are preserved.
struct ProcessedPacketFields {
    std::uint32_t flags_2468{}, flags_2476{};
    float timestep{}, scalar_2668{};
    std::array<std::uint32_t, 4> vector_1520{};
    std::array<std::array<std::uint32_t, 4>, 4> matrix_1536{};
    std::uint8_t byte_1600{};
    float truck_tightness{}, scalar_2764{};
};

void publish_animation_packet(const AnimationPacketFields& source, ProcessedPacketFields& output);

} // namespace skate3::anim::input
