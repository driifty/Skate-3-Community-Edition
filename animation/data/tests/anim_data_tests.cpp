// skate3_anim_data tests.
//   (no arguments)                      synthetic contracts: SHA-256, FastString,
//                                       VBR bit unpacking, header/constant decode,
//                                       malformed-bank rejection.
//   --stock ASSET_ROOT                  owned stock banks: load, identities,
//                                       named clips/poses, lazy cache, metadata.
//   --hands ASSET_ROOT                  owned retail hand banks (RAW decode,
//                                       simulation vs presentation rest pose)
//                                       and the body clips' blend-pose streams.
//   --rust-parity ASSET_ROOT FRAMES METADATA
//                                       every clip and named pose of both banks
//                                       word-for-word against the unchanged Rust
//                                       reference export (tools/rust_reference),
//                                       plus the per-record metadata listing.
#include "skate3/anim/abin.hpp"
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/animation_frames.hpp"
#include "skate3/anim/animation_metadata.hpp"
#include "skate3/anim/sha256.hpp"
#include "skate3/anim/vbr.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace skate3::anim;

namespace {

int failures = 0;

void check(bool condition, const std::string& what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

template <class F>
bool throws(F&& f) {
    try {
        f();
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

std::uint32_t bits(float v) { return std::bit_cast<std::uint32_t>(v); }

void put_u16(std::vector<std::uint8_t>& b, std::size_t at, std::uint16_t v) {
    b[at] = static_cast<std::uint8_t>(v >> 8);
    b[at + 1] = static_cast<std::uint8_t>(v);
}
void put_u32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (24 - 8 * i));
}

// ---------------------------------------------------------------- synthetic

void test_sha256() {
    const auto digest = [](std::string_view text) {
        return sha256_hex(std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
    };
    check(digest("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 empty");
    check(digest("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 abc");
    check(digest("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
              "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
          "sha256 two-block padding");
}

void test_fast_string() {
    // 'A','B','C' are digits 11, 12, 13 in base 38, most significant first.
    const std::uint32_t abc = 11u * 79235168u + 12u * 2085136u + 13u * 54872u;
    std::vector<std::uint8_t> bytes(12, 0);
    put_u32(bytes, 0, abc);
    put_u32(bytes, 4, 0);
    put_u32(bytes, 8, 0xffffffffu); // first digit 54 > 37
    const abin::Reader r(bytes);
    check(r.name(0, 2) == "ABC", "FastString decodes ABC with zero padding word");
    check(throws([&] { r.name(8, 1); }), "FastString rejects digit outside the alphabet");
    put_u32(bytes, 8, 5); // leading zero digit with nonzero remainder
    check(throws([&] { r.name(8, 1); }), "FastString rejects nonzero padding");
    check(throws([&] { r.u32(10); }), "Reader rejects read past end");
    const abin::Reader sub = r.bounded({4, 8});
    check(throws([&] { sub.u32(0); }) && sub.u32(4) == 0 && throws([&] { sub.u8(8); }), "bounded reader limits");
}

void test_bits() {
    // Ported from the reference vbr/tests/bits.rs.
    // Widths 3,0,2: selector bits 11, packed negative 5 = 1010 and positive 2 = 101.
    const std::uint8_t a[] = {2, 3, 0x5a};
    const std::uint32_t wa[] = {0x0203};
    const auto values = vbr::unpack(a, wa);
    check(values.size() == 1 && values[0][0] == -5.f && values[0][1] == 0.f && values[0][2] == 2.f,
          "zero width consumes no selector; sign/magnitude");
    const std::uint8_t z[] = {1, 1, 0};
    const std::uint32_t wz[] = {1};
    check(bits(vbr::unpack(z, wz)[0][0]) == 0x80000000u, "negative zero preserved");
    // Nine width-15 coefficients consume nine sign+magnitude 16-bit words.
    std::vector<std::uint8_t> bytes = {9, 0xff, 1, 0xff, 0xff, 2, 0, 5, 0, 6, 0, 9, 0, 10, 0, 13, 0, 14, 0, 17, 0};
    const std::uint32_t wb[] = {0xffffffffu, 15};
    const auto nine = vbr::unpack(bytes, wb);
    const float expected[8] = {32767.f, -1.f, 2.f, -3.f, 4.f, -5.f, 6.f, -7.f};
    bool ok = nine.size() == 2 && nine[1][0] == 8.f;
    for (int i = 0; ok && i < 8; ++i) ok = nine[0][static_cast<std::size_t>(i)] == expected[i];
    check(ok, "packed words continue across the native vector boundary");
    bytes.pop_back();
    check(throws([&] { vbr::unpack(bytes, wb); }), "truncated packed stream rejected");
}

// One-bone, one-frame VBR part whose S/Q/T channels are all constant.
// Constants are fma(dictionary, max - min, min) (82E8A804..878).
std::vector<std::uint8_t> constant_part(std::uint16_t runs, std::uint8_t first_run) {
    std::vector<std::uint8_t> b(256, 0);
    const std::size_t part = 0, header = 32, data = 160, header_size = 112;
    put_u32(b, part, (0u << 6) | (static_cast<std::uint32_t>(header_size) << 12)); // 1 bone
    put_u32(b, part + 4, 64);                                                       // compressed size
    put_u32(b, part + 8, header - part);
    put_u32(b, part + 12, data - part);
    put_u16(b, header, runs);
    put_u16(b, header + 2, 1); // frames
    put_u32(b, header + 4, bits(1.f));
    put_u32(b, header + 8, bits(-2.f));
    b[header + 12] = 3; // channel types
    b[header + 13] = 3; // dictionary words
    put_u32(b, header + 16, bits(0.f));
    put_u32(b, header + 20, bits(.5f));
    put_u32(b, header + 24, bits(1.f));
    // Size table at header + 28 (one block); channel types at the next 16-byte file offset.
    put_u16(b, header + 28, 3);
    const std::size_t types = 64;
    const std::uint8_t components[3] = {3, 4, 3};
    for (std::size_t i = 0; i < 3; ++i) {
        put_u16(b, types + 16 * i, 0);     // dynamic
        put_u16(b, types + 16 * i + 2, 1); // constant
        put_u32(b, types + 16 * i + 4, bits(-1.f));
        put_u32(b, types + 16 * i + 8, bits(1.f));
        b[types + 16 * i + 12] = components[i];
    }
    const std::uint8_t indices[10] = {2, 2, 2, 1, 1, 1, 2, 0, 1, 2};
    for (std::size_t i = 0; i < 10; ++i) b[data + i] = indices[i];
    b[data + 10] = first_run; // run 0 (dynamic) length
    b[data + 11] = 3;         // run 1 (constant) length
    return b;                 // block (3 quantization bytes) follows at data + 12
}

void test_vbr_constant_part() {
    auto bytes = constant_part(2, 0);
    VbrDecoder decoder(bytes, 0, 32, 160);
    check(decoder.frame_count() == 1 && decoder.channel_count() == 1, "constant part counts");
    const auto frame = decoder.decode_frame(0);
    const SqtWords expected = {bits(1.f), bits(1.f), bits(1.f), bits(0.f), bits(0.f), bits(0.f),
                               bits(1.f), bits(-1.f), bits(0.f), bits(1.f)};
    check(frame.size() == 1 && frame[0] == expected, "constant part decodes dictionary fma words");
    check(throws([&] { decoder.decode_frame(1); }), "frame beyond range rejected");
    auto bad_runs = constant_part(2, 1); // runs cover four flags for three channels
    check(throws([&] { VbrDecoder(bad_runs, 0, 32, 160); }), "constant runs exceeding channels rejected");
    auto bad_types = constant_part(2, 0);
    bad_types[32 + 12] = 2;
    check(throws([&] { VbrDecoder(bad_types, 0, 32, 160); }), "non-SQT channel type count rejected");
    auto bad_index = constant_part(2, 0);
    bad_index[160] = 3;
    check(throws([&] { VbrDecoder(bad_index, 0, 32, 160); }), "dictionary index out of bounds rejected");
}

void test_bank_rejection() {
    std::vector<std::uint8_t> empty(48, 0);
    put_u32(empty, 0, 48);
    put_u32(empty, 4, 1);
    const abin::Bank bank = abin::Bank::parse(empty);
    check(bank.records().empty() && bank.hierarchy() == nullptr && bank.trailer == abin::ByteRange{48, 48},
          "empty type-1 bank parses");
    check(throws([&] { bank.validate_positional_parts(); }), "positional parts require a hierarchy");
    auto wrong_type = empty;
    put_u32(wrong_type, 4, 2);
    check(throws([&] { abin::Bank::parse(wrong_type); }), "non type-1 wrapper rejected");
    std::vector<std::uint8_t> record(96, 0);
    put_u32(record, 0, 96);
    put_u32(record, 4, 1);
    put_u32(record, 48, 40); // smaller than a record header
    check(throws([&] { abin::Bank::parse(record); }), "short record rejected");
    put_u32(record, 48, 56); // not 16-byte aligned
    check(throws([&] { abin::Bank::parse(record); }), "unaligned record rejected");
    put_u32(record, 48, 48);
    put_u32(record, 52, 9); // opaque type
    const abin::Bank one = abin::Bank::parse(record);
    check(one.records().size() == 1 && std::holds_alternative<abin::Opaque>(one.records()[0].data) &&
              one.animation("") != nullptr,
          "opaque tree record indexed by its (empty) name");
    check(abin::codec_from_word(0x00524256u) == abin::Codec::vbr && abin::codec_from_word(0x4452u) == abin::Codec::raw,
          "codec words 82D17A60");
}

// ---------------------------------------------------------------- stock

int run_stock(const std::filesystem::path& root) {
    const auto banks = AnimationBanks::load(root);
    check(banks.banks.size() == 2 && banks.identities.size() == 2, "two banks");
    for (const auto& id : banks.identities) std::cout << "bank sha256 " << id << '\n';
    const auto frames = AnimationFrames::from_banks(banks);
    const auto metadata = banks.metadata();
    const std::size_t bones = frames.parents.size();
    std::cout << "bones " << bones << ", clips " << frames.clip_count() << ", metadata clip records "
              << metadata.clip_count() << ", blend spaces " << metadata.blend_spaces().size()
              << ", selection spaces " << metadata.selection_spaces().size() << '\n';
    check(bones > 0 && frames.bone_names.size() == bones && frames.mirror_indices.size() == bones, "hierarchy");
    for (const char* name : {"R_IDLE_RIDE_N_0_CYC", "OLLIE_HIGH_G", "KICKFLIP_IN_HIGH_A"}) {
        const ClipFrames& clip = frames.clip(name);
        const ClipMetadata& meta = metadata.clip(name);
        check(std::bit_cast<float>(meta.frames_bits) == static_cast<float>(clip.frame_count()) &&
                  meta.fps_bits == clip.fps_bits && meta.source_offset == clip.source_offset &&
                  clip.channel_weights.size() == bones,
              std::string(name) + " header agrees with metadata");
        bool shaped = true;
        for (const auto& f : clip.frames) shaped = shaped && f.size() == bones;
        check(shaped, std::string(name) + " frame shape");
        std::cout << name << ": bank " << frames.clip_bank(name) << ", " << clip.frame_count() << " frames at fps "
                  << std::bit_cast<float>(clip.fps_bits) << ", " << meta.attributes.size() << " attributes\n";
    }
    const ClipFrames& lower = frames.clip("ollie_high_g");
    check(&lower == &frames.clip("OLLIE_HIGH_G"), "case-insensitive lookup returns the cached clip");
    const ReferencePose& tpose = frames.named_pose("RIG_TPOSE");
    check(tpose.samples.size() == bones && &tpose == &frames.reference_pose(tpose.source_offset), "RIG_TPOSE");
    const Sqt root_sqt = sqt_from_words(tpose.samples[0]);
    check(root_sqt.scale[3] == 1.f && root_sqt.translation[3] == 1.f, "sqt_from_words lane 3");
    check(throws([&] { frames.clip("NO_SUCH_CLIP"); }), "missing clip throws");
    check(throws([&] { metadata.clip("bad name!"); }), "non-FastString name rejected");
    check(metadata.sources().size() == 2 && metadata.source_for("OLLIE_HIGH_G") != nullptr, "metadata sources");
    return 0;
}

// ---------------------------------------------------------------- hands
// The retail hand banks (Simulation::InitAnimation 82858810 loads SkaterLeftHand /
// SkaterRightHand and registers their 62 POSES frames; SkaterPresentation::
// InitAnimation 82787EA8 loads the *Pres banks) and the body clips' blend-pose
// streams (Clip::EvalBlendPose 82D26010).

AnimationFrames single_bank_frames(const std::filesystem::path& path) {
    auto bank = std::make_shared<abin::Bank>(abin::Bank::load(path));
    bank->validate_positional_parts();
    AnimationBanks banks{{bank}, {"hand"}};
    return AnimationFrames::from_banks(banks);
}

int run_hands(const std::filesystem::path& root) {
    const auto anim = root / "private" / "stock" / "data" / "anim";
    // raw_quaternion: unit quaternions with w >= 0 over a sweep of packed words.
    double worst_norm = 0.0;
    bool nonnegative_w = true;
    for (std::uint64_t word = 0; word <= 0xffffffffull; word += 0x10001ull) {
        const auto q = raw_quaternion(static_cast<std::uint32_t>(word));
        const double n = std::sqrt(double(q[0]) * q[0] + double(q[1]) * q[1] + double(q[2]) * q[2] + double(q[3]) * q[3]);
        worst_norm = std::max(worst_norm, std::abs(n - 1.0));
        nonnegative_w = nonnegative_w && q[3] >= 0.f;
    }
    check(worst_norm < 1e-5 && nonnegative_w, "raw_quaternion yields unit quaternions with w >= 0");
    const auto identity = raw_quaternion(0);
    check(identity[0] == 0.f && identity[1] == 0.f && identity[2] == 0.f && identity[3] == 1.f, "raw_quaternion(0) is identity");

    for (const char* side : {"Left", "Right"}) {
        const auto sim = single_bank_frames(anim / ("Skater" + std::string(side) + "Hand.abin"));
        const auto pres = single_bank_frames(anim / ("Skater" + std::string(side) + "HandPres.abin"));
        check(sim.bone_names.size() == 17 && sim.parents == pres.parents && sim.bone_names == pres.bone_names && !sim.has_trajectory,
              std::string(side) + " hand: 17-bone hierarchy shared by the simulation and presentation banks");
        const auto& poses = sim.clip("POSES");
        check(poses.frame_count() == 62 && std::bit_cast<float>(poses.fps_bits) == 60.f, std::string(side) + " hand POSES: 62 frames at 60 fps");
        // POSES are additive on RIG_TPOSE (SetUpBlendPoseStream 82592EB0..2F0C adds
        // rig_TPose with AddSQT): their translations are millimetre deltas (the left
        // hand authors a few, the right hand none), not the 2..9 cm bone offsets.
        double largest_translation = 0.0;
        for (const auto& frame : poses.frames)
            for (const auto& bone : frame)
                for (std::size_t lane = 7; lane < 10; ++lane)
                    largest_translation = std::max(largest_translation, double(std::abs(std::bit_cast<float>(bone[lane]))));
        std::cout << side << " hand POSES largest translation " << largest_translation << '\n';
        check(largest_translation < 0.01, std::string(side) + " hand POSES carry delta translations (additive on RIG_TPOSE)");
        // The simulation RIG_TPOSE (RAW, compressed rotations) against the presentation
        // RIG_TPOSE (left: VBR through the verified decoder; right: RAW): the same rest
        // skeleton, rotations within the 11/10/11-bit quantisation, translations within
        // the VBR codec's error (the right hand's two RAW poses are identical).
        const auto& a = sim.named_pose("RIG_TPOSE").samples;
        const auto& b = pres.named_pose("RIG_TPOSE").samples;
        double worst_angle = 0.0, worst_translation = 0.0;
        std::ostringstream detail;
        for (std::size_t bone = 0; bone < a.size() && bone < b.size(); ++bone) {
            const Sqt x = sqt_from_words(a[bone]), y = sqt_from_words(b[bone]);
            // VBR rotations are not renormalised by the codec: compare directions.
            double dot = 0.0, nx = 0.0, ny = 0.0;
            for (int i = 0; i < 4; ++i) {
                dot += double(x.rotation[i]) * y.rotation[i];
                nx += double(x.rotation[i]) * x.rotation[i];
                ny += double(y.rotation[i]) * y.rotation[i];
            }
            dot /= std::sqrt(nx * ny);
            worst_angle = std::max(worst_angle, 2.0 * std::acos(std::min(1.0, std::abs(dot))));
            detail << "  " << sim.bone_names[bone] << " sim q " << x.rotation[0] << ' ' << x.rotation[1] << ' ' << x.rotation[2] << ' ' << x.rotation[3]
                          << " pres q " << y.rotation[0] << ' ' << y.rotation[1] << ' ' << y.rotation[2] << ' ' << y.rotation[3]
                          << " t " << x.translation[0] << ' ' << x.translation[1] << ' ' << x.translation[2] << " / " << y.translation[0] << ' ' << y.translation[1] << ' ' << y.translation[2] << '\n';
            for (int i = 0; i < 3; ++i) worst_translation = std::max(worst_translation, double(std::abs(x.translation[i] - y.translation[i])));
        }
        std::cout << side << " hand RIG_TPOSE sim vs pres: worst rotation " << worst_angle << " rad, worst translation "
                  << worst_translation << '\n';
        if (!(worst_angle < 0.01 && worst_translation < 5e-4)) std::cout << detail.str();
        check(a.size() == 17 && b.size() == 17 && worst_angle < 0.01 && worst_translation < 5e-4,
              std::string(side) + " hand simulation and presentation rest poses agree");
    }

    // Blend-pose streams of the body clips: LEFTHAND / RIGHTHAND / FACE with their
    // mirror partners, pose ids inside the 62 registered hand poses, key times in
    // 0..8191 and non-decreasing.
    const auto banks = AnimationBanks::load(root);
    std::size_t clips = 0, streamed = 0;
    bool names_ok = true, keys_ok = true;
    std::uint16_t max_hand_pose = 0;
    for (const auto& bank : banks.banks)
        for (const auto& record : bank->records()) {
            const auto* clip = std::get_if<abin::Clip>(&record.data);
            if (!clip) continue;
            ++clips;
            streamed += clip->blend_pose_streams.empty() ? 0 : 1;
            for (const auto& s : clip->blend_pose_streams) {
                names_ok = names_ok && ((s.name == "LEFTHAND" && s.mirror_name == "RIGHTHAND") ||
                                        (s.name == "RIGHTHAND" && s.mirror_name == "LEFTHAND") ||
                                        (s.name == "FACE" && s.mirror_name == "FACE"));
                // Authored keys may start before the clip (negative times).
                std::int16_t previous = -8191;
                for (const auto& key : s.keys) {
                    keys_ok = keys_ok && key.time >= previous && key.time <= 8191;
                    previous = key.time;
                    if (s.name != "FACE") max_hand_pose = std::max(max_hand_pose, key.pose);
                }
            }
        }
    std::cout << "body clips " << clips << ", with blend-pose streams " << streamed << ", highest hand pose id " << max_hand_pose << '\n';
    check(clips == 3324 && streamed == 3322, "blend-pose streams in 3322 of the 3324 stock body clips");
    check(names_ok && keys_ok && max_hand_pose < 62, "blend-pose stream names, key times and hand pose ids");
    const auto push = banks.banks[0]->clip("PUSHOFF_LEGS");
    check(push && push.data->blend_pose_streams.size() == 3 && push.data->blend_pose_streams[0].keys.size() == 3 &&
              push.data->blend_pose_streams[0].keys[1].time == 2867 && push.data->blend_pose_streams[0].keys[1].pose == 5,
          "PUSHOFF_LEGS LEFTHAND keys (0:2 2867:5 8191:0)");
    return 0;
}

// ---------------------------------------------------------------- Rust parity

struct In {
    std::ifstream file;
    explicit In(const std::filesystem::path& path) : file(path, std::ios::binary) {
        if (!file) throw std::runtime_error("cannot open " + path.string());
    }
    void raw(void* out, std::size_t n) {
        file.read(static_cast<char*>(out), static_cast<std::streamsize>(n));
        if (!file) throw std::runtime_error("truncated Rust reference export");
    }
    template <class T>
    T le() {
        unsigned char b[sizeof(T)];
        raw(b, sizeof b);
        std::uint64_t v = 0;
        for (std::size_t i = 0; i < sizeof(T); ++i) v |= std::uint64_t(b[i]) << (8 * i);
        return static_cast<T>(v);
    }
    std::string str() {
        std::string s(le<std::uint32_t>(), '\0');
        raw(s.data(), s.size());
        return s;
    }
    std::vector<std::uint32_t> words(std::size_t n) {
        std::vector<std::uint32_t> out(n);
        for (auto& w : out) w = le<std::uint32_t>();
        return out;
    }
};

std::string w8(std::uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof text, "%08x", v);
    return text;
}
std::string hx(std::uint64_t v) {
    char text[32];
    std::snprintf(text, sizeof text, "%llx", static_cast<unsigned long long>(v));
    return text;
}
std::string join(const std::vector<std::string>& tokens, const char* separator = " ") {
    std::string out;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (i) out += separator;
        out += tokens[i];
    }
    return out;
}

// Same listing as tools/rust_reference/main.rs, from the C++ API.
std::string metadata_listing(const AnimationBanks& banks, const AnimationMetadata& metadata) {
    std::ostringstream text;
    text << "S3ANIMMETA01\n";
    for (const auto& s : metadata.sources())
        text << "SOURCE " << s.source_bank << ' ' << s.source_sha256 << ' ' << s.source_bytes << '\n';
    text << "CLIPCOUNT " << metadata.clip_count() << '\n';
    for (std::size_t bank_index = 0; bank_index < banks.banks.size(); ++bank_index) {
        for (const abin::Record& record : banks.banks[bank_index]->records()) {
            const auto& h = record.header;
            const BankSource* source = metadata.source_for(h.name);
            text << "REC " << bank_index << ' ' << hx(h.offset) << ' ' << h.type_id << ' ' << h.name << ' '
                 << (source ? source->source_bank : "-") << '\n';
            const bool is_clip = std::holds_alternative<abin::Clip>(record.data);
            if (is_clip) {
                const ClipMetadata& c = metadata.clip(h.name);
                text << "CLIP " << c.name << ' ' << hx(c.source_offset) << ' ' << w8(c.fps_bits) << ' '
                     << w8(c.frames_bits) << ' ' << w8(c.base_speed_bits) << ' ' << w8(c.flags_word) << ' '
                     << c.attributes.size() << '\n';
                for (const auto& a : c.attributes) {
                    std::vector<std::string> line = {"ATTR",     a.name,          std::to_string(a.type_id),
                                                     w8(a.begin_bits), w8(a.end_bits), hx(a.source_offset),
                                                     std::to_string(a.payload_words.size())};
                    for (const auto v : a.payload_words) line.push_back(w8(v));
                    text << join(line) << '\n';
                }
            }
            if (!is_clip && !std::holds_alternative<abin::Opaque>(record.data)) continue;
            try {
                const TreeMetadata tree = metadata.tree(h.name);
                if (const auto* cp = std::get_if<const ClipMetadata*>(&tree)) {
                    text << "TREE CLIP " << (*cp)->name << ' ' << hx((*cp)->source_offset) << '\n';
                } else if (const auto* bp = std::get_if<const BlendSpaceMetadata*>(&tree)) {
                    const BlendSpaceMetadata& b = **bp;
                    std::vector<std::string> line = {"TREE", "BLEND", b.name, hx(b.source_offset), "P",
                                                     std::to_string(b.parameters.size())};
                    line.insert(line.end(), b.parameters.begin(), b.parameters.end());
                    line.push_back("C");
                    line.push_back(std::to_string(b.children.size()));
                    line.insert(line.end(), b.children.begin(), b.children.end());
                    line.push_back("S");
                    line.push_back(std::to_string(b.simplexes.size()));
                    text << join(line) << '\n';
                    const auto rows = [](const std::vector<std::vector<std::uint32_t>>& rows_in) {
                        std::vector<std::string> out;
                        for (const auto& row : rows_in) {
                            std::vector<std::string> cells;
                            for (const auto v : row) cells.push_back(w8(v));
                            out.push_back(join(cells, ","));
                        }
                        return out;
                    };
                    for (const auto& s : b.simplexes) {
                        std::vector<std::string> sl = {"SIMPLEX", "K"};
                        for (const auto c : s.children) sl.push_back(std::to_string(c));
                        sl.push_back("V");
                        for (auto& r : rows(s.vertex_bits)) sl.push_back(r);
                        sl.push_back("N");
                        for (auto& r : rows(s.normal_bits)) sl.push_back(r);
                        sl.push_back("SC");
                        for (const auto v : s.scale_bits) sl.push_back(w8(v));
                        text << join(sl) << '\n';
                    }
                } else if (const auto* pp = std::get_if<const PhaseBlendMetadata*>(&tree)) {
                    const PhaseBlendMetadata& p = **pp;
                    std::vector<std::string> line = {"TREE", "PHASE", p.name, hx(p.source_offset), p.parameter,
                                                     std::to_string(p.children.size())};
                    line.insert(line.end(), p.children.begin(), p.children.end());
                    text << join(line) << '\n';
                } else if (const auto* sp = std::get_if<const SelectorMetadata*>(&tree)) {
                    const SelectorMetadata& s = **sp;
                    std::vector<std::string> line = {"TREE",        "SELECTOR",      s.name,
                                                     hx(s.source_offset), s.parameter, s.default_child,
                                                     std::to_string(s.children.size())};
                    line.insert(line.end(), s.children.begin(), s.children.end());
                    line.push_back("VALUES");
                    line.insert(line.end(), s.values.begin(), s.values.end());
                    text << join(line) << '\n';
                } else {
                    const SelectionSpaceMetadata& s = *std::get<const SelectionSpaceMetadata*>(tree);
                    text << "TREE SELSPACE " << s.name << ' ' << hx(s.source_offset) << ' ' << s.parameters.size()
                         << ' ' << s.candidates.size() << '\n';
                    for (const auto& p : s.parameters)
                        text << "SP " << p.name << ' ' << p.mode << ' ' << w8(p.weight_bits) << ' '
                             << w8(p.minimum_bits) << ' ' << w8(p.maximum_bits) << '\n';
                    for (const auto& c : s.candidates) {
                        std::vector<std::string> line = {"CAND", c.child};
                        for (const auto v : c.value_bits) line.push_back(w8(v));
                        text << join(line) << '\n';
                    }
                }
            } catch (const std::runtime_error& e) {
                text << "TREEERR " << e.what() << '\n';
            }
        }
    }
    return text.str();
}

struct WordCount {
    std::uint64_t exact{}, total{};
    void add(const std::vector<SqtWords>& ours, const std::uint32_t* reference) {
        for (std::size_t b = 0; b < ours.size(); ++b)
            for (std::size_t c = 0; c < 10; ++c, ++total) exact += ours[b][c] == reference[b * 10 + c] ? 1 : 0;
    }
};

int run_parity(const std::filesystem::path& root, const std::filesystem::path& frames_path,
               const std::filesystem::path& metadata_path) {
    const auto started = std::chrono::steady_clock::now();
    const auto banks = AnimationBanks::load(root);
    const auto frames = AnimationFrames::from_banks(banks);
    In in(frames_path);
    char magic[8];
    in.raw(magic, 8);
    if (std::memcmp(magic, "S3ANIMFR", 8) != 0 || in.le<std::uint32_t>() != 1)
        throw std::runtime_error("not an S3ANIMFR v1 export");
    const std::uint32_t bank_count = in.le<std::uint32_t>();
    check(bank_count == banks.identities.size(), "bank count");
    for (std::uint32_t i = 0; i < bank_count; ++i)
        check(in.str() == banks.identities.at(i), "bank identity " + std::to_string(i));
    const std::size_t bones = in.le<std::uint32_t>();
    check(bones == frames.parents.size(), "bone count");
    bool hierarchy_ok = true;
    for (std::size_t i = 0; i < bones; ++i) hierarchy_ok = hierarchy_ok && in.le<std::int32_t>() == frames.parents.at(i);
    for (std::size_t i = 0; i < bones; ++i)
        hierarchy_ok = hierarchy_ok && in.le<std::int32_t>() == frames.mirror_indices.at(i);
    hierarchy_ok = hierarchy_ok && (in.le<std::uint8_t>() != 0) == frames.has_trajectory;
    for (std::size_t i = 0; i < bones; ++i) hierarchy_ok = hierarchy_ok && in.str() == frames.bone_names.at(i);
    check(hierarchy_ok, "parents / mirrors / trajectory / bone names");

    const std::set<std::string> named = {"R_IDLE_RIDE_N_0_CYC", "OLLIE_HIGH_G", "KICKFLIP_IN_HIGH_A"};
    const auto names = frames.clip_names();
    const std::uint32_t clip_count = in.le<std::uint32_t>();
    check(clip_count == names.size(), "clip count " + std::to_string(clip_count) + " vs " + std::to_string(names.size()));
    WordCount all;
    std::uint64_t header_mismatches = 0, frame_total = 0, clips_exact = 0;
    for (std::uint32_t i = 0; i < clip_count; ++i) {
        const std::string name = in.str();
        const std::uint32_t bank = in.le<std::uint32_t>();
        const std::uint64_t offset = in.le<std::uint64_t>();
        const std::uint32_t fps = in.le<std::uint32_t>();
        const auto loop_t = in.words(3), loop_r = in.words(4);
        const bool channel = in.le<std::uint8_t>() != 0;
        const auto weights = in.words(bones);
        const std::uint32_t count = in.le<std::uint32_t>();
        const auto words = in.words(std::size_t{count} * bones * 10);
        if (i >= names.size() || names[i] != name) {
            check(false, "clip order/name at " + std::to_string(i) + ": " + name);
            continue;
        }
        const ClipFrames& clip = frames.clip(name);
        const bool header = frames.clip_bank(name) == bank && clip.source_offset == offset && clip.fps_bits == fps &&
                            std::equal(loop_t.begin(), loop_t.end(), clip.loop_translation_bits.begin()) &&
                            std::equal(loop_r.begin(), loop_r.end(), clip.loop_rotation_bits.begin()) &&
                            clip.channel_animation == channel && clip.channel_weights == weights &&
                            clip.frame_count() == count;
        if (!header) {
            ++header_mismatches;
            check(false, name + ": clip header/weights differ");
            continue;
        }
        WordCount one;
        for (std::size_t f = 0; f < count; ++f) one.add(clip.frames[f], words.data() + f * bones * 10);
        frame_total += count;
        all.exact += one.exact;
        all.total += one.total;
        clips_exact += one.exact == one.total ? 1 : 0;
        if (one.exact != one.total) check(false, name + ": " + std::to_string(one.total - one.exact) + " words differ");
        if (named.contains(name))
            std::cout << name << ": " << one.exact << " / " << one.total << " words exact (" << count << " frames)\n";
    }
    const std::uint32_t pose_count = in.le<std::uint32_t>();
    WordCount poses;
    for (std::uint32_t i = 0; i < pose_count; ++i) {
        const std::uint32_t bank = in.le<std::uint32_t>();
        const std::string name = in.str();
        const std::uint64_t offset = in.le<std::uint64_t>();
        const auto words = in.words(bones * 10);
        const ReferencePose& pose = frames.named_pose_in(bank, name);
        check(pose.source_offset == offset, name + ": pose source offset");
        WordCount one;
        one.add(pose.samples, words.data());
        poses.exact += one.exact;
        poses.total += one.total;
        if (name == "RIG_TPOSE")
            std::cout << "RIG_TPOSE (bank " << bank << "): " << one.exact << " / " << one.total << " words exact\n";
    }
    char end[4];
    in.raw(end, 4);
    check(std::memcmp(end, "END!", 4) == 0, "export trailer");
    std::cout << "clips: " << clip_count << " (" << clips_exact << " fully exact, " << header_mismatches
              << " header mismatches), frames " << frame_total << ", words " << all.exact << " / " << all.total
              << " exact\n";
    std::cout << "named poses: " << pose_count << ", words " << poses.exact << " / " << poses.total << " exact\n";
    check(all.exact == all.total && poses.exact == poses.total, "all decoded words exact");

    std::ifstream meta_file(metadata_path, std::ios::binary);
    if (!meta_file) throw std::runtime_error("cannot open " + metadata_path.string());
    std::stringstream reference;
    reference << meta_file.rdbuf();
    const std::string ours = metadata_listing(banks, banks.metadata());
    std::istringstream a(ours), b(reference.str());
    std::string la, lb;
    std::uint64_t lines = 0, equal = 0;
    std::map<std::string, std::uint64_t> kinds;
    bool more_a = true, more_b = true;
    while (true) {
        more_a = static_cast<bool>(std::getline(a, la));
        more_b = static_cast<bool>(std::getline(b, lb));
        if (!more_a && !more_b) break;
        ++lines;
        if (more_a && more_b && la == lb) {
            ++equal;
            const std::string kind = la.substr(0, la.find(' '));
            ++kinds[kind == "TREE" ? la.substr(0, la.find(' ', 5)) : kind];
        } else if (lines - equal <= 5) {
            std::cerr << "metadata line " << lines << "\n  C++:  " << (more_a ? la : "<end>") << "\n  Rust: "
                      << (more_b ? lb : "<end>") << '\n';
        }
    }
    std::cout << "metadata listing: " << equal << " / " << lines << " lines identical";
    for (const auto& [kind, n] : kinds) std::cout << ", " << kind << ' ' << n;
    std::cout << '\n';
    check(equal == lines, "metadata listing identical");
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    std::cout << "parity run " << seconds << " s\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        const std::vector<std::string> args(argv + 1, argv + argc);
        if (args.empty()) {
            test_sha256();
            test_fast_string();
            test_bits();
            test_vbr_constant_part();
            test_bank_rejection();
        } else if (args.size() == 2 && args[0] == "--stock") {
            run_stock(args[1]);
        } else if (args.size() == 2 && args[0] == "--hands") {
            run_hands(args[1]);
        } else if (args.size() == 4 && args[0] == "--rust-parity") {
            run_parity(args[1], args[2], args[3]);
        } else {
            std::cerr << "Usage: skate3_anim_data_tests [--stock ASSET_ROOT | --rust-parity ASSET_ROOT FRAMES METADATA]\n";
            return 2;
        }
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
    if (failures) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "PASS\n";
    return 0;
}
