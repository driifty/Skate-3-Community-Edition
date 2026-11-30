// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== demo files v2 ==== THE LAST RUN OF A CHALLENGE (user, 2026-11-30: "if you're in a challenge either online or party play and
// you click f10 after its your round make it save the full last run instead of saving the flashback length").
//
// F10 saves the last two minutes of the run's history. In a challenge (Party Play or online) it saves this player's last run
// instead: from the tick the run began to the tick it ended (to now while it goes on). The game feeds every recorded tick and says
// whose turn it was (`actor`); this class keeps the stretches and says which range F10 saves.
//
//   actor -1   no challenge is running
//   actor -2   a challenge runs but this player is not skating: another player's turn, no turn yet, or this skater is pinned (the
//              scripts hold it through the intro scene, the round prompt and the 3-2-1, and for a moment at a respawn)
//   actor >= 0 a turn / round of this player, the skater free (Party Play: the player shown, so a run a turn; online: 0, this game's
//              own player)
//
// A run is a stretch of ticks with the same actor. Runs under two seconds are not runs (a turn handed over and back). A run the
// skater leaves (pinned, or the challenge ends) and returns to within five seconds is one run (a respawn pins it for a moment). A
// run that began less than ten seconds ago is not "the last" while an earlier one exists (Party Play hands the turn to the next
// player the moment a round ends, and F10 right after your round means the round). The last run is kept while the challenge
// goes on and for 20 seconds after it ends.
//
// User, 2026-11-30 (second report): "it saves the last like 50 s when the run was 35": the run began when the challenge started,
// so it held the intro scene and the 3-2-1. Now it begins when the skater is free.
#include <cstdint>
#include <optional>
#include <utility>

namespace skate3::replay::demo {

class ChallengeRun {
public:
    static constexpr std::uint64_t shortest = 2 * 60;   // ticks: under this a stretch is not a run
    static constexpr std::uint64_t fresh = 10 * 60;     // ticks: a run younger than this does not replace an earlier last run
    static constexpr std::uint64_t kept_after = 20 * 60; // ticks: the last run is kept this long after the challenge ends
    static constexpr std::uint64_t rejoin = 5 * 60;     // ticks: a run left and returned to within this is one run

    // The tick of index `t` was just recorded and belongs to `now`.
    void tick(std::uint64_t t, int now) {
        if (now == actor_) {
            if (began_ && left_at_ && t - *left_at_ > rejoin) finish_paused();
            return;
        }
        if (actor_ >= 0) {
            if (now < 0) left_at_ = t;  // the run is paused: the skater may come back at once
            else end_run(t);            // another player's run begins
        }
        actor_ = now;
        if (now >= 0) {
            if (began_ && left_at_ && run_actor_ == now && t - *left_at_ <= rejoin) left_at_.reset(); // the same run goes on
            else {
                finish_paused();
                began_ = t;
                run_actor_ = now;
                left_at_.reset();
            }
        }
    }

    // [from, to) the range F10 saves with `n` ticks recorded so far; nullopt: no run to save (F10 saves the two minutes).
    std::optional<std::pair<std::uint64_t, std::uint64_t>> pick(std::uint64_t n) const {
        const bool in_challenge = actor_ != -1;
        const auto earlier = [&]() -> std::optional<std::pair<std::uint64_t, std::uint64_t>> {
            const bool kept = previous_ && (in_challenge || n - previous_->second <= kept_after);
            return kept ? previous_ : std::nullopt;
        };
        if (began_ && left_at_) { // the run has ended (it could still be joined again within `rejoin`)
            if (*left_at_ - *began_ >= shortest && (in_challenge || n - *left_at_ <= kept_after)) return std::make_pair(*began_, *left_at_);
            return earlier();
        }
        if (began_) {
            if (n - *began_ < fresh)
                if (const auto last = earlier()) return last;
            return std::make_pair(*began_, n);
        }
        return earlier();
    }

    int actor() const { return actor_; }
    const std::optional<std::uint64_t>& began() const { return began_; }

private:
    void end_run(std::uint64_t t) {
        if (began_ && t - *began_ >= shortest) previous_ = std::make_pair(*began_, t);
        began_.reset();
        left_at_.reset();
    }
    void finish_paused() {
        if (began_ && left_at_) {
            if (*left_at_ - *began_ >= shortest) previous_ = std::make_pair(*began_, *left_at_);
            began_.reset();
            left_at_.reset();
        }
    }

    int actor_ = -1, run_actor_ = -1;
    std::optional<std::uint64_t> began_, left_at_;
    std::optional<std::pair<std::uint64_t, std::uint64_t>> previous_;
};

} // namespace skate3::replay::demo
