#pragma once
// Online play: the byte codec of the Skate 2 Rust port's online protocol (skate2-net `codec.rs`): little-endian
// scalars, LEB128 varints, zigzag integers and length-prefixed byte strings.
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::online {

// A malformed or truncated message.
struct DecodeError : std::runtime_error {
    explicit DecodeError(const char* what) : std::runtime_error(what) {}
};

inline std::uint64_t zigzag(std::int64_t value) {
    return (static_cast<std::uint64_t>(value) << 1) ^ static_cast<std::uint64_t>(value >> 63);
}

inline std::int64_t unzigzag(std::uint64_t value) {
    return static_cast<std::int64_t>(value >> 1) ^ -static_cast<std::int64_t>(value & 1);
}

class Writer {
public:
    void u8(std::uint8_t value) { buf_.push_back(value); }
    void boolean(bool value) { buf_.push_back(value ? 1 : 0); }
    void u16(std::uint16_t value) {
        buf_.push_back(std::uint8_t(value));
        buf_.push_back(std::uint8_t(value >> 8));
    }
    void u32(std::uint32_t value) {
        for (int shift = 0; shift < 32; shift += 8) buf_.push_back(std::uint8_t(value >> shift));
    }
    void u64(std::uint64_t value) {
        for (int shift = 0; shift < 64; shift += 8) buf_.push_back(std::uint8_t(value >> shift));
    }
    void f32(float value) {
        std::uint32_t bits;
        std::memcpy(&bits, &value, sizeof bits);
        u32(bits);
    }
    void varint(std::uint64_t value) {
        for (;;) {
            const std::uint8_t byte = std::uint8_t(value & 0x7f);
            value >>= 7;
            if (value == 0) {
                buf_.push_back(byte);
                return;
            }
            buf_.push_back(std::uint8_t(byte | 0x80));
        }
    }
    void signed_(std::int64_t value) { varint(zigzag(value)); }
    // A length-prefixed byte string.
    void bytes(std::span<const std::uint8_t> value) {
        varint(value.size());
        raw(value);
    }
    void string(std::string_view value) { bytes(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(value.data()), value.size())); }
    // Bytes without a length, for a field whose size the reader knows.
    void raw(std::span<const std::uint8_t> value) { buf_.insert(buf_.end(), value.begin(), value.end()); }

    std::size_t size() const { return buf_.size(); }
    const std::vector<std::uint8_t>& data() const { return buf_; }
    std::vector<std::uint8_t> take() { return std::move(buf_); }

private:
    std::vector<std::uint8_t> buf_;
};

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> data) : data_(data) {}

    std::size_t remaining() const { return data_.size() - at_; }
    bool empty() const { return at_ == data_.size(); }
    // Fails unless every byte was read.
    void finish() const {
        if (!empty()) throw DecodeError("trailing bytes");
    }
    std::span<const std::uint8_t> raw(std::size_t count) {
        if (count > remaining()) throw DecodeError("truncated");
        const auto slice = data_.subspan(at_, count);
        at_ += count;
        return slice;
    }
    std::uint8_t u8() { return raw(1)[0]; }
    bool boolean() {
        const std::uint8_t value = u8();
        if (value > 1) throw DecodeError("invalid boolean");
        return value == 1;
    }
    std::uint16_t u16() {
        const auto b = raw(2);
        return std::uint16_t(b[0] | (b[1] << 8));
    }
    std::uint32_t u32() {
        const auto b = raw(4);
        return std::uint32_t(b[0]) | (std::uint32_t(b[1]) << 8) | (std::uint32_t(b[2]) << 16) | (std::uint32_t(b[3]) << 24);
    }
    std::uint64_t u64() {
        const std::uint64_t low = u32();
        return low | (std::uint64_t(u32()) << 32);
    }
    float f32() {
        const std::uint32_t bits = u32();
        float value;
        std::memcpy(&value, &bits, sizeof value);
        return value;
    }
    std::uint64_t varint() {
        std::uint64_t value = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            const std::uint8_t byte = u8();
            value |= std::uint64_t(byte & 0x7f) << shift;
            if ((byte & 0x80) == 0) return value;
        }
        throw DecodeError("varint too long");
    }
    std::uint32_t varint_u32() {
        const std::uint64_t value = varint();
        if (value > 0xffffffffull) throw DecodeError("varint exceeds 32 bits");
        return std::uint32_t(value);
    }
    std::size_t len(std::size_t max) {
        const std::uint64_t length = varint();
        if (length > max || length > remaining()) throw DecodeError("length out of range");
        return std::size_t(length);
    }
    std::int64_t signed_() { return unzigzag(varint()); }
    std::int32_t signed_i32(const char* what) {
        const std::int64_t value = signed_();
        if (value < INT32_MIN || value > INT32_MAX) throw DecodeError(what);
        return std::int32_t(value);
    }
    std::span<const std::uint8_t> bytes(std::size_t max) { return raw(len(max)); }
    std::string string(std::size_t max) {
        const auto b = bytes(max);
        return std::string(reinterpret_cast<const char*>(b.data()), b.size());
    }

private:
    std::span<const std::uint8_t> data_;
    std::size_t at_ = 0;
};

} // namespace skate3::online
