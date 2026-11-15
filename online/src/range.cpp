// Online play: the replay frames' range coder (skate2-net `range.rs`). See range.hpp.
#include "skate3/online/range.hpp"

#include "skate3/online/codec.hpp"

#include <algorithm>
#include <bit>

namespace skate3::online {

namespace {

constexpr std::uint32_t probability_bits = 15; // probabilities are fifteen-bit fractions
constexpr std::uint32_t one = 1u << probability_bits;
constexpr std::uint32_t top = 1u << 24; // the range is renormalised whenever it falls below this
// A context moves toward each decision by 1 / (seen + 2) until that step is this small.
constexpr std::uint32_t slowest_step = 32;
constexpr std::uint32_t max_length = 63; // the longest magnitude: 64 bits

std::size_t slot(std::uint32_t length) {
    return std::min<std::size_t>(length, IntegerContext::lengths - 1);
}

} // namespace

void BitContext::update(bool bit) {
    const std::uint32_t step = std::min<std::uint32_t>(std::uint32_t(seen) + 2, slowest_step);
    if (seen != 0xff) ++seen;
    const std::uint32_t current = zero;
    // The step is at least two, so the probability never reaches zero or one.
    const std::uint32_t moved = bit ? current - current / step : current + (one - current) / step;
    zero = std::uint16_t(std::min<std::uint32_t>(moved, 0xffff));
}

void RangeEncoder::bit(BitContext& context, bool bit) {
    const std::uint32_t bound = (range_ >> probability_bits) * context.zero;
    if (bit) {
        low_ += bound;
        range_ -= bound;
    } else {
        range_ = bound;
    }
    context.update(bit);
    normalize();
}

void RangeEncoder::direct(std::uint64_t value, std::uint32_t count) {
    for (std::uint32_t index = count; index-- > 0;) {
        range_ >>= 1;
        if ((value >> index) & 1) low_ += range_;
        normalize();
    }
}

void RangeEncoder::signed_(IntegerContext& context, std::int64_t value) {
    bit(context.zero, value != 0);
    if (value != 0) {
        bit(context.sign, value < 0);
        const std::uint64_t absolute = value < 0 ? std::uint64_t(0) - std::uint64_t(value) : std::uint64_t(value);
        magnitude(context, absolute);
    }
}

void RangeEncoder::unsigned_(IntegerContext& context, std::uint64_t value) {
    const std::uint64_t coded = value == UINT64_MAX ? UINT64_MAX : value + 1;
    magnitude(context, coded);
    // The two largest values share the largest magnitude.
    if (coded == UINT64_MAX) direct(value == UINT64_MAX ? 1 : 0, 1);
}

// A magnitude of at least one: its length past the leading one in unary, then its bits.
void RangeEncoder::magnitude(IntegerContext& context, std::uint64_t magnitude) {
    const std::uint32_t length = max_length - std::uint32_t(std::countl_zero(magnitude));
    for (std::uint32_t step = 0; step < length; ++step) bit(context.length[slot(step)], true);
    if (length < max_length) bit(context.length[slot(length)], false);
    if (length > 0) {
        bit(context.second[slot(length)], ((magnitude >> (length - 1)) & 1) == 1);
        direct(magnitude, length - 1);
    }
}

void RangeEncoder::normalize() {
    while (range_ < top) {
        range_ <<= 8;
        shift_low();
    }
}

void RangeEncoder::shift_low() {
    if (low_ < 0xFF000000ull || (low_ >> 32) != 0) {
        const std::uint8_t carry = (low_ >> 32) != 0 ? 1 : 0;
        if (started_) bytes_.push_back(std::uint8_t(cache_ + carry));
        started_ = true;
        for (std::uint32_t i = 0; i < pending_; ++i) bytes_.push_back(std::uint8_t(0xFF + carry));
        pending_ = 0;
        cache_ = std::uint8_t(low_ >> 24);
    } else {
        ++pending_;
    }
    low_ = (low_ & 0x00FFFFFFull) << 8;
}

std::vector<std::uint8_t> RangeEncoder::finish() {
    // The coder settles on the value in its last range with the most trailing zero bits.
    const std::uint64_t end = low_ + range_;
    for (int bits = 40; bits >= 0; --bits) {
        const std::uint64_t mask = (std::uint64_t(1) << bits) - 1;
        const std::uint64_t value = (low_ + mask) & ~mask;
        if (value < end) {
            low_ = value;
            break;
        }
    }
    for (int i = 0; i < 5; ++i) shift_low();
    while (!bytes_.empty() && bytes_.back() == 0) bytes_.pop_back();
    return std::move(bytes_);
}

RangeDecoder::RangeDecoder(std::span<const std::uint8_t> data) : data_(data) {
    for (int i = 0; i < 4; ++i) code_ = (code_ << 8) | next();
}

std::uint8_t RangeDecoder::next() {
    const std::uint8_t byte = at_ < data_.size() ? data_[at_] : std::uint8_t(0);
    ++at_;
    return byte;
}

bool RangeDecoder::bit(BitContext& context) {
    const std::uint32_t bound = (range_ >> probability_bits) * context.zero;
    bool bit;
    if (code_ < bound) {
        range_ = bound;
        bit = false;
    } else {
        code_ -= bound;
        range_ -= bound;
        bit = true;
    }
    context.update(bit);
    normalize();
    return bit;
}

std::uint64_t RangeDecoder::direct(std::uint32_t count) {
    std::uint64_t value = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        range_ >>= 1;
        const bool bit = code_ >= range_;
        if (bit) code_ -= range_;
        value = (value << 1) | (bit ? 1 : 0);
        normalize();
    }
    return value;
}

std::int64_t RangeDecoder::signed_(IntegerContext& context) {
    if (!bit(context.zero)) return 0;
    const bool negative = bit(context.sign);
    const std::uint64_t value = magnitude(context);
    if (negative) return static_cast<std::int64_t>(std::uint64_t(0) - value);
    if (value > std::uint64_t(INT64_MAX)) throw DecodeError("integer out of range");
    return static_cast<std::int64_t>(value);
}

std::uint64_t RangeDecoder::unsigned_(IntegerContext& context) {
    const std::uint64_t value = magnitude(context);
    if (value == UINT64_MAX) return direct(1) == 1 ? UINT64_MAX : UINT64_MAX - 1;
    return value - 1;
}

std::uint64_t RangeDecoder::magnitude(IntegerContext& context) {
    std::uint32_t length = 0;
    while (length < max_length && bit(context.length[slot(length)])) ++length;
    if (length == 0) return 1;
    const std::uint64_t second = bit(context.second[slot(length)]) ? 1 : 0;
    const std::uint64_t rest = direct(length - 1);
    return (std::uint64_t(1) << length) | (second << (length - 1)) | rest;
}

void RangeDecoder::normalize() {
    while (range_ < top) {
        range_ <<= 8;
        code_ = (code_ << 8) | next();
    }
}

} // namespace skate3::online
