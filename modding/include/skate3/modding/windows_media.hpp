// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== Media Controls ==== (built-in mod, research/modding/MEDIA_CONTROLS.md) the game's music controls drive whatever is playing
// in Windows: the media session Windows shows by its volume flyout and answers the keyboard's media keys with (Spotify, a
// browser, any app that registers with the System Media Transport Controls; WinRT Windows.Media.Control,
// GlobalSystemMediaTransportControlsSessionManager, Windows 10 1809 and later).
//
// Two parts:
//  - media_controls(): what the Media Controls mod asks of the game while it runs (builtin_mods.cpp sets it; main.cpp reads it);
//  - windows_media: the connection to Windows' current media session. A worker thread of its own talks to Windows (every WinRT
//    call is asynchronous and may wait on another process), so the game's frame only reads a copy and queues commands.
// main.cpp opens the connection while the mod runs. A --hidden test run opens it read-only: commands are logged, never sent,
// so a test never pauses or skips the music of whoever is at the PC.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace skate3::modding {

struct MediaControlsSettings {
    bool on = false;
    // The game's own soundtrack while the mod runs: 0 muted (Windows plays the music), 1 only while nothing plays in Windows
    // (paused or no player open), 2 as usual (both).
    int game_music = 0;
    bool popup = true; // the game's now-playing popup (the chyron) shows each new Windows track
    bool operator==(const MediaControlsSettings&) const = default;
};
const MediaControlsSettings& media_controls();
void set_media_controls(const MediaControlsSettings&);

namespace windows_media {

enum class Command { toggle_play_pause, next, previous };

struct NowPlaying {
    bool connected = false; // Windows answered (the session manager exists)
    bool session = false;   // an app has a media session
    bool playing = false;   // its playback status is Playing
    bool can_next = false, can_previous = false, can_toggle = false;
    std::u16string title, artist, album;
    std::string app;         // its AppUserModelId ("Spotify.exe", "MSEdge", ...)
    std::uint64_t track = 0; // goes up each time the title or artist changes (a new track to announce)
    // The track's cover (the session's thumbnail), cover_size x cover_size RGBA8, rows top down, centre-cropped to a square;
    // null when the app gives none. Read with the track it belongs to (a new title comes with its cover when there is one).
    // cover_serial goes up each time the picture changes (0 = never had one).
    std::shared_ptr<const std::vector<std::uint8_t>> cover;
    std::uint64_t cover_serial = 0;
};
inline constexpr std::uint32_t cover_size = 256;

// Opens the connection (starts the worker) if it is not open. send_commands = false: commands are only logged.
void open(bool send_commands);
// Closes it (the worker stops; waits at most for the call it is in). Also done at exit.
void close();
bool is_open();
// The latest copy of the session (all false / empty when closed or before the worker's first look).
NowPlaying now();
// Queued for the worker, which sends it at once and looks at the session again right after.
void send(Command);
const char* name(Command);
// Lines for the game log since the last call ("MEDIA ...").
std::vector<std::string> take_log();
// UTF-16 -> UTF-8 (the settings rows' text).
std::string utf8(const std::u16string&);

} // namespace windows_media
} // namespace skate3::modding
