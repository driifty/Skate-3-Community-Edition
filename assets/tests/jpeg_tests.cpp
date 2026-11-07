// SPDX-License-Identifier: GPL-3.0-only
// ==== saves ==== jpeg.hpp: the baseline JPEG codec.
//   synthetic: a gradient + checker image round trips at several qualities (PSNR > 30 dB from q 75), 4:2:0 / 4:4:4 / gray, odd
//              sizes, restart intervals (same pixels as without), the size-limit loop's quality steps, rejected streams
//              (progressive, arithmetic, 12-bit, truncated, not a JPEG) and random byte mutations (decode or std::runtime_error).
//   real saves (args: folders searched recursively, the memcard test's list; "--name value" options are skipped): every content
//              container (Xbox STFS package or a folder with INDEX, named *SPARK* / *REPLY* / *PHOTO* / *CFOTO*): each item's .H
//              thumbnail decodes to 160 x 90 or 160 x 89, each park body's screenshot to 1152 x 640, each photo body's JPEG; the
//              stream formats (SOF, sampling, IJG quality of the tables) are tallied; a thumbnail re-encodes under the .H limit.
//              No folders: those checks are skipped.
#include "skate3/assets/content_save.hpp"
#include "skate3/assets/jpeg.hpp"
#include "skate3/assets/stfs_package.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace skate3::assets;

namespace {

std::size_t g_failures = 0;
void check(bool ok, const std::string& what) {
    if (ok) return;
    ++g_failures;
    std::printf("FAIL %s\n", what.c_str());
}

// ---- helpers ----

// 4-channel image: R / G / B gradients with a +-32 checker of 12-pixel squares on top (not aligned to the 8x8 blocks).
JpegImage synthetic(std::uint32_t w, std::uint32_t h) {
    JpegImage img{w, h, std::vector<std::uint8_t>(std::size_t(w) * h * 4)};
    for (std::uint32_t y = 0; y < h; ++y)
        for (std::uint32_t x = 0; x < w; ++x) {
            const int shade = ((x / 12 + y / 12) % 2) ? -32 : 32;
            const int r = int(255 * x / std::max(1u, w - 1)), g = int(255 * y / std::max(1u, h - 1)),
                      b = int(255 * (x + y) / std::max(1u, w + h - 2));
            auto* px = &img.rgba[(std::size_t(y) * w + x) * 4];
            px[0] = std::uint8_t(std::clamp(r + shade, 0, 255));
            px[1] = std::uint8_t(std::clamp(g + shade, 0, 255));
            px[2] = std::uint8_t(std::clamp(b + shade, 0, 255));
            px[3] = 255;
        }
    return img;
}
// The same image as the gray encoder sees it: R = G = B = JFIF luma.
JpegImage luma_of(const JpegImage& src) {
    JpegImage g = src;
    for (std::size_t i = 0; i < g.rgba.size(); i += 4) {
        const auto y = std::uint8_t(std::lround(0.299 * src.rgba[i] + 0.587 * src.rgba[i + 1] + 0.114 * src.rgba[i + 2]));
        g.rgba[i] = g.rgba[i + 1] = g.rgba[i + 2] = y;
    }
    return g;
}
// PSNR over the R, G, B channels (99 dB when identical).
double psnr(const JpegImage& a, const JpegImage& b) {
    if (a.width != b.width || a.height != b.height || a.rgba.size() != b.rgba.size()) return 0.0;
    double sum = 0.0;
    std::size_t n = 0;
    for (std::size_t i = 0; i < a.rgba.size(); ++i) {
        if (i % 4 == 3) continue;
        const double d = double(a.rgba[i]) - double(b.rgba[i]);
        sum += d * d;
        ++n;
    }
    return sum == 0.0 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / (sum / double(n)));
}
template <class F> bool throws_runtime_error(F f) {
    try { f(); } catch (const std::runtime_error&) { return true; }
    return false;
}
// The segments before the entropy-coded data: (marker, offset of the marker's 0xFF, length field) up to and including SOS.
struct Segment { std::uint8_t marker; std::size_t at, length; };
std::vector<Segment> segments(const std::vector<std::uint8_t>& j) {
    std::vector<Segment> out;
    for (std::size_t p = 2; p + 4 <= j.size() && j[p] == 0xFF;) {
        const Segment s{j[p + 1], p, std::size_t(j[p + 2]) << 8 | j[p + 3]};
        out.push_back(s);
        if (s.marker == 0xDA) break;
        p += 2 + s.length;
    }
    return out;
}
std::optional<Segment> find_segment(const std::vector<std::uint8_t>& j, std::uint8_t marker) {
    for (const auto& s : segments(j))
        if (s.marker == marker) return s;
    return std::nullopt;
}
// "SOF0 2x2,1x1,1x1 q75 [JFIF] [DRI n]": the frame type, sampling factors and the IJG quality whose tables the DQT tables equal
// (by encoding a tiny image at every quality; "q?" when no quality matches).
std::string describe(const std::vector<std::uint8_t>& j) {
    static const auto ijg_tables = [] {
        std::vector<std::map<int, std::vector<std::uint8_t>>> by_quality(101);
        const auto tiny = synthetic(16, 16);
        for (int q = 1; q <= 100; ++q) {
            const auto e = encode_jpeg(tiny, q);
            const auto s = find_segment(e, 0xDB);
            for (std::size_t p = s->at + 4; p + 65 <= s->at + 2 + s->length; p += 65)
                by_quality[q][e[p] & 15] = std::vector<std::uint8_t>(e.begin() + std::ptrdiff_t(p + 1), e.begin() + std::ptrdiff_t(p + 65));
        }
        return by_quality;
    }();
    std::string out, sampling;
    std::map<int, std::vector<std::uint8_t>> tables;
    bool jfif = false;
    std::size_t restart = 0;
    for (const auto& s : segments(j)) {
        const std::size_t body = s.at + 4;
        if (s.marker >= 0xC0 && s.marker <= 0xCF && s.marker != 0xC4 && s.marker != 0xC8 && s.marker != 0xCC) {
            out = "SOF" + std::to_string(s.marker - 0xC0);
            for (std::size_t c = 0; c < j[body + 5]; ++c)
                sampling += (c ? "," : " ") + std::to_string(j[body + 7 + 3 * c] >> 4) + "x" + std::to_string(j[body + 7 + 3 * c] & 15);
        } else if (s.marker == 0xDB) {
            for (std::size_t p = body; p + 65 <= s.at + 2 + s.length; p += 65)
                if ((j[p] >> 4) == 0) tables[j[p] & 15] = std::vector<std::uint8_t>(j.begin() + std::ptrdiff_t(p + 1), j.begin() + std::ptrdiff_t(p + 65));
        } else if (s.marker == 0xE0 && s.length >= 7 && std::string(j.begin() + std::ptrdiff_t(body), j.begin() + std::ptrdiff_t(body + 4)) == "JFIF") {
            jfif = true;
        } else if (s.marker == 0xDD && s.length == 4) {
            restart = std::size_t(j[body]) << 8 | j[body + 1];
        }
    }
    std::string quality = " q?";
    for (int q = 1; q <= 100; ++q) {
        bool all = !tables.empty();
        for (const auto& [id, t] : tables) all = all && ijg_tables[q].count(id % 2) && ijg_tables[q].at(id % 2) == t;
        if (all) { quality = " q" + std::to_string(q); break; }
    }
    return out + sampling + quality + (jfif ? " JFIF" : " no-JFIF") + (restart ? " DRI " + std::to_string(restart) : "");
}

// ---- synthetic round trips ----

void synthetic_checks() {
    const auto src = synthetic(203, 117); // not a whole number of MCUs either way
    std::map<int, std::size_t> sizes;
    for (const int q : {5, 25, 50, 75, 90, 100}) {
        const auto jpeg = encode_jpeg(src, q);
        check(jpeg.size() > 20 && jpeg[0] == 0xFF && jpeg[1] == 0xD8 && jpeg[2] == 0xFF && jpeg[3] == 0xE0 &&
                  std::string(jpeg.begin() + 6, jpeg.begin() + 10) == "JFIF" && jpeg[jpeg.size() - 2] == 0xFF && jpeg.back() == 0xD9,
              "q " + std::to_string(q) + ": SOI, APP0 JFIF ... EOI");
        const auto back = decode_jpeg(jpeg);
        check(back.width == src.width && back.height == src.height, "q " + std::to_string(q) + ": size");
        const double p = psnr(src, back);
        std::printf("synthetic 203 x 117 4:2:0 q %3d: %6zu bytes, PSNR %5.2f dB (%s)\n", q, jpeg.size(), p, describe(jpeg).c_str());
        if (q >= 75) check(p > 30.0, "q " + std::to_string(q) + ": PSNR " + std::to_string(p) + " dB <= 30");
        check(describe(jpeg).find(" q" + std::to_string(q) + " ") != std::string::npos, "q " + std::to_string(q) + ": the DQT tables are the IJG ones");
        sizes[q] = jpeg.size();
    }
    check(sizes[5] < sizes[25] && sizes[25] < sizes[75] && sizes[75] < sizes[100], "file size grows with quality");

    // 4:4:4 and gray at q 75
    {
        const auto jpeg = encode_jpeg(src, 75, {JpegSampling::ycbcr444});
        const auto back = decode_jpeg(jpeg);
        const double p = psnr(src, back);
        std::printf("synthetic 4:4:4 q 75: %zu bytes, PSNR %.2f dB (%s)\n", jpeg.size(), p, describe(jpeg).c_str());
        check(back.width == src.width && back.height == src.height && p > 30.0, "4:4:4 q 75 round trip");
        check(describe(jpeg).rfind("SOF0 1x1,1x1,1x1", 0) == 0, "4:4:4 sampling factors");
    }
    {
        const auto jpeg = encode_jpeg(src, 75, {JpegSampling::gray});
        const auto back = decode_jpeg(jpeg);
        const double p = psnr(luma_of(src), back);
        std::printf("synthetic gray q 75: %zu bytes, PSNR %.2f dB against the luma (%s)\n", jpeg.size(), p, describe(jpeg).c_str());
        check(back.width == src.width && back.height == src.height && p > 30.0, "gray q 75 round trip");
        check(back.rgba[0] == back.rgba[1] && back.rgba[1] == back.rgba[2] && back.rgba[3] == 255, "gray decodes to R = G = B, alpha 255");
    }
    // odd sizes, every sampling: crops of the same smooth picture (a whole 0..255 gradient across 7 pixels would be chroma detail
    // that 4:2:0 cannot keep)
    for (const auto sampling : {JpegSampling::ycbcr420, JpegSampling::ycbcr444, JpegSampling::gray})
        for (const auto& [w, h] : std::vector<std::pair<std::uint32_t, std::uint32_t>>{{1, 1}, {7, 3}, {16, 16}, {17, 9}, {33, 1}, {1, 40}}) {
            JpegImage img{w, h, {}};
            for (std::uint32_t y = 0; y < h; ++y) {
                const auto row = src.rgba.begin() + std::ptrdiff_t((std::size_t(y) + 40) * src.width + 50) * 4;
                img.rgba.insert(img.rgba.end(), row, row + std::ptrdiff_t(w) * 4);
            }
            const auto back = decode_jpeg(encode_jpeg(img, 90, {sampling}));
            const auto ref = sampling == JpegSampling::gray ? luma_of(img) : img;
            const double p = psnr(ref, back);
            check(back.width == w && back.height == h && back.rgba.size() == std::size_t(w) * h * 4 && p > 30.0,
                  "odd size " + std::to_string(w) + " x " + std::to_string(h) + " sampling " + std::to_string(int(sampling)) +
                      ": PSNR " + std::to_string(p) + " dB");
        }
    // restart intervals: the same coefficients, so the same pixels as the stream without restarts
    for (const auto sampling : {JpegSampling::ycbcr420, JpegSampling::ycbcr444, JpegSampling::gray}) {
        const auto plain = decode_jpeg(encode_jpeg(src, 75, {sampling}));
        for (const std::uint16_t interval : std::array<std::uint16_t, 4>{1, 3, 7, 20}) {
            const auto jpeg = encode_jpeg(src, 75, {sampling, interval});
            check(describe(jpeg).find(" DRI " + std::to_string(interval)) != std::string::npos, "DRI written");
            check(decode_jpeg(jpeg).rgba == plain.rgba, "restart interval " + std::to_string(interval) + " decodes to the same pixels");
        }
    }
    // the size-limit loop: q 75, 65, ... 5, the first result under the limit, else the q 5 attempt
    {
        std::map<int, std::vector<std::uint8_t>> at;
        for (int q = 75; q >= 5; q -= 10) at[q] = encode_jpeg(src, q);
        check(encode_jpeg_under(src, at[75].size() + 1) == at[75], "under: q 75 when it fits");
        check(at[75].size() > at[65].size() && at[65].size() > at[55].size() && at[55].size() > at[45].size(), "sizes fall from q 75 to q 45");
        check(encode_jpeg_under(src, at[45].size() + 1) == at[45], "under: the first quality step under the limit (q 45)");
        check(encode_jpeg_under(src, at[45].size()) == at[35], "under: the size must be smaller than the limit");
        check(encode_jpeg_under(src, 1) == at[5], "under: nothing fits, the q 5 attempt");
    }
    // rejected streams: each must throw std::runtime_error
    {
        const auto good = encode_jpeg(src, 75);
        const auto sof = find_segment(good, 0xC0);
        const auto with = [&](std::size_t at, std::uint8_t value) { auto j = good; j[at] = value; return j; };
        const std::vector<std::pair<std::string, std::vector<std::uint8_t>>> bad{
            {"progressive (SOF2)", with(sof->at + 1, 0xC2)},
            {"arithmetic (SOF9)", with(sof->at + 1, 0xC9)},
            {"lossless (SOF3)", with(sof->at + 1, 0xC3)},
            {"12-bit samples", with(sof->at + 4, 12)},
            {"3x1 sampling", with(sof->at + 4 + 7, 0x31)},
            {"truncated half way", std::vector<std::uint8_t>(good.begin(), good.begin() + std::ptrdiff_t(good.size() / 2))},
            {"truncated in the headers", std::vector<std::uint8_t>(good.begin(), good.begin() + 100)},
            {"empty", {}},
            {"not a JPEG", {'P', 'N', 'G', 0, 1, 2, 3}},
        };
        for (const auto& item : bad) check(throws_runtime_error([&] { (void)decode_jpeg(item.second); }), "rejects " + item.first);
    }
    // byte mutations anywhere after SOI: a decode or std::runtime_error, never a crash or another exception
    {
        const auto good = encode_jpeg(synthetic(48, 40), 75, {JpegSampling::ycbcr420, 2});
        std::mt19937 rng(1234);
        std::size_t decoded = 0, rejected = 0;
        for (int i = 0; i < 2000; ++i) {
            auto j = good;
            const int edits = 1 + int(rng() % 4);
            for (int e = 0; e < edits; ++e) j[2 + rng() % (j.size() - 2)] = std::uint8_t(rng());
            if (rng() % 8 == 0) j.resize(2 + rng() % (j.size() - 2));
            try { (void)decode_jpeg(j); ++decoded; }
            catch (const std::runtime_error&) { ++rejected; }
            catch (const std::exception& e) { check(false, std::string("mutation: not a runtime_error: ") + e.what()); }
        }
        std::printf("mutations: %zu decoded, %zu rejected\n", decoded, rejected);
    }
    // HOST resize: a flat image stays flat, sizes are kept, a shrink averages
    {
        JpegImage flat{40, 30, std::vector<std::uint8_t>(40 * 30 * 4, 77)};
        for (const auto& [w, h] : std::vector<std::pair<std::uint32_t, std::uint32_t>>{{7, 5}, {40, 30}, {97, 61}}) {
            const auto r = resize_bilinear(flat, w, h);
            check(r.width == w && r.height == h && std::all_of(r.rgba.begin(), r.rgba.end(), [](std::uint8_t v) { return v == 77; }),
                  "resize of a flat image to " + std::to_string(w) + " x " + std::to_string(h));
        }
        JpegImage stripes{4, 1, {0, 0, 0, 255, 200, 200, 200, 255, 0, 0, 0, 255, 200, 200, 200, 255}};
        const auto half = resize_bilinear(stripes, 2, 1);
        check(half.rgba[0] == 100 && half.rgba[4] == 100, "resize 4 -> 2 averages pairs");
        check(resize_bilinear(src, src.width, src.height).rgba == src.rgba, "resize to the same size is exact");
    }
}

// ---- the real saves ----

struct Samples {
    std::size_t containers = 0, thumbnails = 0, thumbnails_89 = 0, screenshots = 0, legacy_parks = 0, photos = 0;
    std::map<std::string, std::size_t> thumb_formats, shot_formats, photo_formats;
    JpegImage thumb, shot, shot_thumb; // the first thumbnail; the first park screenshot and that park's thumbnail
};

std::string utf8_name(const std::filesystem::path& p) { // string() throws on names outside the code page
    const auto u8 = p.filename().u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}
std::optional<ContentKind> container_kind(const std::string& name) {
    if (const auto k = content_kind_of(name)) return k;
    if (name.find("SPARK") != std::string::npos) return ContentKind::park;
    if (name.find("REPLY") != std::string::npos) return ContentKind::replay;
    if (name.find("CFOTO") != std::string::npos) return ContentKind::career_photo;
    if (name.find("PHOTO") != std::string::npos) return ContentKind::photo;
    return std::nullopt;
}

void check_container(const std::filesystem::path& path, ContentKind kind, Samples& s) {
    const auto c = ContentContainer::open(path, kind);
    ++s.containers;
    std::size_t items = 0;
    for (const auto id : c.ids) {
        char hex[16];
        std::snprintf(hex, sizeof hex, "%X", id);
        const std::string item = path.string() + " item " + hex;
        try {
            const auto thumb_jpeg = content_thumbnail(c.read(id, 'H'));
            const auto thumb = decode_jpeg(thumb_jpeg);
            check(thumb.width == 160 && (thumb.height == 90 || thumb.height == 89),
                  item + ": thumbnail is " + std::to_string(thumb.width) + " x " + std::to_string(thumb.height));
            ++s.thumbnails;
            s.thumbnails_89 += thumb.height == 89 ? 1 : 0;
            ++s.thumb_formats[describe(thumb_jpeg)];
            if (s.thumb.rgba.empty()) s.thumb = thumb;
            ++items;
            const auto body = c.read(id, 'B');
            if (kind == ContentKind::park) {
                const auto park = parse_saved_park(body);
                if (park.screenshot.empty()) { ++s.legacy_parks; continue; }
                const auto shot = decode_jpeg(park.screenshot);
                check(shot.width == 1152 && shot.height == 640,
                      item + ": screenshot is " + std::to_string(shot.width) + " x " + std::to_string(shot.height));
                ++s.screenshots;
                ++s.shot_formats[describe(park.screenshot)];
                if (s.shot.rgba.empty()) { s.shot = shot; s.shot_thumb = thumb; }
            } else if (kind == ContentKind::photo || kind == ContentKind::career_photo) {
                const auto photo = parse_photo_body(kind, body);
                if (photo.jpeg.empty()) continue;
                const auto img = decode_jpeg(photo.jpeg);
                ++s.photos;
                ++s.photo_formats[describe(photo.jpeg) + " " + std::to_string(img.width) + "x" + std::to_string(img.height)];
            }
        } catch (const std::exception& e) {
            check(false, item + ": " + e.what());
        }
    }
    std::printf("container %s (%s): %zu items\n", path.string().c_str(), std::string(content_container_name(kind)).c_str(), items);
}

void sample_checks(const std::vector<std::filesystem::path>& folders) {
    Samples s;
    for (const auto& folder : folders) {
        std::vector<std::pair<std::filesystem::path, ContentKind>> containers;
        std::vector<std::filesystem::path> pending{folder};
        while (!pending.empty()) { // a walk that steps over unreadable entries instead of stopping
            const auto dir = pending.back();
            pending.pop_back();
            std::error_code walk;
            for (std::filesystem::directory_iterator it(dir, walk), end; !walk && it != end; it.increment(walk)) {
                std::error_code type;
                const auto kind = container_kind(utf8_name(it->path()));
                if (it->is_directory(type)) {
                    pending.push_back(it->path());
                    if (kind && std::filesystem::exists(it->path() / "INDEX", type)) containers.emplace_back(it->path(), *kind);
                } else if (kind) {
                    std::vector<std::uint8_t> head(0x1000); // looks_like wants the first 4 KiB (the package header)
                    std::ifstream in(it->path(), std::ios::binary);
                    in.read(reinterpret_cast<char*>(head.data()), std::streamsize(head.size()));
                    head.resize(std::size_t(in.gcount()));
                    if (StfsPackage::looks_like(head)) containers.emplace_back(it->path(), *kind);
                }
            }
        }
        for (const auto& [path, kind] : containers) {
            try { check_container(path, kind, s); }
            catch (const std::exception& e) { check(false, path.string() + ": " + e.what()); }
        }
    }
    std::printf("real saves: %zu containers, %zu thumbnails decoded (%zu of them 160 x 89), %zu park screenshots (%zu legacy parks "
                "without one), %zu photo JPEGs\n",
                s.containers, s.thumbnails, s.thumbnails_89, s.screenshots, s.legacy_parks, s.photos);
    const std::array<std::pair<const char*, const std::map<std::string, std::size_t>*>, 3> tallies{
        {{"thumbnail", &s.thumb_formats}, {"screenshot", &s.shot_formats}, {"photo", &s.photo_formats}}};
    for (const auto& [name, formats] : tallies)
        for (const auto& [format, count] : *formats) std::printf("  %s format %s: %zu\n", name, format.c_str(), count);

    // the game's pipelines on real pictures: a thumbnail re-encoded under the .H limit; a screenshot shrunk to 160 x 90 for the
    // thumbnail and re-encoded under the screenshot limit
    if (!s.thumb.rgba.empty()) {
        const auto again = encode_jpeg_under(s.thumb, kJpegThumbnailLimit);
        const auto back = decode_jpeg(again);
        check(again.size() < kJpegThumbnailLimit && back.width == s.thumb.width && back.height == s.thumb.height,
              "re-encoded thumbnail fits the .H limit and decodes");
        std::printf("re-encoded thumbnail: %zu bytes (limit %zu, %s), PSNR %.2f dB against the decoded original\n", again.size(),
                    kJpegThumbnailLimit, describe(again).c_str(), psnr(s.thumb, back));
    }
    if (!s.shot.rgba.empty()) {
        const auto small = resize_bilinear(s.shot, 160, 90);
        const auto thumb = encode_jpeg_under(small, kJpegThumbnailLimit);
        const auto thumb_back = decode_jpeg(thumb);
        check(thumb.size() < kJpegThumbnailLimit && thumb_back.width == 160 && thumb_back.height == 90, "screenshot -> thumbnail fits and decodes");
        std::printf("screenshot shrunk to 160 x 90: %zu bytes (%s); PSNR %.2f dB against that park's own thumbnail\n", thumb.size(),
                    describe(thumb).c_str(), psnr(small, s.shot_thumb));
        const auto shot = encode_jpeg_under(s.shot, kJpegScreenshotLimit);
        const auto shot_back = decode_jpeg(shot);
        check(shot.size() < kJpegScreenshotLimit && shot_back.width == 1152 && shot_back.height == 640, "re-encoded screenshot fits and decodes");
        std::printf("re-encoded screenshot: %zu bytes (limit %zu, %s), PSNR %.2f dB against the decoded original\n", shot.size(),
                    kJpegScreenshotLimit, describe(shot).c_str(), psnr(s.shot, shot_back));
    }
}

int run(int argc, char** argv) {
    synthetic_checks();
    std::vector<std::filesystem::path> folders;
    for (int a = 1; a < argc; ++a) {
        const std::string arg = argv[a];
        if (arg.rfind("--", 0) == 0) { ++a; continue; } // the memcard test's options (--cas-db / --cas and their value)
        std::error_code ec;
        if (std::filesystem::is_directory(arg, ec)) folders.emplace_back(arg);
        else std::printf("skip %s (not a folder)\n", arg.c_str());
    }
    if (folders.empty()) std::printf("no sample folders: the real-save checks are skipped\n");
    else sample_checks(folders);
    std::printf("jpeg: %zu failures\n", g_failures);
    return g_failures ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0); // a crash keeps every line printed before it
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::printf("FAIL uncaught: %s\n", e.what());
        return 1;
    }
}
