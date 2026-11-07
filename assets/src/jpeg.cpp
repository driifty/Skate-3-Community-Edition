// SPDX-License-Identifier: GPL-3.0-only
// ==== saves ==== Baseline JPEG codec (jpeg.hpp), written from ITU-T T.81 (no third-party code). Stage by stage:
//   encoder: RGBA -> YCbCr (JFIF) planes padded to whole MCUs by edge replication -> chroma box downsampling -> level shift and
//            8x8 FDCT -> quantisation (Annex K tables, IJG quality scaling) -> zig-zag -> Huffman coding (Annex K.3 tables) with
//            0xFF byte stuffing -> markers (SOI, APP0 JFIF, DQT, SOF0, DHT, [DRI], SOS, entropy-coded data, EOI)
//   decoder: marker parser (DQT, DHT, SOF0/1, DRI, SOS, APP14) -> Huffman decoding MCU by MCU (restart intervals) ->
//            dequantisation and 8x8 IDCT into component planes -> centred bilinear chroma upsampling -> YCbCr (or RGB) -> RGBA
#include "skate3/assets/jpeg.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace skate3::assets {
namespace {

[[noreturn]] void fail(const std::string& what) { throw std::runtime_error("JPEG: " + what); }

// ================================================================ tables shared by both directions

// Zig-zag order: the natural (row-major) index of the k-th coefficient of a block (T.81 Figure A.6).
constexpr std::array<std::uint8_t, 64> kZigzag{
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

// Annex K.1 (luminance) and K.2 (chrominance) quantisation tables, natural order.
constexpr std::array<std::uint8_t, 64> kLumaQuant{
    16, 11, 10, 16, 24,  40,  51,  61,  12, 12, 14, 19, 26,  58,  60,  55,  14, 13, 16, 24, 40,  57,  69,  56,
    14, 17, 22, 29, 51,  87,  80,  62,  18, 22, 37, 56, 68,  109, 103, 77,  24, 35, 55, 64, 81,  104, 113, 92,
    49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};
constexpr std::array<std::uint8_t, 64> kChromaQuant{
    17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};

// Annex K.3 standard Huffman tables: the number of codes of each length 1..16, then the symbols in code order.
struct HuffmanSpec {
    std::array<std::uint8_t, 16> counts;
    std::span<const std::uint8_t> symbols;
};
constexpr std::array<std::uint8_t, 12> kDcSymbols{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
constexpr std::array<std::uint8_t, 162> kAcLumaSymbols{
    0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81,
    0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0a, 0x16, 0x17, 0x18,
    0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48,
    0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75,
    0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99,
    0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3,
    0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5,
    0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};
constexpr std::array<std::uint8_t, 162> kAcChromaSymbols{
    0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08,
    0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25,
    0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47,
    0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74,
    0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97,
    0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba,
    0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe2, 0xe3, 0xe4,
    0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};
const HuffmanSpec kDcLuma{{0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0}, kDcSymbols};
const HuffmanSpec kDcChroma{{0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0}, kDcSymbols};
const HuffmanSpec kAcLuma{{0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d}, kAcLumaSymbols};
const HuffmanSpec kAcChroma{{0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77}, kAcChromaSymbols};

// The 8-point DCT basis B[x][u] = C(u) / 2 * cos((2x + 1) u pi / 16), C(0) = 1 / sqrt(2), else 1 (T.81 A.3.3). Both 2-D transforms
// are separable products of it: F(u, v) = sum f(x, y) B[x][u] B[y][v], and f(x, y) = sum F(u, v) B[x][u] B[y][v].
using Block = std::array<float, 64>;
using Basis = std::array<std::array<float, 8>, 8>;
const Basis& dct_basis() {
    static const Basis basis = [] {
        Basis b{};
        const double pi = 3.14159265358979323846;
        for (std::size_t x = 0; x < 8; ++x)
            for (std::size_t u = 0; u < 8; ++u)
                b[x][u] = static_cast<float>((u == 0 ? std::sqrt(0.5) : 1.0) * 0.5 *
                                             std::cos(static_cast<double>((2 * x + 1) * u) * pi / 16.0));
        return b;
    }();
    return basis;
}

// Forward DCT: level-shifted samples s[y * 8 + x] -> coefficients c[v * 8 + u] (natural order). Rows first, then columns.
Block fdct(const Block& s) {
    const auto& b = dct_basis();
    Block rows{}, c{};
    for (std::size_t y = 0; y < 8; ++y)
        for (std::size_t u = 0; u < 8; ++u) {
            float sum = 0.f;
            for (std::size_t x = 0; x < 8; ++x) sum += s[y * 8 + x] * b[x][u];
            rows[y * 8 + u] = sum;
        }
    for (std::size_t v = 0; v < 8; ++v)
        for (std::size_t u = 0; u < 8; ++u) {
            float sum = 0.f;
            for (std::size_t y = 0; y < 8; ++y) sum += rows[y * 8 + u] * b[y][v];
            c[v * 8 + u] = sum;
        }
    return c;
}

// Inverse DCT: coefficients c[v * 8 + u] -> level-shifted samples s[y * 8 + x].
Block idct(const Block& c) {
    const auto& b = dct_basis();
    Block rows{}, s{};
    for (std::size_t v = 0; v < 8; ++v)
        for (std::size_t x = 0; x < 8; ++x) {
            float sum = 0.f;
            for (std::size_t u = 0; u < 8; ++u) sum += c[v * 8 + u] * b[x][u];
            rows[v * 8 + x] = sum;
        }
    for (std::size_t y = 0; y < 8; ++y)
        for (std::size_t x = 0; x < 8; ++x) {
            float sum = 0.f;
            for (std::size_t v = 0; v < 8; ++v) sum += rows[v * 8 + x] * b[y][v];
            s[y * 8 + x] = sum;
        }
    return s;
}

std::uint8_t to_byte(float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.f, 255.f))); }

// ================================================================ encoder

// IJG quality scaling: quality < 50 -> 5000 / quality percent of the Annex K table, else 200 - 2 quality percent; each entry rounded
// and clamped to 1..255 (8-bit baseline tables).
std::array<std::uint8_t, 64> scaled_quant(const std::array<std::uint8_t, 64>& base, int quality) {
    quality = std::clamp(quality, 1, 100);
    const int scale = quality < 50 ? 5000 / quality : 200 - quality * 2;
    std::array<std::uint8_t, 64> q{};
    for (std::size_t i = 0; i < 64; ++i) q[i] = static_cast<std::uint8_t>(std::clamp((base[i] * scale + 50) / 100, 1, 255));
    return q;
}

// Encoder code table (T.81 C.1 / C.2): the codes of one length are consecutive, and each longer length starts at the doubled next
// code. length 0 = the symbol has no code.
struct HuffmanCodes {
    std::array<std::uint16_t, 256> code{};
    std::array<std::uint8_t, 256> length{};
};
HuffmanCodes encoder_codes(const HuffmanSpec& spec) {
    HuffmanCodes h;
    std::uint32_t code = 0;
    std::size_t k = 0;
    for (std::uint8_t len = 1; len <= 16; ++len, code <<= 1)
        for (std::uint8_t i = 0; i < spec.counts[len - 1u]; ++i, ++code) {
            const auto symbol = spec.symbols[k++];
            h.code[symbol] = static_cast<std::uint16_t>(code);
            h.length[symbol] = len;
        }
    return h;
}

// Entropy-coded output: bits MSB first; every 0xFF byte is followed by a stuffed 0x00 (F.1.2.3).
class BitWriter {
public:
    explicit BitWriter(std::vector<std::uint8_t>* out) : out_(out) {}
    void put(std::uint32_t bits, unsigned count) { // count <= 16
        if (count == 0) return;
        acc_ = (acc_ << count) | (bits & ((1u << count) - 1));
        used_ += count;
        while (used_ >= 8) {
            used_ -= 8;
            const auto byte = static_cast<std::uint8_t>(acc_ >> used_);
            out_->push_back(byte);
            if (byte == 0xFF) out_->push_back(0x00);
        }
        acc_ &= (1u << used_) - 1;
    }
    void symbol(const HuffmanCodes& codes, unsigned s) {
        if (codes.length[s] == 0) throw std::logic_error("JPEG: symbol missing from the Huffman table");
        put(codes.code[s], codes.length[s]);
    }
    void flush() { // pad the last byte with 1 bits (before a restart marker or EOI)
        if (used_) put((1u << (8 - used_)) - 1, 8 - used_);
    }
private:
    std::vector<std::uint8_t>* out_;
    std::uint32_t acc_ = 0;
    unsigned used_ = 0;
};

// The magnitude category SSSS of a DC difference or AC coefficient (F.1.2.1), and its appended bits (a negative value: v - 1,
// low SSSS bits).
unsigned category(int v) {
    unsigned n = 0;
    for (auto a = static_cast<unsigned>(v < 0 ? -v : v); a; a >>= 1) ++n;
    return n;
}
void put_value(BitWriter& w, int v, unsigned cat) { w.put(static_cast<std::uint32_t>(v < 0 ? v - 1 : v), cat); }

// One 8x8 block: FDCT, quantise (rounded), zig-zag, then the DC difference and the AC run / size symbols (F.1.2).
void encode_block(BitWriter& w, const Block& samples, const std::array<std::uint8_t, 64>& quant, int& predictor,
                  const HuffmanCodes& dc, const HuffmanCodes& ac) {
    const Block coef = fdct(samples);
    std::array<int, 64> zz{};
    for (std::size_t k = 0; k < 64; ++k) {
        const std::size_t n = kZigzag[k];
        const int value = static_cast<int>(std::lround(coef[n] / static_cast<float>(quant[n])));
        zz[k] = k == 0 ? std::clamp(value, -1024, 1023) : std::clamp(value, -1023, 1023); // 8-bit ranges (categories 11 / 10)
    }
    const int diff = zz[0] - predictor;
    predictor = zz[0];
    const unsigned dc_cat = category(diff);
    w.symbol(dc, dc_cat);
    put_value(w, diff, dc_cat);
    unsigned run = 0;
    for (std::size_t k = 1; k < 64; ++k) {
        if (zz[k] == 0) { ++run; continue; }
        for (; run > 15; run -= 16) w.symbol(ac, 0xF0); // ZRL: sixteen zeros
        const unsigned cat = category(zz[k]);
        w.symbol(ac, run << 4 | cat);
        put_value(w, zz[k], cat);
        run = 0;
    }
    if (run) w.symbol(ac, 0x00); // EOB: the rest of the block is zero
}

void put_segment(std::vector<std::uint8_t>& out, std::uint8_t marker, const std::vector<std::uint8_t>& body) {
    const std::size_t length = body.size() + 2;
    out.insert(out.end(), {0xFF, marker, static_cast<std::uint8_t>(length >> 8), static_cast<std::uint8_t>(length & 0xFF)});
    out.insert(out.end(), body.begin(), body.end());
}

// A component as the encoder holds it: sampling factors, tables, its samples (0..255) at its own resolution over whole MCUs.
struct EncodeComponent {
    std::uint8_t id = 0, h = 1, v = 1, table = 0; // table: 0 = luminance quantisation / Huffman tables, 1 = chrominance
    std::vector<float> samples;
    std::size_t width = 0, height = 0;
    int predictor = 0;
};

// ================================================================ decoder

constexpr unsigned kFastBits = 9;                          // Huffman codes up to this long decode with one table lookup
constexpr std::size_t kMaxPixels = std::size_t{1} << 26;   // 8192 x 8192: far above any save image; a corrupt header stops here

// Decoder code table (T.81 F.2.2.3 DECODE: MAXCODE / VALPTR per length) plus a kFastBits-bit lookahead table.
struct HuffmanTable {
    bool defined = false;
    std::array<std::int32_t, 17> maxcode{};  // the largest code of each length (-1: none)
    std::array<std::int32_t, 17> valptr{};   // symbols index of a code of that length = valptr + code
    std::array<std::uint8_t, 256> symbols{};
    std::array<std::uint16_t, 1u << kFastBits> fast{}; // length << 8 | symbol for each kFastBits-bit prefix (0: longer code)
};
HuffmanTable decoder_table(std::span<const std::uint8_t> counts, std::span<const std::uint8_t> symbols) {
    HuffmanTable t;
    t.defined = true;
    std::copy(symbols.begin(), symbols.end(), t.symbols.begin());
    std::uint32_t code = 0;
    std::size_t k = 0;
    for (unsigned len = 1; len <= 16; ++len, code <<= 1) {
        const unsigned n = counts[len - 1];
        if (code + n > (1u << len)) fail("a Huffman table has more codes than its lengths allow");
        t.valptr[len] = static_cast<std::int32_t>(k) - static_cast<std::int32_t>(code);
        t.maxcode[len] = n ? static_cast<std::int32_t>(code + n - 1) : -1;
        for (unsigned i = 0; i < n; ++i, ++code, ++k)
            if (len <= kFastBits)
                for (std::uint32_t low = 0; low < (1u << (kFastBits - len)); ++low)
                    t.fast[code << (kFastBits - len) | low] = static_cast<std::uint16_t>(len << 8 | t.symbols[k]);
    }
    return t;
}

// The entropy-coded data of one scan: bits MSB first, a stuffed 0xFF 0x00 read as 0xFF. At a marker (or the end of the file) it
// feeds zero bits; consuming any of those means the data is truncated.
class BitReader {
public:
    BitReader(std::span<const std::uint8_t> file, std::size_t at) : file_(file), pos_(at) {}
    unsigned decode(const HuffmanTable& t) {
        fill();
        const std::uint32_t peek = acc_ >> 16;
        if (const unsigned f = t.fast[peek >> (16 - kFastBits)]) {
            consume(f >> 8);
            return f & 0xFF;
        }
        for (unsigned len = kFastBits + 1; len <= 16; ++len) { // no shorter code matched (the lookahead covers them)
            const auto code = static_cast<std::int32_t>(peek >> (16 - len));
            if (code <= t.maxcode[len]) {
                consume(len);
                return t.symbols[static_cast<std::size_t>(t.valptr[len] + code)];
            }
        }
        fail("invalid Huffman code");
    }
    int receive_extend(unsigned s) { // F.2.2.1 RECEIVE then EXTEND: s raw bits to a signed value
        if (s == 0) return 0;
        fill();
        const auto v = static_cast<int>(acc_ >> (32 - s));
        consume(s);
        return v < (1 << (s - 1)) ? v - (1 << s) + 1 : v;
    }
    // The next marker from the read position on: where a conforming segment's data ends (fill bytes 0xFF skipped). The file size
    // when there is none.
    std::size_t marker_at() const {
        for (std::size_t p = pos_; p + 1 < file_.size(); ++p)
            if (file_[p] == 0xFF && file_[p + 1] != 0x00 && file_[p + 1] != 0xFF) return p;
        return file_.size();
    }
    // RSTn: the leftover bits of the interval are dropped and the marker must be the expected one (n = 0..7, cycling).
    void restart(unsigned n) {
        const std::size_t at = marker_at();
        if (at + 1 >= file_.size() || file_[at + 1] != static_cast<std::uint8_t>(0xD0 + n)) fail("missing restart marker RST" + std::to_string(n));
        pos_ = at + 2;
        acc_ = 0;
        count_ = padded_ = 0;
        stopped_ = false;
    }
private:
    void fill() {
        while (count_ <= 24) {
            std::uint32_t byte = 0;
            if (!stopped_) {
                if (pos_ < file_.size() && file_[pos_] != 0xFF) byte = file_[pos_++];
                else if (pos_ + 1 < file_.size() && file_[pos_ + 1] == 0x00) { byte = 0xFF; pos_ += 2; }
                else stopped_ = true; // a marker or the end of the file: the segment ends at pos_
            }
            if (stopped_) padded_ += 8;
            acc_ |= byte << (24 - count_);
            count_ += 8;
        }
    }
    void consume(unsigned n) {
        acc_ <<= n;
        count_ -= n;
        if (padded_ > count_) fail("entropy-coded data is truncated");
    }
    std::span<const std::uint8_t> file_;
    std::size_t pos_;
    std::uint32_t acc_ = 0;   // buffered bits, MSB aligned
    unsigned count_ = 0;      // bits in acc_
    unsigned padded_ = 0;     // of those, the zero bits fed past the end of the data (always the last ones)
    bool stopped_ = false;
};

struct FrameComponent {
    std::uint8_t id = 0, h = 1, v = 1, quant = 0;
    std::uint8_t dc = 0, ac = 0;        // Huffman table selectors of the scan coding it
    std::size_t width = 0, height = 0;  // its samples: ceil(X h / Hmax) x ceil(Y v / Vmax) (T.81 A.1.1)
    std::size_t stride = 0, rows = 0;   // its plane: whole MCUs
    std::vector<std::uint8_t> plane;
    int predictor = 0;
    bool coded = false;
};

class Decoder {
public:
    // SOF0 / SOF1: size, components and their sampling factors; the planes are allocated over whole MCUs.
    void frame(std::span<const std::uint8_t> seg) {
        if (!comps_.empty()) fail("more than one frame header");
        if (seg.size() < 6) fail("short frame header");
        width_ = static_cast<std::uint32_t>(seg[3] << 8 | seg[4]);
        height_ = static_cast<std::uint32_t>(seg[1] << 8 | seg[2]);
        const std::size_t n = seg[5];
        if (seg[0] != 8) fail("only 8-bit samples are supported");
        if (height_ == 0) fail("a height given by DNL is not supported");
        if (width_ == 0) fail("zero image width");
        if (n != 1 && n != 3) fail("only 1- or 3-component images are supported");
        if (seg.size() != 6 + 3 * n) fail("bad frame header length");
        if (static_cast<std::size_t>(width_) * height_ > kMaxPixels) fail("image too large");
        for (std::size_t i = 0; i < n; ++i) {
            FrameComponent c;
            c.id = seg[6 + 3 * i];
            c.h = static_cast<std::uint8_t>(seg[7 + 3 * i] >> 4);
            c.v = static_cast<std::uint8_t>(seg[7 + 3 * i] & 15);
            c.quant = seg[8 + 3 * i];
            if (c.h < 1 || c.h > 2 || c.v < 1 || c.v > 2) fail("sampling factors other than 1 or 2 are not supported");
            if (c.quant > 3) fail("bad quantisation table selector");
            for (const auto& other : comps_)
                if (other.id == c.id) fail("repeated component id");
            hmax_ = std::max<unsigned>(hmax_, c.h);
            vmax_ = std::max<unsigned>(vmax_, c.v);
            comps_.push_back(std::move(c));
        }
        mcus_x_ = (width_ + 8 * hmax_ - 1) / (8 * hmax_);
        mcus_y_ = (height_ + 8 * vmax_ - 1) / (8 * vmax_);
        for (auto& c : comps_) {
            c.width = (width_ * c.h + hmax_ - 1) / hmax_;
            c.height = (height_ * c.v + vmax_ - 1) / vmax_;
            c.stride = mcus_x_ * c.h * 8;
            c.rows = mcus_y_ * c.v * 8;
            c.plane.assign(c.stride * c.rows, 0);
        }
    }
    // DQT: one or more tables, 8- or 16-bit entries in zig-zag order (kept in natural order).
    void quant(std::span<const std::uint8_t> seg) {
        for (std::size_t p = 0; p < seg.size();) {
            const unsigned precision = seg[p] >> 4, id = seg[p] & 15;
            const std::size_t bytes = precision ? 128 : 64;
            if (precision > 1 || id > 3 || p + 1 + bytes > seg.size()) fail("bad quantisation table");
            for (std::size_t k = 0; k < 64; ++k)
                quant_[id][kZigzag[k]] = static_cast<std::uint16_t>(precision ? seg[p + 1 + 2 * k] << 8 | seg[p + 2 + 2 * k] : seg[p + 1 + k]);
            quant_defined_[id] = true;
            p += 1 + bytes;
        }
    }
    // DHT: one or more tables (class 0 = DC, 1 = AC; ids 0..3, the extended-process limit).
    void huffman(std::span<const std::uint8_t> seg) {
        for (std::size_t p = 0; p < seg.size();) {
            if (p + 17 > seg.size()) fail("short Huffman table");
            const unsigned table_class = seg[p] >> 4, id = seg[p] & 15;
            if (table_class > 1 || id > 3) fail("bad Huffman table class or id");
            const auto counts = seg.subspan(p + 1, 16);
            std::size_t total = 0;
            for (const auto c : counts) total += c;
            if (total > 256 || p + 17 + total > seg.size()) fail("bad Huffman table symbol count");
            (table_class ? ac_ : dc_)[id] = decoder_table(counts, seg.subspan(p + 17, total));
            p += 17 + total;
        }
    }
    void restart_interval(std::span<const std::uint8_t> seg) {
        if (seg.size() != 2) fail("bad restart interval segment");
        restart_interval_ = static_cast<std::size_t>(seg[0] << 8 | seg[1]);
    }
    // APP14 "Adobe": its transform flag says whether 3 components are YCbCr (1) or plain RGB (0).
    void adobe(std::span<const std::uint8_t> seg) {
        if (seg.size() >= 12 && std::memcmp(seg.data(), "Adobe", 5) == 0) adobe_transform_ = seg[11];
    }
    // SOS: the scan header, then the entropy-coded MCUs that follow it in the file (from `at`). Returns where the data ends.
    std::size_t scan(std::span<const std::uint8_t> seg, std::span<const std::uint8_t> file, std::size_t at) {
        if (comps_.empty()) fail("scan before the frame header");
        const std::size_t n = seg.empty() ? 0u : seg[0];
        if (n < 1 || n > comps_.size() || seg.size() != 4 + 2 * n) fail("bad scan header");
        std::vector<FrameComponent*> in_scan;
        for (std::size_t i = 0; i < n; ++i) {
            const auto it = std::find_if(comps_.begin(), comps_.end(), [&](const FrameComponent& c) { return c.id == seg[1 + 2 * i]; });
            if (it == comps_.end() || std::find(in_scan.begin(), in_scan.end(), &*it) != in_scan.end())
                fail("the scan names an unknown or repeated component");
            it->dc = static_cast<std::uint8_t>(seg[2 + 2 * i] >> 4);
            it->ac = static_cast<std::uint8_t>(seg[2 + 2 * i] & 15);
            if (it->dc > 3 || it->ac > 3 || !dc_[it->dc].defined || !ac_[it->ac].defined) fail("the scan uses an undefined Huffman table");
            if (!quant_defined_[it->quant]) fail("a component uses an undefined quantisation table");
            in_scan.push_back(&*it);
        }
        if (seg[1 + 2 * n] != 0 || seg[2 + 2 * n] != 63 || seg[3 + 2 * n] != 0)
            fail("not a sequential scan (spectral selection or successive approximation)");
        // MCUs: a single-component scan is that component's blocks one by one (A.2.2); an interleaved one, h x v blocks of each
        // component per MCU in scan order (A.2.3).
        const bool single = n == 1;
        const std::size_t across = single ? (in_scan[0]->width + 7) / 8 : mcus_x_;
        const std::size_t down = single ? (in_scan[0]->height + 7) / 8 : mcus_y_;
        BitReader bits(file, at);
        for (auto* c : in_scan) c->predictor = 0;
        unsigned next_restart = 0;
        for (std::size_t m = 0; m < across * down; ++m) {
            if (restart_interval_ && m && m % restart_interval_ == 0) {
                bits.restart(next_restart);
                next_restart = (next_restart + 1) & 7;
                for (auto* c : in_scan) c->predictor = 0;
            }
            const std::size_t mx = m % across, my = m / across;
            if (single) {
                decode_block(bits, *in_scan[0], mx, my);
                continue;
            }
            for (auto* c : in_scan)
                for (std::size_t by = 0; by < c->v; ++by)
                    for (std::size_t bx = 0; bx < c->h; ++bx) decode_block(bits, *c, mx * c->h + bx, my * c->v + by);
        }
        for (auto* c : in_scan) c->coded = true;
        ++scans;
        return bits.marker_at();
    }
    // Upsample each component to the image size and convert to RGBA.
    JpegImage image() const {
        if (comps_.empty() || scans == 0) fail("no image data");
        for (const auto& c : comps_)
            if (!c.coded) fail("a component is never coded");
        const std::size_t w = width_, h = height_;
        std::vector<std::vector<std::uint8_t>> full;
        for (const auto& c : comps_) full.push_back(upsample(c, w, h));
        const bool rgb = comps_.size() == 3 &&
                         (adobe_transform_ == 0 || (comps_[0].id == 'R' && comps_[1].id == 'G' && comps_[2].id == 'B'));
        JpegImage img{width_, height_, std::vector<std::uint8_t>(w * h * 4)};
        for (std::size_t i = 0; i < w * h; ++i) {
            auto* px = &img.rgba[i * 4];
            px[3] = 255;
            if (comps_.size() == 1) { px[0] = px[1] = px[2] = full[0][i]; continue; }
            if (rgb) { px[0] = full[0][i]; px[1] = full[1][i]; px[2] = full[2][i]; continue; }
            // JFIF YCbCr -> RGB
            const float y = full[0][i], cb = full[1][i] - 128.f, cr = full[2][i] - 128.f;
            px[0] = to_byte(y + 1.402f * cr);
            px[1] = to_byte(y - 0.344136f * cb - 0.714136f * cr);
            px[2] = to_byte(y + 1.772f * cb);
        }
        return img;
    }
    std::size_t scans = 0;
private:
    // One block: the DC difference and the AC run / size symbols, dequantised, inverse transformed, stored in the plane.
    void decode_block(BitReader& bits, FrameComponent& c, std::size_t bx, std::size_t by) {
        const auto& q = quant_[c.quant];
        Block coef{};
        const unsigned t = bits.decode(dc_[c.dc]);
        if (t > 11) fail("bad DC magnitude category");
        c.predictor += bits.receive_extend(t);
        if (c.predictor < -32768 || c.predictor > 32767) fail("DC value out of range");
        coef[0] = static_cast<float>(c.predictor) * q[0];
        for (std::size_t k = 1; k < 64;) {
            const unsigned rs = bits.decode(ac_[c.ac]), run = rs >> 4, size = rs & 15;
            if (size == 0) {
                if (run != 15) break; // EOB
                k += 16;              // ZRL
                continue;
            }
            k += run;
            if (k > 63) fail("AC coefficients run past the end of a block");
            coef[kZigzag[k]] = static_cast<float>(bits.receive_extend(size)) * q[kZigzag[k]];
            ++k;
        }
        const Block s = idct(coef);
        for (std::size_t y = 0; y < 8; ++y)
            for (std::size_t x = 0; x < 8; ++x) c.plane[(by * 8 + y) * c.stride + bx * 8 + x] = to_byte(s[y * 8 + x] + 128.f);
    }
    // A component at the image size: copied when it is not subsampled, else centred bilinear interpolation between its samples
    // (for 2:1 the 3/4 nearer + 1/4 farther filter), edges clamped to its own samples.
    std::vector<std::uint8_t> upsample(const FrameComponent& c, std::size_t w, std::size_t h) const {
        std::vector<std::uint8_t> out(w * h);
        if (c.h == hmax_ && c.v == vmax_) {
            for (std::size_t y = 0; y < h; ++y) std::copy_n(&c.plane[y * c.stride], w, &out[y * w]);
            return out;
        }
        struct Tap { std::size_t a, b; float f; };
        const auto taps = [](std::size_t n, std::size_t samples, unsigned factor, unsigned max_factor) {
            std::vector<Tap> t(n);
            for (std::size_t i = 0; i < n; ++i) {
                const double at = (static_cast<double>(i) + 0.5) * factor / max_factor - 0.5, base = std::floor(at);
                const auto clamp = [&](double v) { return static_cast<std::size_t>(std::clamp(v, 0.0, static_cast<double>(samples - 1))); };
                t[i] = {clamp(base), clamp(base + 1), static_cast<float>(at - base)};
            }
            return t;
        };
        const auto tx = taps(w, c.width, c.h, hmax_), ty = taps(h, c.height, c.v, vmax_);
        for (std::size_t y = 0; y < h; ++y) {
            const auto* r0 = &c.plane[ty[y].a * c.stride];
            const auto* r1 = &c.plane[ty[y].b * c.stride];
            for (std::size_t x = 0; x < w; ++x) {
                const auto& t = tx[x];
                const float top = r0[t.a] + (r0[t.b] - r0[t.a]) * t.f, bottom = r1[t.a] + (r1[t.b] - r1[t.a]) * t.f;
                out[y * w + x] = to_byte(top + (bottom - top) * ty[y].f);
            }
        }
        return out;
    }
    std::vector<FrameComponent> comps_;
    std::uint32_t width_ = 0, height_ = 0;
    unsigned hmax_ = 1, vmax_ = 1;
    std::size_t mcus_x_ = 0, mcus_y_ = 0, restart_interval_ = 0;
    std::array<std::array<std::uint16_t, 64>, 4> quant_{};
    std::array<bool, 4> quant_defined_{};
    std::array<HuffmanTable, 4> dc_{}, ac_{};
    int adobe_transform_ = -1; // -1: no Adobe segment
};

} // namespace

// ================================================================ encode

std::vector<std::uint8_t> encode_jpeg(const JpegImage& image, int quality, const JpegEncodeOptions& options) {
    const std::size_t w = image.width, h = image.height;
    if (w == 0 || h == 0 || w > 65535 || h > 65535) throw std::invalid_argument("encode_jpeg: the image size must be 1..65535");
    if (image.rgba.size() < w * h * 4) throw std::invalid_argument("encode_jpeg: rgba holds fewer than width x height pixels");

    // Stage 1: tables. Quantisation: Annex K scaled by the quality; Huffman: the Annex K.3 standard tables.
    const std::array<std::array<std::uint8_t, 64>, 2> quant{scaled_quant(kLumaQuant, quality), scaled_quant(kChromaQuant, quality)};
    static const std::array<HuffmanCodes, 2> dc_codes{encoder_codes(kDcLuma), encoder_codes(kDcChroma)};
    static const std::array<HuffmanCodes, 2> ac_codes{encoder_codes(kAcLuma), encoder_codes(kAcChroma)};

    // Stage 2: components and sampling factors (4:2:0: luma 2 x 2, chroma 1 x 1); the MCU grid covers the image.
    const bool gray = options.sampling == JpegSampling::gray;
    const std::uint8_t luma_factor = options.sampling == JpegSampling::ycbcr420 ? 2 : 1;
    std::vector<EncodeComponent> comps(gray ? 1 : 3);
    comps[0].id = 1;
    comps[0].h = comps[0].v = luma_factor;
    for (std::size_t i = 1; i < comps.size(); ++i) {
        comps[i].id = static_cast<std::uint8_t>(i + 1);
        comps[i].table = 1;
    }
    const std::size_t mcu = 8u * luma_factor, mcus_x = (w + mcu - 1) / mcu, mcus_y = (h + mcu - 1) / mcu;
    const std::size_t pw = mcus_x * mcu, ph = mcus_y * mcu;

    // Stage 3: colour conversion (JFIF: Y = 0.299 R + 0.587 G + 0.114 B, Cb / Cr centred on 128) at full resolution over the padded
    // size, the padding repeating the last column / row; then each component box-averaged down to its own resolution.
    std::array<std::vector<float>, 3> full;
    for (std::size_t i = 0; i < comps.size(); ++i) full[i].resize(pw * ph);
    for (std::size_t y = 0; y < ph; ++y)
        for (std::size_t x = 0; x < pw; ++x) {
            const auto* px = &image.rgba[(std::min(y, h - 1) * w + std::min(x, w - 1)) * 4];
            const float r = px[0], g = px[1], b = px[2];
            const std::size_t at = y * pw + x;
            full[0][at] = 0.299f * r + 0.587f * g + 0.114f * b;
            if (gray) continue;
            full[1][at] = -0.168736f * r - 0.331264f * g + 0.5f * b + 128.f;
            full[2][at] = 0.5f * r - 0.418688f * g - 0.081312f * b + 128.f;
        }
    for (std::size_t i = 0; i < comps.size(); ++i) {
        auto& c = comps[i];
        const std::size_t fx = luma_factor / c.h, fy = luma_factor / c.v;
        c.width = pw / fx;
        c.height = ph / fy;
        if (fx == 1 && fy == 1) { c.samples = std::move(full[i]); continue; }
        c.samples.assign(c.width * c.height, 0.f);
        for (std::size_t y = 0; y < c.height; ++y)
            for (std::size_t x = 0; x < c.width; ++x) {
                float sum = 0.f;
                for (std::size_t dy = 0; dy < fy; ++dy)
                    for (std::size_t dx = 0; dx < fx; ++dx) sum += full[i][(y * fy + dy) * pw + x * fx + dx];
                c.samples[y * c.width + x] = sum / static_cast<float>(fx * fy);
            }
    }

    // Stage 4: the headers. SOI; APP0 JFIF 1.01 (no density units, 1:1, no embedded thumbnail); DQT; SOF0; DHT; DRI; SOS.
    std::vector<std::uint8_t> out;
    out.reserve(w * h / 2 + 1024);
    out.insert(out.end(), {0xFF, 0xD8});
    put_segment(out, 0xE0, {'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0});
    std::vector<std::uint8_t> dqt;
    for (std::uint8_t t = 0; t < (gray ? 1 : 2); ++t) {
        dqt.push_back(t); // 8-bit entries, table t
        for (std::size_t k = 0; k < 64; ++k) dqt.push_back(quant[t][kZigzag[k]]);
    }
    put_segment(out, 0xDB, dqt);
    std::vector<std::uint8_t> sof{8, static_cast<std::uint8_t>(h >> 8), static_cast<std::uint8_t>(h & 0xFF),
                                  static_cast<std::uint8_t>(w >> 8), static_cast<std::uint8_t>(w & 0xFF),
                                  static_cast<std::uint8_t>(comps.size())};
    for (const auto& c : comps) sof.insert(sof.end(), {c.id, static_cast<std::uint8_t>(c.h << 4 | c.v), c.table});
    put_segment(out, 0xC0, sof);
    std::vector<std::uint8_t> dht;
    for (std::uint8_t t = 0; t < (gray ? 1 : 2); ++t)
        for (std::uint8_t table_class = 0; table_class < 2; ++table_class) {
            const HuffmanSpec& spec = table_class ? (t ? kAcChroma : kAcLuma) : (t ? kDcChroma : kDcLuma);
            dht.push_back(static_cast<std::uint8_t>(table_class << 4 | t));
            dht.insert(dht.end(), spec.counts.begin(), spec.counts.end());
            dht.insert(dht.end(), spec.symbols.begin(), spec.symbols.end());
        }
    put_segment(out, 0xC4, dht);
    if (options.restart_interval)
        put_segment(out, 0xDD, {static_cast<std::uint8_t>(options.restart_interval >> 8), static_cast<std::uint8_t>(options.restart_interval & 0xFF)});
    std::vector<std::uint8_t> sos{static_cast<std::uint8_t>(comps.size())};
    for (const auto& c : comps) sos.insert(sos.end(), {c.id, static_cast<std::uint8_t>(c.table << 4 | c.table)});
    sos.insert(sos.end(), {0, 63, 0}); // Ss, Se, Ah / Al: the whole block, no successive approximation
    put_segment(out, 0xDA, sos);

    // Stage 5: the entropy-coded MCUs (interleaved; a gray image's single-component scan is the same raster of 8x8 blocks), with
    // RSTn after every restart_interval MCUs when asked for. Then EOI.
    BitWriter bits(&out);
    unsigned next_restart = 0;
    for (std::size_t m = 0; m < mcus_x * mcus_y; ++m) {
        if (options.restart_interval && m && m % options.restart_interval == 0) {
            bits.flush();
            out.insert(out.end(), {0xFF, static_cast<std::uint8_t>(0xD0 + next_restart)});
            next_restart = (next_restart + 1) & 7;
            for (auto& c : comps) c.predictor = 0;
        }
        const std::size_t mx = m % mcus_x, my = m / mcus_x;
        for (auto& c : comps)
            for (std::size_t by = 0; by < c.v; ++by)
                for (std::size_t bx = 0; bx < c.h; ++bx) {
                    const std::size_t x0 = (mx * c.h + bx) * 8, y0 = (my * c.v + by) * 8;
                    Block s{};
                    for (std::size_t y = 0; y < 8; ++y)
                        for (std::size_t x = 0; x < 8; ++x) s[y * 8 + x] = c.samples[(y0 + y) * c.width + x0 + x] - 128.f;
                    encode_block(bits, s, quant[c.table], c.predictor, dc_codes[c.table], ac_codes[c.table]);
                }
    }
    bits.flush();
    out.insert(out.end(), {0xFF, 0xD9});
    return out;
}

std::vector<std::uint8_t> encode_jpeg_under(const JpegImage& image, std::size_t limit) {
    std::vector<std::uint8_t> jpeg;
    for (int quality = 75; quality >= 5; quality -= 10) { // RECOVERED (TU3 0x82716B98 / 0x82716CA8)
        jpeg = encode_jpeg(image, quality);
        if (jpeg.size() < limit) break;
    }
    return jpeg;
}

// ================================================================ decode

JpegImage decode_jpeg(std::span<const std::uint8_t> d) {
    if (d.size() < 2 || d[0] != 0xFF || d[1] != 0xD8) fail("no SOI marker (not a JPEG)");
    Decoder dec;
    std::size_t pos = 2;
    for (;;) {
        if (pos >= d.size()) { // a missing EOI after complete scans is tolerated
            if (dec.scans) break;
            fail("the file ends before the image data");
        }
        if (d[pos] != 0xFF) fail("expected a marker at byte " + std::to_string(pos));
        while (pos < d.size() && d[pos] == 0xFF) ++pos; // fill bytes
        if (pos >= d.size()) fail("the file ends inside a marker");
        const std::uint8_t m = d[pos++];
        if (m == 0xD9) break;                                     // EOI
        if ((m >= 0xD0 && m <= 0xD7) || m == 0x01) continue;      // a stray RSTn / TEM: no length, ignored
        if (m == 0x00 || m == 0xD8) fail("unexpected marker");
        if (pos + 2 > d.size()) fail("truncated segment length");
        const std::size_t length = static_cast<std::size_t>(d[pos] << 8 | d[pos + 1]);
        if (length < 2 || pos + length > d.size()) fail("a segment runs past the end of the file");
        const auto seg = d.subspan(pos + 2, length - 2);
        pos += length;
        switch (m) {
        case 0xC0: case 0xC1: dec.frame(seg); break; // SOF0 baseline / SOF1 extended sequential, Huffman
        case 0xC2: case 0xC6: fail("progressive JPEG is not supported");
        case 0xC3: case 0xC7: fail("lossless JPEG is not supported");
        case 0xC5: case 0xDE: case 0xDF: fail("hierarchical JPEG is not supported");
        case 0xC8: fail("JPEG extension frames are not supported");
        case 0xC9: case 0xCA: case 0xCB: case 0xCC: case 0xCD: case 0xCE: case 0xCF: fail("arithmetic-coded JPEG is not supported");
        case 0xC4: dec.huffman(seg); break;
        case 0xDB: dec.quant(seg); break;
        case 0xDD: dec.restart_interval(seg); break;
        case 0xDA: pos = dec.scan(seg, d, pos); break;
        case 0xDC: fail("DNL is not supported");
        case 0xEE: dec.adobe(seg); break;
        default: break; // APPn, COM, JPGn: nothing the image needs
        }
    }
    return dec.image();
}

// ================================================================ HOST: resize

JpegImage resize_bilinear(const JpegImage& src, std::uint32_t width, std::uint32_t height) {
    if (!src.width || !src.height || src.rgba.size() < static_cast<std::size_t>(src.width) * src.height * 4)
        throw std::invalid_argument("resize_bilinear: empty or short source image");
    if (!width || !height) throw std::invalid_argument("resize_bilinear: zero target size");
    // Per-axis taps: (source index, weight) lists for each output index.
    struct Tap { std::size_t index; float weight; };
    const auto taps = [](std::size_t from, std::size_t to) {
        std::vector<std::vector<Tap>> out(to);
        const double scale = static_cast<double>(from) / static_cast<double>(to);
        for (std::size_t o = 0; o < to; ++o) {
            if (to < from) { // shrinking: the box [o, o + 1) * scale, each source pixel weighted by its overlap
                const double lo = static_cast<double>(o) * scale, hi = static_cast<double>(o + 1) * scale;
                for (auto i = static_cast<std::size_t>(lo); i < from && static_cast<double>(i) < hi; ++i) {
                    const double cover = std::min(hi, static_cast<double>(i + 1)) - std::max(lo, static_cast<double>(i));
                    if (cover > 0) out[o].push_back({i, static_cast<float>(cover / scale)});
                }
            } else { // growing (or the same size): linear interpolation at the output pixel's centre
                const double at = (static_cast<double>(o) + 0.5) * scale - 0.5, base = std::floor(at), f = at - base;
                const auto clamp = [&](double i) { return static_cast<std::size_t>(std::clamp(i, 0.0, static_cast<double>(from - 1))); };
                out[o].push_back({clamp(base), static_cast<float>(1.0 - f)});
                if (f > 0) out[o].push_back({clamp(base + 1), static_cast<float>(f)});
            }
        }
        return out;
    };
    const auto tx = taps(src.width, width), ty = taps(src.height, height);
    // Horizontal pass into floats (source rows x output columns), then the vertical pass into the output bytes.
    const std::size_t sw = src.width, sh = src.height, w = width, h = height;
    std::vector<float> rows(sh * w * 4, 0.f);
    for (std::size_t y = 0; y < sh; ++y)
        for (std::size_t x = 0; x < w; ++x)
            for (const auto& t : tx[x])
                for (std::size_t ch = 0; ch < 4; ++ch) rows[(y * w + x) * 4 + ch] += t.weight * src.rgba[(y * sw + t.index) * 4 + ch];
    JpegImage out{width, height, std::vector<std::uint8_t>(w * h * 4)};
    for (std::size_t y = 0; y < h; ++y)
        for (std::size_t x = 0; x < w; ++x)
            for (std::size_t ch = 0; ch < 4; ++ch) {
                float sum = 0.f;
                for (const auto& t : ty[y]) sum += t.weight * rows[(t.index * w + x) * 4 + ch];
                out.rgba[(y * w + x) * 4 + ch] = to_byte(sum);
            }
    return out;
}

} // namespace skate3::assets
