// HOST test helper for the Media Controls mod (research/modding/MEDIA_CONTROLS.md): a silent fake "music app". It registers a
// Windows media session (SMTC) on a hidden window, says it is playing "Fake Track N" (with a made-up cover) and answers Play / Pause / Next /
// Previous by changing its own state, printing FAKE lines. It plays no audio. Before starting it lists the media sessions
// Windows already has and refuses to run if there is any, so a test never drives someone's real music.
// Not built by default: cmake --build <dir> --config Release --target skate3_fake_media_session
// Usage: skate3_fake_media_session.exe [seconds]
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <systemmediatransportcontrolsinterop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace winrt;
using namespace winrt::Windows::Media;

static const wchar_t* kTitles[] = {L"Fake Track One", L"Fake Track Two", L"Fake Track Three"};
static const wchar_t* kArtists[] = {L"Test Artist A", L"Test Artist B", L"Test Artist C"};
static int g_track = 0;
static bool g_playing = true;

// The track's cover: a 96 x 64 BMP (wider than square, so the game's centre crop shows): red / green / blue by track with a
// white diagonal, and a yellow 16 x 16 mark at the top left of the middle 64 x 64 (where the cropped cover's top left is).
static winrt::Windows::Storage::Streams::RandomAccessStreamReference cover_for(int track) {
    using namespace winrt::Windows::Storage::Streams;
    constexpr int w = 96, h = 64, row = w * 3;
    std::vector<std::uint8_t> bmp(54 + static_cast<std::size_t>(row) * h, 0);
    const auto put32 = [&](std::size_t at, std::uint32_t v) { for (int k = 0; k < 4; ++k) bmp[at + k] = static_cast<std::uint8_t>(v >> (8 * k)); };
    bmp[0] = 'B'; bmp[1] = 'M';
    put32(2, static_cast<std::uint32_t>(bmp.size())); put32(10, 54); put32(14, 40); put32(18, w); put32(22, h);
    bmp[26] = 1; bmp[28] = 24; put32(34, static_cast<std::uint32_t>(row) * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            std::uint8_t r = 40, g = 40, b = 40;
            const std::uint8_t shade = static_cast<std::uint8_t>(120 + x);
            if (track == 0) r = shade; else if (track == 1) g = shade; else b = shade;
            if (std::abs((x - 16) - y) < 3) r = g = b = 255;
            if (x >= 16 && x < 32 && y < 16) { r = 255; g = 230; b = 0; }
            const std::size_t at = 54 + static_cast<std::size_t>(h - 1 - y) * row + static_cast<std::size_t>(x) * 3; // rows bottom up
            bmp[at] = b; bmp[at + 1] = g; bmp[at + 2] = r;
        }
    InMemoryRandomAccessStream stream;
    DataWriter writer(stream);
    writer.WriteBytes(bmp);
    writer.StoreAsync().get();
    writer.FlushAsync().get();
    writer.DetachStream();
    stream.Seek(0);
    return RandomAccessStreamReference::CreateFromStream(stream);
}

static void show(SystemMediaTransportControls const& smtc) {
    auto du = smtc.DisplayUpdater();
    du.Type(MediaPlaybackType::Music);
    du.MusicProperties().Title(kTitles[g_track]);
    du.MusicProperties().Artist(kArtists[g_track]);
    du.MusicProperties().AlbumTitle(L"Fake Album");
    du.Thumbnail(cover_for(g_track));
    du.Update();
    smtc.PlaybackStatus(g_playing ? MediaPlaybackStatus::Playing : MediaPlaybackStatus::Paused);
    std::wprintf(L"FAKE now %ls - %ls (%ls)\n", kTitles[g_track], kArtists[g_track], g_playing ? L"playing" : L"paused");
    std::fflush(stdout);
}

int wmain(int argc, wchar_t** argv) {
    const int seconds = argc > 1 ? _wtoi(argv[1]) : 120;
    init_apartment(apartment_type::single_threaded);
    {
        using namespace winrt::Windows::Media::Control;
        auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        auto sessions = manager.GetSessions();
        std::wprintf(L"FAKE sessions before start: %u\n", sessions.Size());
        for (auto const& s : sessions) std::wprintf(L"FAKE   other session: %ls\n", s.SourceAppUserModelId().c_str());
        std::fflush(stdout);
        if (sessions.Size() != 0) { std::wprintf(L"FAKE refusing: something else is a media session\n"); return 2; }
    }
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"FakeSmtcTestWindow";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Fake SMTC test", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr,
                                nullptr, wc.hInstance, nullptr); // never shown
    auto interop = get_activation_factory<SystemMediaTransportControls, ISystemMediaTransportControlsInterop>();
    SystemMediaTransportControls smtc{nullptr};
    check_hresult(interop->GetForWindow(hwnd, guid_of<SystemMediaTransportControls>(), put_abi(smtc)));
    smtc.IsEnabled(true);
    smtc.IsPlayEnabled(true);
    smtc.IsPauseEnabled(true);
    smtc.IsNextEnabled(true);
    smtc.IsPreviousEnabled(true);
    smtc.ButtonPressed([hwnd](auto const&, SystemMediaTransportControlsButtonPressedEventArgs const& args) {
        PostMessageW(hwnd, WM_APP, static_cast<WPARAM>(args.Button()), 0);
    });
    show(smtc);
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_ALLINPUT);
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_APP) {
                const auto button = static_cast<SystemMediaTransportControlsButton>(m.wParam);
                const wchar_t* name = L"other";
                switch (button) {
                case SystemMediaTransportControlsButton::Play: name = L"Play"; g_playing = true; break;
                case SystemMediaTransportControlsButton::Pause: name = L"Pause"; g_playing = false; break;
                case SystemMediaTransportControlsButton::Next: name = L"Next"; g_track = (g_track + 1) % 3; break;
                case SystemMediaTransportControlsButton::Previous: name = L"Previous"; g_track = (g_track + 2) % 3; break;
                default: break;
                }
                std::wprintf(L"FAKE button %ls\n", name);
                show(smtc);
            } else {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
        }
    }
    std::wprintf(L"FAKE done\n");
    std::fflush(stdout);
    DestroyWindow(hwnd);
    return 0;
}
