// SPDX-License-Identifier: GPL-3.0-only
// ==== Media Controls ==== the connection to Windows' current media session (windows_media.hpp; research/modding/MEDIA_CONTROLS.md).
// HOST (Community Edition): nothing here is from the game. Windows.Media.Control through C++/WinRT, on a worker thread of its own
// in the multi-threaded apartment: each WinRT call that waits (the session manager, a track's properties, a command) is bounded by
// wait_for, so closing never hangs on an app that does not answer, and the game's frame never waits on Windows at all.
#include "skate3/modding/windows_media.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>
#include <algorithm>
#include <cmath>
#endif

namespace skate3::modding {
namespace {
MediaControlsSettings g_settings; // main thread only (the mod sets it, main.cpp reads it)
} // namespace

const MediaControlsSettings& media_controls() { return g_settings; }
void set_media_controls(const MediaControlsSettings& s) { g_settings = s; }

namespace windows_media {

std::string utf8(const std::u16string& s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        std::uint32_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000)
            c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00u);
        else if (c >= 0xD800 && c < 0xE000) c = 0xFFFD; // a lone surrogate
        if (c < 0x80) out += static_cast<char>(c);
        else if (c < 0x800) { out += static_cast<char>(0xC0 | (c >> 6)); out += static_cast<char>(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) {
            out += static_cast<char>(0xE0 | (c >> 12)); out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (c >> 18)); out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

const char* name(Command c) {
    switch (c) {
    case Command::toggle_play_pause: return "play/pause";
    case Command::next: return "next track";
    case Command::previous: return "previous track";
    }
    return "?";
}

namespace {

class Worker {
public:
    explicit Worker(bool send_commands) : send_commands_(send_commands), thread_([this] { run(); }) {}
    ~Worker() {
        { std::lock_guard lock(mutex_); stop_ = true; }
        wake_.notify_all();
        if (thread_.joinable()) thread_.join();
    }
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    NowPlaying now() { std::lock_guard lock(mutex_); return state_; }
    void send(Command c) {
        { std::lock_guard lock(mutex_); commands_.push_back(c); }
        wake_.notify_all();
    }
    std::vector<std::string> take_log() { std::lock_guard lock(mutex_); return std::exchange(log_, {}); }

private:
    const bool send_commands_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stop_ = false;
    std::deque<Command> commands_;
    NowPlaying state_;
    std::vector<std::string> log_;
    std::thread thread_; // last: it starts once everything above exists

    void say(std::string line) { std::lock_guard lock(mutex_); log_.push_back("MEDIA " + std::move(line)); }

#if defined(_WIN32)
    static std::u16string text(const winrt::hstring& s) { return std::u16string(s.begin(), s.end()); }
    static std::string narrow(const winrt::hstring& s) { return utf8(text(s)); }
    static std::string hex(std::int32_t code) { char b[16]; std::snprintf(b, sizeof b, "0x%08X", static_cast<std::uint32_t>(code)); return b; }

    // The session's thumbnail as a cover_size square: scaled so its short side fits, the middle cut out (a video's 16:9 picture
    // too), RGBA8 top down. Null when there is none or it does not decode in time.
    static std::shared_ptr<const std::vector<std::uint8_t>> decode_cover(const winrt::Windows::Storage::Streams::IRandomAccessStreamReference& ref) {
        using namespace winrt::Windows::Graphics::Imaging;
        using winrt::Windows::Foundation::AsyncStatus;
        using namespace std::chrono_literals;
        if (!ref) return nullptr;
        try {
            auto open = ref.OpenReadAsync();
            if (open.wait_for(2s) != AsyncStatus::Completed) { if (open.Status() == AsyncStatus::Started) open.Cancel(); return nullptr; }
            const auto stream = open.GetResults();
            auto create = BitmapDecoder::CreateAsync(stream);
            if (create.wait_for(2s) != AsyncStatus::Completed) { if (create.Status() == AsyncStatus::Started) create.Cancel(); return nullptr; }
            const auto decoder = create.GetResults();
            const std::uint32_t w = decoder.OrientedPixelWidth(), h = decoder.OrientedPixelHeight();
            if (w == 0 || h == 0) return nullptr;
            const double scale = static_cast<double>(cover_size) / static_cast<double>(std::min(w, h));
            const auto sw = std::max(cover_size, static_cast<std::uint32_t>(std::lround(w * scale)));
            const auto sh = std::max(cover_size, static_cast<std::uint32_t>(std::lround(h * scale)));
            BitmapTransform transform;
            transform.ScaledWidth(sw);
            transform.ScaledHeight(sh);
            transform.InterpolationMode(BitmapInterpolationMode::Fant);
            transform.Bounds(BitmapBounds{(sw - cover_size) / 2, (sh - cover_size) / 2, cover_size, cover_size});
            auto pixels = decoder.GetPixelDataAsync(BitmapPixelFormat::Rgba8, BitmapAlphaMode::Straight, transform,
                                                    ExifOrientationMode::RespectExifOrientation, ColorManagementMode::DoNotColorManage);
            if (pixels.wait_for(2s) != AsyncStatus::Completed) { if (pixels.Status() == AsyncStatus::Started) pixels.Cancel(); return nullptr; }
            const auto data = pixels.GetResults().DetachPixelData();
            if (data.size() != static_cast<std::size_t>(cover_size) * cover_size * 4) return nullptr;
            return std::make_shared<const std::vector<std::uint8_t>>(data.begin(), data.end());
        } catch (const winrt::hresult_error&) { return nullptr; }
    }

    void run() {
        using namespace winrt::Windows::Media::Control;
        using winrt::Windows::Foundation::AsyncStatus;
        using namespace std::chrono_literals;
        try { winrt::init_apartment(winrt::apartment_type::multi_threaded); }
        catch (const winrt::hresult_error& e) { say("no WinRT on this thread (" + hex(e.code()) + "): Windows media is not available"); return; }
        {
            GlobalSystemMediaTransportControlsSessionManager manager{nullptr};
            std::chrono::steady_clock::time_point asked{};
            bool told_unavailable = false;
            NowPlaying seen; // what was last logged
            std::uint64_t track = 0;
            std::shared_ptr<const std::vector<std::uint8_t>> cover; // the current track's
            std::uint64_t cover_serial = 0;
            int cover_looks = -1; // looks since the track changed while its cover is still read (-1: done)
            auto wait = 0ms;
            for (;;) {
                std::deque<Command> todo;
                {
                    std::unique_lock lock(mutex_);
                    wake_.wait_for(lock, wait, [&] { return stop_ || !commands_.empty(); });
                    if (stop_) break;
                    todo.swap(commands_);
                }
                wait = 500ms; // the session is looked at twice a second (and right after a command)
                // The session manager (asked again every 5 s until Windows gives one: Windows 10 1809+, a desktop session).
                if (!manager && (asked == std::chrono::steady_clock::time_point{} || std::chrono::steady_clock::now() - asked > 5s)) {
                    asked = std::chrono::steady_clock::now();
                    try {
                        auto op = GlobalSystemMediaTransportControlsSessionManager::RequestAsync();
                        if (op.wait_for(3s) == AsyncStatus::Completed) manager = op.GetResults();
                        else op.Cancel();
                    } catch (const winrt::hresult_error& e) {
                        if (!told_unavailable) say("Windows media sessions unavailable (" + hex(e.code()) + ")");
                        told_unavailable = true;
                    }
                    if (manager) say(std::string("connected to Windows media sessions") + (send_commands_ ? "" : " (read only: a hidden test run)"));
                }
                NowPlaying next;
                next.connected = static_cast<bool>(manager);
                GlobalSystemMediaTransportControlsSession session{nullptr};
                if (manager) {
                    try { session = manager.GetCurrentSession(); }
                    catch (const winrt::hresult_error&) { session = nullptr; }
                }
                std::string app;
                if (session) { try { app = narrow(session.SourceAppUserModelId()); } catch (const winrt::hresult_error&) {} }
                bool got = false; // the track's properties were read this time
                winrt::Windows::Storage::Streams::IRandomAccessStreamReference thumbnail{nullptr};
                for (const Command c : todo) {
                    if (!session) { say(std::string(name(c)) + ": nothing is playing in Windows (no media session)"); continue; }
                    if (!send_commands_) { say(std::string(name(c)) + " for " + app + " not sent (a hidden test run)"); continue; }
                    try {
                        auto op = c == Command::toggle_play_pause ? session.TryTogglePlayPauseAsync()
                                : c == Command::next             ? session.TrySkipNextAsync()
                                                                 : session.TrySkipPreviousAsync();
                        const auto status = op.wait_for(2s);
                        const bool done = status == AsyncStatus::Completed && op.GetResults();
                        if (status == AsyncStatus::Started) op.Cancel();
                        say(std::string(name(c)) + " -> " + app + (done ? "" : status == AsyncStatus::Completed ? " (the app refused)" : " (no answer)"));
                    } catch (const winrt::hresult_error& e) { say(std::string(name(c)) + " -> " + app + " failed (" + hex(e.code()) + ")"); }
                }
                if (!todo.empty()) wait = 150ms; // the app changes its state on its own time: look again soon
                if (session) {
                    next.session = true;
                    next.app = app;
                    try {
                        const auto info = session.GetPlaybackInfo();
                        next.playing = info.PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
                        const auto controls = info.Controls();
                        next.can_next = controls.IsNextEnabled();
                        next.can_previous = controls.IsPreviousEnabled();
                        next.can_toggle = controls.IsPlayPauseToggleEnabled() || controls.IsPlayEnabled() || controls.IsPauseEnabled();
                    } catch (const winrt::hresult_error&) {}
                    try {
                        auto op = session.TryGetMediaPropertiesAsync();
                        if (op.wait_for(2s) == AsyncStatus::Completed) {
                            const auto p = op.GetResults();
                            next.title = text(p.Title());
                            next.artist = text(p.Artist());
                            next.album = text(p.AlbumTitle());
                            try { thumbnail = p.Thumbnail(); } catch (const winrt::hresult_error&) {}
                            got = true;
                        } else op.Cancel();
                    } catch (const winrt::hresult_error&) {}
                    if (!got) { next.title = seen.title; next.artist = seen.artist; next.album = seen.album; } // (keep the last)
                }
                const bool new_track = next.title != seen.title || next.artist != seen.artist;
                if (new_track) {
                    if (!next.title.empty()) ++track;
                    if (!next.title.empty()) say("now playing (" + next.app + "): " + utf8(next.title) + (next.artist.empty() ? "" : " - " + utf8(next.artist)));
                }
                // The cover: read with the new title (so the popup gets both at once), then again 1.5 s and 3 s later (an app may set
                // the picture after the title), and on every look while there is none, for 3 s.
                if (new_track) { cover.reset(); cover_looks = next.title.empty() ? -1 : 0; }
                if (cover_looks >= 0 && got) {
                    if (cover_looks == 0 || cover_looks == 3 || cover_looks == 6 || !cover)
                        if (auto fresh = decode_cover(thumbnail); fresh && (!cover || *fresh != *cover)) {
                            cover = std::move(fresh);
                            ++cover_serial;
                            say("album cover for " + utf8(next.title));
                        }
                    if (++cover_looks > 6) {
                        if (!cover) say("no album cover for " + utf8(next.title));
                        cover_looks = -1;
                    }
                }
                next.cover = cover;
                next.cover_serial = cover_serial;
                next.track = track;
                if (next.session != seen.session || next.app != seen.app || next.playing != seen.playing)
                    say(!next.session ? std::string("no media session in Windows") : next.app + (next.playing ? " playing" : " paused / stopped"));
                seen = next;
                { std::lock_guard lock(mutex_); state_ = std::move(next); }
            }
        }
        winrt::uninit_apartment();
    }
#else
    void run() { say("Windows media sessions exist only on Windows"); }
#endif
};

std::unique_ptr<Worker>& worker() {
    static std::unique_ptr<Worker> w; // closed at exit (its destructor waits for the worker)
    return w;
}
std::vector<std::string>& pending_log() { static std::vector<std::string> lines; return lines; }

} // namespace

void open(bool send_commands) {
    if (worker()) return;
    worker() = std::make_unique<Worker>(send_commands);
}
void close() {
    if (!worker()) return;
    auto w = std::move(worker());
    w.reset(); // joins the thread
    pending_log().push_back("MEDIA closed");
}
bool is_open() { return static_cast<bool>(worker()); }
NowPlaying now() { return worker() ? worker()->now() : NowPlaying{}; }
void send(Command c) {
    if (worker()) worker()->send(c);
    else pending_log().push_back(std::string("MEDIA ") + name(c) + ": not connected");
}
std::vector<std::string> take_log() {
    auto out = std::exchange(pending_log(), {});
    if (worker()) for (auto& line : worker()->take_log()) out.push_back(std::move(line));
    return out;
}

} // namespace windows_media
} // namespace skate3::modding
