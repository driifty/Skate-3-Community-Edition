#pragma once
// Online play: the adaptive binary range coder of the replay frames (skate2-net `range.rs`; the LZMA coder's
// arithmetic: a 32-bit range over a byte stream that carries into the bytes already out). Each decision is coded with
// the probability its context has learnt so far in the same message; every message starts its contexts afresh.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace skate3::online {

// The probability that one kind of binary decision is zero, as learnt from those seen.
struct BitContext {
    std::uint16_t zero = 1 << 14;
    std::uint8_t seen = 0;
    void update(bool bit);
};

// The contexts of one kind of integer: whether it is zero, its sign, its magnitude's length in bits (unary, a context
// per step), and for each length the bit after the leading one; the lower bits go as they are.
struct IntegerContext {
    static constexpr std::size_t lengths = 24;
    BitContext zero;
    BitContext sign;
    std::array<BitContext, lengths> length;
    std::array<BitContext, lengths> second;
};

class RangeEncoder {
public:
    void bit(BitContext& context, bool bit);
    // The low `count` bits of `value`, most significant first, each as likely zero as one.
    void direct(std::uint64_t value, std::uint32_t count);
    void signed_(IntegerContext& context, std::int64_t value);
    void unsigned_(IntegerContext& context, std::uint64_t value);
    // The message's bytes (trailing zero bytes left out: the decoder reads zeros past the end).
    std::vector<std::uint8_t> finish();

private:
    void magnitude(IntegerContext& context, std::uint64_t magnitude);
    void normalize();
    void shift_low();

    std::uint64_t low_ = 0;
    std::uint32_t range_ = 0xffffffffu;
    std::uint8_t cache_ = 0;
    std::uint32_t pending_ = 0;
    bool started_ = false;
    std::vector<std::uint8_t> bytes_;
};

class RangeDecoder {
public:
    explicit RangeDecoder(std::span<const std::uint8_t> data);
    bool bit(BitContext& context);
    std::uint64_t direct(std::uint32_t count);
    std::int64_t signed_(IntegerContext& context);    // throws DecodeError for a malformed magnitude
    std::uint64_t unsigned_(IntegerContext& context); // throws DecodeError for a malformed magnitude

private:
    std::uint64_t magnitude(IntegerContext& context);
    std::uint8_t next();
    void normalize();

    std::span<const std::uint8_t> data_;
    std::size_t at_ = 0;
    std::uint32_t range_ = 0xffffffffu;
    std::uint32_t code_ = 0;
};

} // namespace skate3::online
