// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/local_cas_graphics.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX // std::min / std::max, not the windows.h macros
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#endif

namespace skate3::assets {
#ifdef _WIN32
namespace {
using Microsoft::WRL::ComPtr;
using VideoTime = std::chrono::duration<std::int64_t, std::ratio<1, 10000000>>;
constexpr auto frame_interval = std::chrono::microseconds(33333);

struct MediaFoundation {
    HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool opened = (SUCCEEDED(apartment) || apartment == RPC_E_CHANGED_MODE) && SUCCEEDED(MFStartup(MF_VERSION));
    ~MediaFoundation() {
        if (opened) MFShutdown();
        if (SUCCEEDED(apartment)) CoUninitialize();
    }
};

class VideoReader {
public:
    enum class Status { picture, skip, end, error };
    struct Frame { ComPtr<IMFSample> sample; LONGLONG time{}, duration{}; };

    bool open(const std::filesystem::path& path) {
        if (!platform_.opened || path.empty()) return false;
        ComPtr<IMFAttributes> attributes;
        ComPtr<IMFMediaType> wanted, native;
        UINT32 w = 0, h = 0;
        return SUCCEEDED(MFCreateAttributes(&attributes, 1)) &&
               SUCCEEDED(attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE)) &&
               SUCCEEDED(MFCreateSourceReaderFromURL(path.c_str(), attributes.Get(), &reader_)) &&
               SUCCEEDED(reader_->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE)) &&
               SUCCEEDED(reader_->SetStreamSelection(stream, TRUE)) &&
               SUCCEEDED(reader_->GetNativeMediaType(stream, 0, &native)) &&
               SUCCEEDED(MFGetAttributeSize(native.Get(), MF_MT_FRAME_SIZE, &w, &h)) && valid_size(w, h) &&
               SUCCEEDED(MFCreateMediaType(&wanted)) &&
               SUCCEEDED(wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video)) &&
               SUCCEEDED(wanted->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32)) &&
               SUCCEEDED(reader_->SetCurrentMediaType(stream, nullptr, wanted.Get())) && refresh_format();
    }

    Status read(Frame& out) {
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        ComPtr<IMFSample> sample;
        if (FAILED(reader_->ReadSample(stream, 0, nullptr, &flags, &timestamp, &sample)) ||
            (flags & MF_SOURCE_READERF_ERROR)) return Status::error;
        if ((flags & (MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED | MF_SOURCE_READERF_NATIVEMEDIATYPECHANGED)) &&
            !refresh_format()) return Status::error;
        if (!sample) return (flags & MF_SOURCE_READERF_ENDOFSTREAM) ? Status::end : Status::skip;
        out = {std::move(sample), timestamp, 0};
        out.sample->GetSampleDuration(&out.duration);
        return Status::picture;
    }

    bool rewind() {
        PROPVARIANT start{};
        start.vt = VT_I8;
        return SUCCEEDED(reader_->SetCurrentPosition(GUID_NULL, start));
    }

    std::optional<SkateTexture> pixels(const Frame& frame, std::uint32_t width, std::uint32_t height) const {
        if (width < 5 || height < 5 || width > 2048 || height > 2048) return std::nullopt;
        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED(frame.sample->ConvertToContiguousBuffer(&buffer))) return std::nullopt;
        BufferLock lock{buffer.Get()};
        if (!lock.open(stride_, width_, height_)) return std::nullopt;

        SkateTexture image;
        image.width = width;
        image.height = height;
        image.rgba.resize(std::size_t(width) * height * 4);
        // Only the display aperture is picture: H.264 pads 1080 to 1088 rows (and odd sizes to 16).
        const double fit = std::min(double(width - 4) / view_w_, double(height - 4) / view_h_);
        const auto w = std::clamp(static_cast<std::uint32_t>(view_w_ * fit + .5), 1u, width - 4);
        const auto h = std::clamp(static_cast<std::uint32_t>(view_h_ * fit + .5), 1u, height - 4);
        const auto x0 = (width - w) / 2, y0 = (height - h) / 2;
        // Read RGB32 in BGRA byte order. The fourth byte is padding, so video is opaque.
        // Shrinking averages every source pixel under the output pixel (box filter), so detail is
        // kept instead of dropped; at 1:1 or when enlarging it reads the nearest source pixel.
        for (std::uint32_t y = 0; y < h; ++y) {
            const std::uint32_t sy0 = view_y_ + std::uint32_t(std::uint64_t(y) * view_h_ / h);
            const std::uint32_t sy1 = std::max(sy0 + 1, view_y_ + std::uint32_t(std::uint64_t(y + 1) * view_h_ / h));
            auto* dst = image.rgba.data() + (std::size_t(y + y0) * width + x0) * 4;
            for (std::uint32_t x = 0; x < w; ++x, dst += 4) {
                const std::uint32_t sx0 = view_x_ + std::uint32_t(std::uint64_t(x) * view_w_ / w);
                const std::uint32_t sx1 = std::max(sx0 + 1, view_x_ + std::uint32_t(std::uint64_t(x + 1) * view_w_ / w));
                std::uint32_t r = 0, g = 0, b = 0;
                for (std::uint32_t sy = sy0; sy < sy1; ++sy) {
                    const auto* src = lock.top + std::ptrdiff_t(sy) * lock.stride + std::size_t(sx0) * 4;
                    for (std::uint32_t sx = sx0; sx < sx1; ++sx, src += 4) { b += src[0]; g += src[1]; r += src[2]; }
                }
                const std::uint32_t n = (sy1 - sy0) * (sx1 - sx0), half = n / 2;
                dst[0] = std::uint8_t((r + half) / n); dst[1] = std::uint8_t((g + half) / n);
                dst[2] = std::uint8_t((b + half) / n); dst[3] = 255;
            }
        }
        return image;
    }

private:
    static constexpr DWORD stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
    MediaFoundation platform_;
    ComPtr<IMFSourceReader> reader_;
    UINT32 width_{}, height_{};
    UINT32 view_x_{}, view_y_{}, view_w_{}, view_h_{}; // the display aperture inside the decoded frame
    LONG stride_{};

    static bool valid_size(UINT32 w, UINT32 h) { return w && h && w <= 4096 && h <= 4096; }
    bool refresh_format() {
        ComPtr<IMFMediaType> type;
        GUID subtype{};
        UINT32 pitch = 0;
        if (FAILED(reader_->GetCurrentMediaType(stream, &type)) || FAILED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) ||
            subtype != MFVideoFormat_RGB32 || FAILED(MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &width_, &height_)) ||
            !valid_size(width_, height_)) return false;
        if (SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE, &pitch))) stride_ = std::bit_cast<LONG>(pitch);
        else if (FAILED(MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1, width_, &stride_))) return false;
        view_x_ = view_y_ = 0;
        view_w_ = width_;
        view_h_ = height_;
        // The converted RGB32 type often drops the aperture; the stream's native (compressed) type carries it.
        ComPtr<IMFMediaType> native;
        reader_->GetNativeMediaType(stream, static_cast<DWORD>(MF_SOURCE_READER_CURRENT_TYPE_INDEX), &native);
        const auto aperture = [&](IMFMediaType* source) {
            MFVideoArea area{};
            for (const GUID& key : {MF_MT_MINIMUM_DISPLAY_APERTURE, MF_MT_GEOMETRIC_APERTURE}) {
                if (!source || FAILED(source->GetBlob(key, reinterpret_cast<UINT8*>(&area), sizeof area, nullptr))) continue;
                const LONG x = area.OffsetX.value, y = area.OffsetY.value; // whole-pixel offsets (fract is unused for apertures)
                if (x < 0 || y < 0 || area.Area.cx <= 0 || area.Area.cy <= 0 ||
                    UINT32(x) + UINT32(area.Area.cx) > width_ || UINT32(y) + UINT32(area.Area.cy) > height_) continue;
                view_x_ = UINT32(x); view_y_ = UINT32(y); view_w_ = UINT32(area.Area.cx); view_h_ = UINT32(area.Area.cy);
                return true;
            }
            return false;
        };
        if (!aperture(type.Get())) aperture(native.Get());
        return true;
    }

    struct BufferLock {
        IMFMediaBuffer* buffer;
        ComPtr<IMF2DBuffer2> two_d;
        BYTE* top = nullptr;
        LONG stride = 0;
        bool locked = false;

        bool open(LONG default_stride, UINT32 w, UINT32 h) {
            BYTE* start = nullptr;
            DWORD bytes = 0;
            if (SUCCEEDED(buffer->QueryInterface(IID_PPV_ARGS(two_d.GetAddressOf())))) {
                locked = SUCCEEDED(two_d->Lock2DSize(MF2DBuffer_LockFlags_Read, &top, &stride, &start, &bytes));
            } else {
                locked = SUCCEEDED(buffer->Lock(&start, nullptr, &bytes));
                stride = default_stride;
                top = start;
                const auto bottom = -std::int64_t(stride) * (h - 1u);
                if (locked && stride < 0 && bottom < bytes) top += bottom;
            }
            if (!locked) return false;
            const auto delta = std::int64_t(stride) * (h - 1u);
            const auto first = std::int64_t(top - start);
            const auto row_bytes = std::uint64_t(w) * 4;
            return std::uint64_t(std::abs(std::int64_t(stride))) >= row_bytes &&
                   std::min(first, first + delta) >= 0 && std::uint64_t(std::max(first, first + delta)) + row_bytes <= bytes;
        }
        ~BufferLock() {
            if (locked) { if (two_d) two_d->Unlock2D(); else buffer->Unlock(); }
        }
    };
};
} // namespace
#endif

std::optional<SkateTexture> local_cas_video_poster(const std::filesystem::path& path, std::uint32_t width, std::uint32_t height) {
#ifdef _WIN32
    VideoReader reader;
    if (!reader.open(path)) return std::nullopt;
    for (unsigned i = 0; i < 32; ++i) {
        VideoReader::Frame frame;
        const auto status = reader.read(frame);
        if (status == VideoReader::Status::picture) return reader.pixels(frame, width, height);
        if (status != VideoReader::Status::skip) break;
    }
#endif
    return std::nullopt;
}

struct LocalCasVideo::Impl {
    std::atomic<std::shared_ptr<const SkateTexture>> latest;
    std::jthread worker;

    Impl(std::string reference, std::uint32_t width, std::uint32_t height)
        : worker([this, reference = std::move(reference), width, height](std::stop_token stop) {
#ifdef _WIN32
            try { play(reference, width, height, stop); }
            catch (const std::exception& e) { std::clog << "CAS_GRAPHIC video stopped: " << e.what() << '\n'; }
#endif
        }) {}

#ifdef _WIN32
    void play(const std::string& reference, std::uint32_t width, std::uint32_t height, std::stop_token stop) {
        VideoReader reader;
        if (!reader.open(local_cas_graphic_path(reference))) return;
        using Clock = std::chrono::steady_clock;
        std::mutex mutex;
        std::condition_variable_any wake;
        std::unique_lock lock(mutex);
        auto start = Clock::now(), previous = Clock::time_point::min();
        std::optional<LONGLONG> first_time;
        auto end = start;
        while (!stop.stop_requested()) {
            VideoReader::Frame frame;
            const auto status = reader.read(frame);
            if (status == VideoReader::Status::skip) continue;
            if (status == VideoReader::Status::error) break;
            if (status == VideoReader::Status::end) {
                if (!first_time || !reader.rewind()) break;
                wake.wait_until(lock, stop, end, [] { return false; });
                start = Clock::now();
                previous = Clock::time_point::min();
                first_time.reset();
                continue;
            }
            if (!first_time) first_time = frame.time;
            // Clamp malformed time stamps before duration conversion. A normal clip loops at its actual end.
            constexpr LONGLONG max_time = 24LL * 60 * 60 * 10000000;
            if (frame.time < -max_time || frame.time > max_time) break;
            const auto due = start + VideoTime{std::max<LONGLONG>(0, frame.time - *first_time)};
            end = due + std::max(VideoTime{std::clamp(frame.duration, 0LL, max_time)}, VideoTime{frame_interval});
            if (previous != Clock::time_point::min() && due - previous < frame_interval) continue;
            auto image = reader.pixels(frame, width, height);
            if (!image) break;
            wake.wait_until(lock, stop, due, [] { return false; });
            if (stop.stop_requested()) break;
            latest.store(std::make_shared<const SkateTexture>(std::move(*image)), std::memory_order_release);
            previous = due;
        }
    }
#endif
};

LocalCasVideo::LocalCasVideo(std::string reference, std::uint32_t width, std::uint32_t height)
    : impl_(std::make_unique<Impl>(std::move(reference), width, height)) {}
LocalCasVideo::~LocalCasVideo() = default;
std::shared_ptr<const SkateTexture> LocalCasVideo::latest() const { return impl_->latest.load(std::memory_order_acquire); }

} // namespace skate3::assets
