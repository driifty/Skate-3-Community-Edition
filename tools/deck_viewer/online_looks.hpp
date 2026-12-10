#pragma once
// ==== online ==== Which skater each puppet shows (research/ONLINE.md "Other players' skaters").
// Every player of an online game sends its look in the Recipe message (online/remote_look.hpp). The puppets (the extra
// actors main.cpp reserves, a skater and a board each) start as copies of this game's own character; this is the
// bookkeeping that gives each one the look of the player on it: a look key per slot, one build at a time on a worker,
// the finished builds handed to DebugViewer::replace_extra_actors together (each call replaces the skater model's part of the
// scene's upload once; it rebuilt the whole upload, half a second in University, until 2026-12-06: research/ONLINE.md "The join freeze").
// The builds themselves are main.cpp's (they use its character loaders).
#include "skate3/online/remote_look.hpp"
#include "skate3/viewer/debug_viewer.hpp"

#include <chrono>
#include <cstdint>
#include <future>
#include <optional>
#include <string>
#include <vector>

namespace online_looks {

namespace net = skate3::online;

// Equal keys = the same skater on screen. A look this game cannot use (empty, refused, a format it does not know) is
// the stock skater, as a Skate 2 game shows its default skater for one.
inline std::string key_of(const net::DecodedLook& look, net::ByteSpan bytes) {
    using Format = net::DecodedLook::Format;
    if (look.format == Format::Skate3) {
        if (look.skate3.kind == net::Skate3Look::Kind::Marquee) return "marquee:" + look.skate3.text;
        if (look.skate3.kind == net::Skate3Look::Kind::Created) return "created:" + look.skate3.text;
        return "default";
    }
    if (look.format == Format::Skate2) {
        std::uint64_t h = 0xcbf29ce484222325ull; // FNV-1a of the whole blob
        for (const auto b : bytes) h = (h ^ b) * 0x100000001b3ull;
        return "skate2:" + look.skate2.category + ":" + look.skate2.schema + ":" + std::to_string(h);
    }
    return "default";
}

// A look built for one puppet.
struct Built {
    int puppet = -1;
    std::uint64_t user = 0, serial = 0;
    std::string key;                       // the key it was asked for
    std::string shown;                     // the key of what was built (the stock skater's when the asked one failed)
    std::string what;                      // for the log
    std::optional<skate3::assets::SkaterModel> model;
    std::vector<skate3::assets::MaterialMap> maps;
    // ==== custom pictures online ==== the player's own board (a created skater's: its deck, trucks, wheels, graphic and grip), or the
    // stock board again (`board_stock`) for a puppet whose last look had its own; none: the board instance stays as it is
    std::optional<skate3::assets::SkaterModel> board;
    std::vector<skate3::assets::MaterialMap> board_maps;
    bool board_stock = false;
    std::string error;
    double ms = 0.0;
};

struct Slot {
    std::string shown;                     // the look key of the bundle the instance holds
    std::uint64_t user = 0, serial = 0;    // the player on it and the recipe it was last taken up for
    bool own_board = false;                // ==== custom pictures online ==== its board instance holds a player's own board
    bool settled = true;                   // nothing in work for it: the puppet may be drawn
    double since = 0.0;                    // when the player took the slot / the recipe was taken up
};

class Board {
public:
    // `local_key`: the look of the bundle every slot starts with (this game's own character).
    void reset(std::size_t slots, std::string local_key) {
        slots_.assign(slots, Slot{});
        for (auto& slot : slots_) slot.shown = local_key;
        ready_.clear();
        // a build still running belongs to the scene that ended: its result is dropped when it comes
        stale_ = job_.valid();
    }
    std::size_t size() const { return slots_.size(); }
    Slot& slot(std::size_t k) { return slots_[k]; }
    bool busy() const { return job_.valid(); }
    void start(std::future<Built> job) { job_ = std::move(job); stale_ = false; }
    // The finished build, once.
    std::optional<Built> take() {
        if (!job_.valid() || job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return std::nullopt;
        std::optional<Built> out;
        try { out = job_.get(); } catch (const std::exception& e) { out = Built{}; out->error = e.what(); }
        if (std::exchange(stale_, false)) return std::nullopt;
        return out;
    }
    std::vector<Built>& ready() { return ready_; }
    // Whether the puppet of slot k may be drawn now: not while its player's look is awaited (three seconds from the
    // player's arrival) or being built (eight seconds at most: a build that hangs must not hide a player for good).
    bool visible(std::size_t k, double now) const {
        const Slot& slot = slots_[k];
        if (slot.serial == 0) return now - slot.since >= 3.0;
        return slot.settled || now - slot.since >= 8.0;
    }

private:
    std::vector<Slot> slots_;
    std::future<Built> job_;
    bool stale_ = false;
    std::vector<Built> ready_;
};

} // namespace online_looks
