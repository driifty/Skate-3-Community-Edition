// SPDX-License-Identifier: GPL-3.0-only
// ==== online ==== an online challenge round (research/ONLINE.md "Challenges"), on the Skate 2 Rust port's protocol
// (its docs/online/facts.md and session/online/online_challenge.rs).
//
// TU3's online challenges are lockstep: every console simulates every skater. The Rust port's are a lockstep of FACTS:
// each game simulates only its own skater and sends, tick by tick, what the challenge reads of it (a MissionFrame:
// skate3/online/facts.hpp); every game runs the whole challenge script for every player on those frames, in the same
// tick order, so turns, scores and results come out of the shared run and need no packets of their own. This host is
// that run for the port: TU3's challenge state graph (missions/ ChallengeRuntime, as Party Play runs it) with one seat
// per player, the local seat fed by the port's ScoreModule and the others by the network.
//
// What paces a round (Round::contributors there): before the first turn every player; in a turn-based challenge the
// player whose turn it is (the last one AI.RepositionAI moved with the camera) and any player being teleported. A
// player that paces sends its facts for every tick it produces; a tick of the challenge runs once the facts of every
// pacing player are in. The others stand at their last facts and send none.
//
// A round is shared with the Rust port's games (1-Up: the one type that runs Skate 3's own graph there), so the tick
// follows that port's rules, the Skate 2 engine's, not TU3's as Party Play has them: when the graph starts, the order a
// tick queues its messages in, when effects, HUD groups and presentations report (research/ONLINE.md "Against a
// Rust-port game"). RUN against the real Rust game 2026-11-15: a whole 1-Up game with every state change on the same
// tick. Do not move these toward TU3's timing: the other game has to see the same tick.
//
// HOST (labelled): the local MissionFrame is built from the ScoreModule's events as Party Play's messages are
// (party_play_host.hpp), the trigger tests use the deck position, scenes and highlight reels are not played, votes are
// not played.
#pragma once
#if defined(SKATE3_HAS_MISSIONS)
#include "party_play_host.hpp"
#include "skate3/online/facts.hpp"
#include "skate3/online/protocol.hpp"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>

namespace online_challenge {
namespace sm = skate3::missions;
namespace sa = skate3::assets;
namespace net = skate3::online;
using V = sm::ChallengeValue;
using Matrix = party_play::Matrix;

// Sk8::Random::RandValue 0x82A6DBC8 as the Rust port has it (math/native_skater_random.rs): six words seeded from the
// round's seed, an add-with-carry chain. Every game draws the same numbers in the same order.
struct RoundRandom {
    std::array<std::uint32_t, 6> values{};
    void seed(std::uint32_t seed) {
        static constexpr std::array<std::uint32_t, 6> initial{0xf22d0e56u, 0x883126e9u, 0xc624dd2fu, 0x0702c49cu, 0x9e353f7du, 0x6fdf3b64u};
        for (std::size_t i = 0; i < 6; ++i) values[i] = seed + initial[i];
    }
    std::uint32_t next() {
        const std::uint32_t last = values[5], fourth = values[4];
        std::uint32_t sum = fourth + last;
        const std::uint32_t carry = sum < last || sum < fourth ? 1u : 0u;
        const std::uint32_t third = values[3];
        values[4] = sum;
        const std::uint32_t second = values[2], first = values[1];
        sum = third + sum + carry;
        const std::uint32_t head = values[0];
        values[3] = sum;
        const std::uint32_t next_second = second + sum + (sum < third ? 1u : 0u); // the native compares the final wrapped sum
        values[2] = next_second;
        const std::uint32_t next_first = first + next_second + (next_second < second ? 1u : 0u);
        values[1] = next_first;
        values[5] = last + 1;
        std::uint32_t result = head + next_first + (next_first < first ? 1u : 0u);
        values[0] = result;
        if (last == 0xffffffffu)
            for (int slot = 4; slot >= 1; --slot) {
                values[static_cast<std::size_t>(slot)] += 1;
                if (values[static_cast<std::size_t>(slot)] != 0) break;
                if (slot == 1) values[0] = ++result;
            }
        return result;
    }
    // Simulation::GetRandom(min, max): fmadds(word x (max - min), 2^-32, min).
    float range(float lo, float hi) {
        const float product = static_cast<float>(next()) * (hi - lo);
        return std::fma(product, std::bit_cast<float>(0x2f800000u), lo);
    }
};

class Host final : public sm::ChallengeGame {
public:
    // ---- the viewer's side (main.cpp)
    std::function<bool(const Matrix&, bool on_board)> teleport;         // location_teleport: the local skater
    std::function<const skate3::scoring::ScorableInfo*(int)> scorable;  // the TU3 scorable table (score feed catalog)
    std::function<std::string(int)> trick_label;
    std::vector<std::string> log; // ONLINE_CHALLENGE lines for stdout
    std::string error;

    // One tick's facts of the local skater, for the server.
    struct OutFacts {
        std::uint32_t tick = 0, stint = 0;
        net::FactsNotes notes;
        net::Bytes data;
    };
    // The local game's result once its script finished (Online.OnlineChallengeComplete).
    struct Result {
        int ranking = 0, score = 0;
        float time = 0.f;
        int finish_reason = 1; // the row has its own (the 1-Up graph gives 0); 1 = a normal completion
    };

    // The server's loading phase: the challenge's data, graph, locations and volumes (seconds: the game says Busy
    // meanwhile). False (and `error`) when the challenge cannot run here.
    bool load(const std::filesystem::path& db_big, const std::vector<std::filesystem::path>& dlc_bigs, const std::filesystem::path& content_dir, const std::string& challenge) {
        try {
            db_ = std::make_unique<sm::ChallengeDatabase>(db_big, dlc_bigs);
            const auto found = db_->challenge(challenge);
            if (!found) {
                error = "no challenge " + challenge + " in db.big";
                return false;
            }
            challenge_ = *found;
            index_ = sa::load_mission_spatial_index(content_dir, dlc_bigs);
            self_ = db_->data(challenge_);
            graph_ = db_->graph(challenge_);
            loaded_ = true;
            return true;
        } catch (const std::exception& e) {
            error = e.what();
            return false;
        }
    }
    bool loaded() const { return loaded_; }
    const std::string& loaded_challenge() const { return challenge_.name; }

    // The Challenge reset: the round starts. `names` by player index (the reset's table), `local` this game's index in
    // it, `seed` the reset's (the script's random numbers, alike on every game).
    bool begin(const std::vector<std::string>& names, int local, std::uint32_t seed) {
        if (!loaded_) {
            error = "the challenge is not loaded";
            return false;
        }
        try {
            if (names.size() < 1 || names.size() > net::MAX_PLAYERS || local < 0 || local >= static_cast<int>(names.size())) {
                error = "bad player table";
                return false;
            }
            seats_.clear();
            seats_.resize(names.size());
            for (std::size_t i = 0; i < names.size(); ++i) seats_[i].name = names[i];
            local_ = local;
            volumes_.clear();
            for (const char* f : {"SpotVolumes", "TurnBasedStartVolume", "ScoringBoundary", "ChallengeBoundary"})
                if (const auto v = self_->field(f)) {
                    if (v->kind == V::Kind::String && v->s != "0000000000000000") volumes_.insert(v->s);
                    for (const auto& i : v->items)
                        if (i.kind == V::Kind::String && i.s != "0000000000000000") volumes_.insert(i.s);
                }
            const auto off = self_->field("SpawnOffboard");
            spawn_on_board_ = !(off && off->truthy());
            // Turn-based: S.K.A.T.E. 4, Spot Battle 53 (and Own the Spot 9), Hall of Meat 31 / 33, 1-Up 32.
            turn_based_ = challenge_.type == 4 || challenge_.type == 9 || challenge_.type == 53 || challenge_.type == 31 || challenge_.type == 33 || challenge_.type == 32;
            random_.seed(seed);
            context_ = std::make_unique<sm::ChallengeContext>();
            context_->game_mode = 5; // Challenge.GameMode.OnlineChallenge
            context_->challenge_name = challenge_.name;
            context_->challenge_type = challenge_.type;
            runtime_ = std::make_unique<sm::ChallengeRuntime>(graph_, self_, challenge_.key);
            sm::register_challenge_natives(*runtime_, *this, *context_);
            drain();
            // As the Rust port runs a round (its challenge/system.rs flush, activity.rs start_main_challenge): the graph's
            // first state change waits in the queue for the first tick's flush; the game's own listeners hear a message
            // as the queue reaches it; effects and faded teleports follow the Skate 2 engine's tick rules.
            fades_.skate2_rules = true;
            tick_local_ = local_;
            runtime_->set_receiver([this](const std::string& message, const V& fields) { received(message, fields); });
            runtime_->start("initial", false);
            log.push_back("ONLINE_CHALLENGE started " + challenge_.name + " (graph " + challenge_.graph + ", type " + std::to_string(challenge_.type) + ") with " + std::to_string(seats_.size()) +
                          " players, local index " + std::to_string(local_) + ", seed " + std::to_string(seed) + (turn_based_ ? ", turn based" : ""));
            return true;
        } catch (const std::exception& e) {
            error = e.what();
            runtime_.reset();
            return false;
        }
    }

    bool running() const { return runtime_ != nullptr; }
    // The server's final results are in: the round's ticks stop (the script and HUD stay as they are until the lobby).
    void stop() { stopped_ = true; }
    sm::ChallengeContext& context() { return *context_; }
    sm::ChallengeRuntime& runtime() { return *runtime_; }
    const sm::ChallengeDatabase::Challenge& challenge() const { return challenge_; }
    bool pinned() const { return pinned_; }
    float effect_fade() const { return fades_.effect_amount(); }
    float loading_fade() const { return fades_.loading_alpha(); }
    bool finished() const { return context_ && context_->challenge_completed; }
    int local() const { return local_; }
    std::uint32_t processed() const { return processed_; }
    // How many simulation ticks the round has waited at its next tick for another player's facts.
    int waiting_ticks() const { return waiting_; }
    const std::string& player_name_of(int index) const { return seats_[static_cast<std::size_t>(index)].name; }

    std::vector<OutFacts> take_outgoing() { return std::exchange(outgoing_, {}); }
    // Once per sync point the script reached (Online.OnlineChallengeRoundSyncPoint): its round, for the server. The round
    // waits there until the server says every game arrived (sync_released).
    std::optional<std::uint32_t> take_sync_point() {
        if (!sync_round_ || sync_told_) return std::nullopt;
        sync_told_ = true;
        return sync_round_;
    }
    // The server released a sync point: every game counts its ticks from the same new base (the Rust port's
    // base = sync points so far << 20) and the script hears onlinesynccomplete.
    void sync_released(std::uint32_t round) { released_.insert(round); } // taken up by the next simulation tick
    // Once: the local script's result (send Complete, and Results when every player completed).
    std::optional<Result> take_result() { return std::exchange(result_, std::nullopt); }

    // Another player's facts of one tick, in arrival order (the coder's state is the sender's whole round).
    void remote_facts(int index, std::uint32_t tick, std::uint32_t stint, const net::FactsNotes& notes, net::ByteSpan data) {
        if (index < 0 || index >= static_cast<int>(seats_.size()) || index == local_) return;
        Seat& seat = seats_[static_cast<std::size_t>(index)];
        auto frame = seat.coder.decode(data, index);
        if (!frame) {
            if (!seat.decode_failed) log.push_back("ONLINE_CHALLENGE facts of player " + std::to_string(index + 1) + " do not decode (tick " + std::to_string(tick) + "): its coder is out of step");
            seat.decode_failed = true;
            return;
        }
        if (notes.syncing) seat.syncing = std::make_pair(stint, tick);
        seat.frames[{stint, tick}] = Facts{std::move(*frame), notes};
        while (seat.frames.size() > 1800) seat.frames.erase(std::prev(seat.frames.end())); // the furthest ahead goes first
    }

    // A player left the challenge (or the game): it is disconnected at the first tick its facts are missing, or, when
    // it is not pacing, at the tick a pacing player's notes name it.
    void player_left(int index) {
        if (index < 0 || index >= static_cast<int>(seats_.size()) || index == local_) return;
        seats_[static_cast<std::size_t>(index)].left = true;
        pending_left_.push_back(static_cast<std::uint8_t>(index));
    }

    // One simulation tick of the local game: its skater's facts go out while it paces, and the round runs every tick
    // whose facts are in (at most four, catching up).
    void sim_tick(const party_play::Tick& t) {
        if (!runtime_ || stopped_) return;
        net::MissionFrame own = local_frame(t);
        if (sync_round_) { // at a sync point: no facts, no ticks, until the server releases it
            resume_sync();
            if (sync_round_) return;
        }
        if (paces(local_)) {
            own.is_teleport_finished = std::exchange(teleport_done_, false);
            const net::MissionFrame shared = scope_.shared(own);
            produce(shared);
            // HOST: a game that fell behind the others (a hitch, a slower clock) would hold every later tick back by that
            // much for the rest of the round, so it catches up: while every other pacing player's facts are well past its
            // own, its skater stands for one more tick (the same facts without their events).
            for (int extra = 0; extra < 3 && behind(); ++extra) produce(net::standing_frame(shared));
        }
        int ran = 0;
        while (ran < 4 && !sync_round_ && next_tick()) ++ran;
        waiting_ = ran ? 0 : waiting_ + 1;
        if (waiting_ == 240) log.push_back("ONLINE_CHALLENGE waiting at tick " + std::to_string(processed_) + " for another player's facts");
    }

    // ---- sm::ChallengeGame
    int player_count() const override { return static_cast<int>(seats_.size()); }
    std::string player_name(int id) const override { return id >= 0 && id < player_count() ? seats_[static_cast<std::size_t>(id)].name : std::string(); }
    int input_player() const override { return local_; }
    // Online.SwitchCamera: the skater manager's local index (the view stays on this game's own skater: HOST). As the
    // Rust port has it (challenge/players.rs switch_camera, world.local_player): Online.GetLocalPlayerID answers that
    // index for the rest of the tick, and this game's own again from the next one.
    void set_input_player(int id) override { camera_player_ = tick_local_ = id; }
    void set_active_player(int) override {}
    bool online() const override { return true; }
    int local_player() const override { return tick_local_; }
    bool player_disconnected(int id) const override { return id >= 0 && id < player_count() && seats_[static_cast<std::size_t>(id)].disconnected; }
    // Entity.DoesSkaterExist: a player with facts this tick (a disconnected one has none).
    bool skater_exists(int id) const override { return id >= 0 && id < player_count() && !seats_[static_cast<std::size_t>(id)].disconnected; }
    // HUD2.CreateGroup: hudloaded { GroupHash } on the next tick, before its flush (the Rust port's update_frontend); a
    // group that exists already, or one without components, reports nothing.
    void hud_group_created(sm::ChallengeRuntime&, const std::string&, double hash, std::size_t components, bool existed) override {
        if (!existed && components != 0) hud_loaded_.push_back(hash);
    }
    void online_round_sync_point(sm::ChallengeRuntime&, int round) override {
        if (sync_round_) return;
        sync_round_ = static_cast<std::uint32_t>(std::max(0, round));
        sync_told_ = false;
        log.push_back("ONLINE_CHALLENGE sync point " + std::to_string(round) + " at tick " + std::to_string(processed_));
    }
    int min_players_for_voting() const override { return 99; } // HOST: the voting HUD is not ported, so no round waits for votes
    // Online.OnlineChallengeComplete: (ranking, score, time, ...) or a table of rows { player, rank, score, time, ... } of
    // which this game reports its own.
    void online_challenge_complete(sm::ChallengeRuntime&, std::span<const V> a) override {
        Result r;
        const auto number = [](const V& v) { return v.kind == V::Kind::Number ? v.n : 0.0; };
        if (!a.empty() && a[0].kind == V::Kind::Table) {
            // The first row whose player is the local index (as the Rust port: world.local_player, which a
            // SwitchCamera earlier in the tick has changed).
            for (const auto& row : a[0].items)
                if (row.items.size() >= 4 && static_cast<int>(number(row.items[0])) == tick_local_) {
                    r.ranking = static_cast<int>(number(row.items[1]));
                    r.score = static_cast<int>(number(row.items[2]));
                    r.time = static_cast<float>(number(row.items[3]));
                    if (row.items.size() >= 7 && row.items[6].kind == V::Kind::Number) r.finish_reason = std::max(0, static_cast<int>(row.items[6].n));
                    break;
                }
        } else {
            if (a.size() > 0) r.ranking = static_cast<int>(number(a[0]));
            if (a.size() > 1) r.score = static_cast<int>(number(a[1]));
            if (a.size() > 2) r.time = static_cast<float>(number(a[2]));
        }
        if (!completed_) result_ = r;
        completed_ = true;
        log.push_back("ONLINE_CHALLENGE complete: ranking " + std::to_string(r.ranking) + ", score " + std::to_string(r.score));
    }
    // AI.RepositionAI: the player is teleporting from now (it paces until its facts say the teleport finished) and, moved
    // with the camera, is the turn player. Only the local player's skater moves here; every other game moves its own.
    void teleport_player(sm::ChallengeRuntime& rt, int id, const std::string& locator, int pos, bool, double seconds, bool set_local) override {
        if (id < 0 || id >= player_count()) return;
        const auto it = index_.locations.find(locator);
        if (it == index_.locations.end()) {
            log.push_back("ONLINE_CHALLENGE teleport: no location " + locator + " (player " + std::to_string(id + 1) + ")");
            return;
        }
        Matrix m{};
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) m[static_cast<std::size_t>(4 * r + c)] = it->second.rows[r][c];
        // The pacing state changes with the call, as the Rust port's AI.RepositionAI (challenge/natives.rs there) sets
        // online.teleporting and online.turn_player: before any fade the teleport waits behind.
        Seat& called = seats_[static_cast<std::size_t>(id)];
        const auto entry = rt.state_entries();
        // As Party Play (INFERRED there): a player teleported again to the same locator in the same state entry is
        // already there, so nothing new is reported for it.
        const bool moved = called.teleport_entry != entry || called.teleport_locator != locator;
        called.teleport_entry = entry;
        called.teleport_locator = locator;
        if (set_local) turn_ = id;
        if (moved) called.teleporting = true;
        const auto move = [this, id, locator, m, moved, pos, set_local]() {
            Seat& p = seats_[static_cast<std::size_t>(id)];
            p.inside.clear();
            if (set_local) tick_local_ = id; // SetLocalIndex with the teleport (at once, or as the fade out ends)
            if (!moved || id != local_) return;
            Matrix spot = m; // GetSpawnLocation(location, posID): players sharing a locator stand 1.2 m apart (HOST)
            for (int k = 0; k < 3; ++k) spot[static_cast<std::size_t>(12 + k)] += spot[static_cast<std::size_t>(k)] * 1.2f * static_cast<float>(pos);
            if (teleport) teleport(spot, spawn_on_board_);
            teleport_done_ = true; // this game's next facts say so (PhysOut: skaterteleportcomplete the frame after)
            log.push_back("ONLINE_CHALLENGE local skater to " + locator);
        };
        fades_.teleport(seconds, move, [&rt](const std::string& message, V fields) { rt.post(message, std::move(fields)); });
    }
    void start_effect(sm::ChallengeRuntime& rt, int effect, double seconds) override {
        fades_.start_effect(effect, seconds, [&rt](const std::string& message, V fields) { rt.post(message, std::move(fields)); });
    }
    void reset_effect(sm::ChallengeRuntime& rt, int effect) override {
        fades_.reset_effect(effect, [&rt](const std::string& message, V fields) { rt.post(message, std::move(fields)); });
    }
    void loading_screen(bool open, bool instant) override { fades_.loading_screen(open, instant); }
    bool teleport_fade_in_progress() const override { return fades_.transition(); }
    // The scripts pin and unpin vars.LocalPlayerID: each game its own skater.
    void pin_player(int id, bool pin) override {
        if (id != local_ || pinned_ == pin) return;
        pinned_ = pin;
        log.push_back(std::string("ONLINE_CHALLENGE local skater ") + (pin ? "pinned" : "unpinned"));
    }
    // Presentations (cChallengePresentationDirector, as the Rust port's challenge/presentation.rs runs a group in an
    // online round): the group's events in order, inside the call; an event that waits (a fade, a timer, a faded
    // teleport) goes on when its message is delivered (received()); then presentationeventgroupfinished, in the same
    // flush when nothing waited. Scenes are not played here (HOST), so a scene event is dropped as that port drops a
    // scene it does not have (it does so for the 1-Ups' intro), and the round goes on at the same tick on every game.
    void presentation_add_event(int group, const V& event) override {
        const V* type = event.get("Type");
        if (type && static_cast<int>(type->n) == 5) return; // NIS
        presentations_[group].push_back(event);
    }
    void play_presentation(sm::ChallengeRuntime&, int group) override {
        if (presenting_ >= 0) {
            if (presentation_queue_.size() < 8) presentation_queue_.push_back(group);
            return;
        }
        presenting_ = group;
        presentation_at_ = 0;
        presentation_next();
    }
    // NIS.EnterNISUsingDefinition: no scene is played, so its end is reported at once (nischallengenotify 1), as the
    // Rust port does for an empty scene or one it does not have.
    void enter_nis(sm::ChallengeRuntime& rt, const V&) override {
        V f = V::table();
        f.set("NotificationID", V::number(1));
        rt.post("nischallengenotify", f);
    }
    // HighlightReel.PlayHighlightReel: online nothing plays; highlightreelcomplete in the same flush (players.rs there).
    void play_highlights(sm::ChallengeRuntime& rt, int) override { rt.post("highlightreelcomplete", V::table()); }
    int hom_score(int id) const override { return seat(id) ? seat(id)->hom : 0; }
    int completed_air_180s(int id) const override { return seat(id) ? seat(id)->spins : 0; }
    double completed_sequence_score(int id) const override { return seat(id) ? seat(id)->sequence : 0.0; }
    bool in_air_with_valid_launch(int id) const override {
        const Seat* s = seat(id);
        return s && s->in_air && s->air_first >= 0 && (trick_type(s->air_first) == 1 || trick_type(s->air_first) == 2);
    }
    int trick_type(int id) const override {
        const auto* s = scorable ? scorable(id) : nullptr;
        return s ? static_cast<int>(s->type) : 0;
    }
    std::string trick_name(int id) const override { return trick_label ? trick_label(id) : std::to_string(id); }
    int trick_index(int id) const override { return id; }
    std::optional<std::pair<int, bool>> last_trick(int id) const override { return seat(id) ? seat(id)->last_trick : std::nullopt; }
    double random(double lo, double hi) override { return random_.range(static_cast<float>(lo), static_cast<float>(hi)); }
    void session_marker(bool) override {}
    void reset_dmos() override {}

private:
    struct Facts {
        net::MissionFrame frame;
        net::FactsNotes notes;
    };
    struct Seat {
        std::string name;
        bool disconnected = false, left = false, teleporting = false, decode_failed = false;
        std::uint32_t stint = 0;
        net::FactsCoder coder; // this player's facts as they arrive
        std::map<std::pair<std::uint32_t, std::uint32_t>, Facts> frames; // by (stint, tick)
        std::optional<net::MissionFrame> standing;
        std::optional<std::pair<std::uint32_t, std::uint32_t>> syncing;
        std::set<std::string> inside; // the challenge volumes the player is in
        std::uint64_t teleport_entry = ~0ull;
        std::string teleport_locator;
        // What the natives read of the player.
        int hom = 0, spins = 0, air_first = -1, bones = -1;
        double sequence = 0.0;
        bool in_air = false, almost_over = false;
        std::optional<std::pair<int, bool>> last_trick;
    };

    const Seat* seat(int id) const { return id >= 0 && id < player_count() ? &seats_[static_cast<std::size_t>(id)] : nullptr; }
    void resume_sync() {
        if (!sync_round_ || !released_.contains(*sync_round_)) return;
        released_.erase(*sync_round_);
        const std::uint32_t round = *sync_round_;
        sync_round_.reset();
        ++syncs_;
        const std::uint32_t base = syncs_ << 20;
        processed_ = produced_ = base;
        local_frames_.clear();
        local_notes_.clear();
        for (auto& s : seats_) {
            std::erase_if(s.frames, [&](const auto& entry) { return entry.first.second < base; });
            s.syncing.reset();
        }
        runtime_->post("onlinesynccomplete", V::table());
        log.push_back("ONLINE_CHALLENGE sync point " + std::to_string(round) + " released: ticks from " + std::to_string(base));
    }
    bool paces(int index) const { return ((contributors_ >> index) & 1) != 0; }
    sm::ChallengeFades::Post poster() {
        return [this](const std::string& message, V fields) { runtime_->post(message, std::move(fields)); };
    }
    // The presentation director: the group's next events, until one waits or the group is through.
    void presentation_next() {
        while (presenting_ >= 0) {
            const auto& events = presentations_[presenting_];
            if (presentation_at_ >= events.size()) {
                V f = V::table();
                f.set("ChallengePresentationGroup", V::handle((1ull << 24) | static_cast<std::uint64_t>(presenting_)));
                runtime_->post("presentationeventgroupfinished", f);
                presenting_ = -1;
                presentation_wait_ = Wait::none;
                if (presentation_queue_.empty()) return;
                presenting_ = presentation_queue_.front();
                presentation_queue_.pop_front();
                presentation_at_ = 0;
                continue;
            }
            const V& event = events[presentation_at_++];
            const V* type = event.get("Type");
            const V* first = event.get("Param1");
            const double value = first && !first->s.empty() ? std::atof(first->s.c_str()) : 0.0;
            presentation_wait_ = Wait::none;
            switch (type ? static_cast<int>(type->n) : -1) {
            case 0: // FADE_IN
            case 1: // FADE_OUT
                presentation_wait_ = Wait::effect;
                presentation_value_ = static_cast<int>(type->n) == 0 ? 1 : 2;
                fades_.start_effect(presentation_value_, value, poster());
                return;
            case 2: // SPEECH: no speech plays here; its 10 s watchdog ends the wait (unless a game that plays it reports its end)
                presentation_wait_ = Wait::timer;
                presentation_value_ = runtime_->add_timer(10.0);
                return;
            case 4: // WAIT
                presentation_wait_ = Wait::timer;
                presentation_value_ = runtime_->add_timer(value);
                return;
            case 6: pin_player(local_, true); break;  // PIN_LOCAL_PLAYER
            case 7: pin_player(local_, false); break; // UNPIN_LOCAL_PLAYER
            case 8: // TELEPORT_LOCAL_PLAYER: the local skater to the location, behind a 0.5 s transition
                presentation_wait_ = Wait::teleport;
                teleport_player(*runtime_, local_, first ? first->s : std::string(), 0, false, 0.5, false);
                if (!fades_.transition()) { // no such location: nothing to wait for
                    presentation_wait_ = Wait::none;
                    break;
                }
                return;
            default: break; // HUD / map / marker side effects, a replay (skipped online): the next event at once
            }
        }
    }
    // The game's own listeners, as the queue reaches each message and before the graph's handlers hear it (the Rust
    // port's flush: teleport::receive, presentation::receive, objectives::receive, then the Lua graphs).
    void received(const std::string& message, const V& fields) {
        const auto number = [&fields](const char* name) {
            const V* v = fields.get(name);
            return v && v->kind == V::Kind::Number ? static_cast<int>(v->n) : -1;
        };
        if (message == "effectfinished") {
            const int effect = number("Effect");
            fades_.received(effect, poster()); // the teleport manager: the queued moves, the fade in, teleporttransitionfinished
            if (presentation_wait_ == Wait::effect && effect == presentation_value_) presentation_next();
        } else if (message == "timerexpired") {
            if (presentation_wait_ == Wait::timer && number("TimerID") == presentation_value_) presentation_next();
        } else if (message == "teleporttransitionfinished") {
            if (presentation_wait_ == Wait::teleport) presentation_next();
        } else if (message == "speechended") {
            if (presentation_wait_ == Wait::timer && presenting_ >= 0) {
                runtime_->remove_timer(presentation_value_);
                presentation_next();
            }
        } else if (message == "sequencecomplete") {
            // The objectives manager: a line that was landed completes the player's enabled objective groups (1-Up's
            // 1up_sequence_anywhere: predicate `return true`); objectivecomplete goes to the queue's tail.
            const V* wiped = fields.get("Wipedout");
            if (wiped && wiped->truthy()) return;
            const int player = number("PlayerID");
            for (const auto& [id, group] : context_->objective_groups) {
                if (group.player != player || !group.enabled) continue;
                V o = V::table();
                o.set("ObjectiveGroup", V::number(id));
                o.set("ObjectiveIndex", V::number(0));
                o.set("PlayerID", V::number(player));
                runtime_->post("objectivecomplete", o);
            }
        }
    }
    // A scene's or speech line's end as another game announced it (FactsNotes.presented, the Rust port's presentation
    // leader): each once, in its kind's order. This game plays no scenes and announces none.
    void deliver_presented(const net::Presented& event) {
        if (event.speech) {
            std::uint32_t& delivered = speech_delivered_[{event.character, event.id}];
            if (event.seq <= delivered) return;
            delivered = event.seq;
            V f = V::table();
            f.set("id", V::number(event.id));
            runtime_->post("speechended", f);
            return;
        }
        if (event.seq <= nis_delivered_) return;
        nis_delivered_ = event.seq;
        V f = V::table();
        f.set("NotificationID", V::number(event.notification));
        runtime_->post("nischallengenotify", f);
        if (event.notification == 1) runtime_->post("niscomplete", V::table());
    }
    // The local player's facts of its next tick: to the server and into this game's own round.
    void produce(const net::MissionFrame& shared) {
        OutFacts out;
        out.tick = produced_;
        out.stint = seats_[static_cast<std::size_t>(local_)].stint;
        for (const std::uint8_t left : pending_left_)
            if (!paces(left) && !seats_[left].disconnected) out.notes.left.push_back(left);
        out.data = local_coder_.encode(shared);
        local_notes_[produced_] = out.notes;
        outgoing_.push_back(std::move(out));
        local_frames_[produced_] = shared;
        ++produced_;
    }
    // Whether every other pacing player's facts run eight ticks or more past this game's own.
    bool behind() const {
        bool any = false;
        for (int i = 0; i < player_count(); ++i) {
            const Seat& s = seats_[static_cast<std::size_t>(i)];
            if (i == local_ || !paces(i) || s.disconnected || s.left) continue;
            if (s.frames.empty() || s.frames.rbegin()->first.first != s.stint || s.frames.rbegin()->first.second < produced_ + 8) return false;
            any = true;
        }
        return any;
    }
    void drain() { // the script's lines, stamped with the round's tick (to compare two games' runs)
        for (auto& l : runtime_->take_log()) log.push_back("ONLINE_CHALLENGE @" + std::to_string(processed_) + " " + l);
    }
    void post_now(const char* message, std::vector<std::pair<std::string, V>> fields) {
        V m = V::table();
        for (auto& [k, v] : fields) m.set(k, v);
        runtime_->post(message, m);
    }

    // The local skater's mission frame of this tick, from the ScoreModule's events (as Party Play's Host::gameplay reads them).
    net::MissionFrame local_frame(const party_play::Tick& t) {
        net::MissionFrame f;
        f.player = local_;
        f.local = true;
        f.position = f.tester_base = t.position;
        f.tester_top = {t.position[0], t.position[1] + 1.7f, t.position[2]};
        f.tester_centre_of_mass = {t.position[0], t.position[1] + 0.9f, t.position[2]};
        f.tester_valid = t.valid;
        f.is_regular_stance = true;
        f.is_in_state_air = f.skateboard_airborne = t.in_air;
        f.is_in_state_ground = !t.in_air && !t.wiping_out;
        f.wiping_out = f.hom_bail_in_progress = t.wiping_out;
        if (t.events)
            for (const auto& e : *t.events) {
                using skate3::scoring::EventType;
                if (e.type == EventType::sequence_began) f.sequence_begun = true;
                // The tricks that ended this tick (cMsgTrickComplete's facts, at most four a tick as the Rust port sends).
                // This is where a game's physics shows on the wire: the protocol has no physics field, but a trick is
                // named by its attrib key, and this game's are Skate 3's (the Rust port's own Skate 3 physics mode sends
                // StringHash64 of the Skate 3 trick's identifier: physics/.../scoring/skate3_catalog.rs lookup). INFERRED:
                // the ScoreModule's trick name is that identifier; the trick index is the scorable id.
                if (e.type == EventType::trick_begun) own_switched_[e.id] = e.switched;
                if (e.type == EventType::trick_ended && f.tricks_ended.size() < 4) {
                    net::EndedTrick trick;
                    trick.is_valid = true;
                    trick.was_a_tap_trick = e.tap;
                    trick.trick_index = static_cast<std::uint32_t>(std::max(0, static_cast<int>(e.id)));
                    trick.trick_type = trick_type(static_cast<int>(e.id));
                    trick.score = e.value;
                    if (const auto found = own_switched_.find(e.id); found != own_switched_.end()) trick.started_switched = found->second;
                    trick.trick_attrib_key = sa::attrib_hash64(e.name);
                    f.tricks_ended.push_back(trick);
                    ++tricks_reported_;
                }
                if (e.type == EventType::trick_begun && own_air_first_ < 0 && t.in_air && !e.tap) own_air_first_ = e.id;
                if (e.type == EventType::air_rewarded || (e.type == EventType::bailed && own_air_first_ >= 0)) {
                    net::FinishedAir air;
                    air.landed_successfully = e.type == EventType::air_rewarded;
                    air.first_scorable_id = own_air_first_;
                    air.player_spin180_count = t.air_spin_180;
                    f.finished_air = air;
                    own_air_first_ = -1;
                }
            }
        if (!t.in_air && !t.wiping_out && own_air_first_ >= 0 && !t.events) own_air_first_ = -1;
        f.current_air_initial_scorable = own_air_first_;
        if (t.sequence_completed && t.sequence_points) {
            net::FinishedSequence sequence;
            sequence.score = static_cast<std::uint32_t>(std::max(0.f, *t.sequence_points));
            sequence.successfully = true;
            f.sequence_completed = sequence;
            f.finished_sequence_score = sequence.score;
            f.sequence_completed_successfully = true;
        }
        if (t.wiping_out && t.hom_bone_score) own_hom_ = *t.hom_bone_score;
        f.hom_score = own_hom_;
        f.just_wiped_out = t.wiping_out && !own_wiping_;
        f.hom_bail_completed = !t.wiping_out && own_wiping_;
        f.is_wipeout_teleport_pending = t.wiping_out && t.wipeout_over;
        f.time_until_wipeout_teleport = f.is_wipeout_teleport_pending ? 0.5f : 0.f;
        for (int k = 0; k < t.bones_broken && k < 25; ++k) f.hom_bail.bone_damage_levels[static_cast<std::size_t>(k)] = 2; // BreakPart
        f.is_offboard_and_not_hippy_jumping = t.went_off_board;
        f.is_onboard_or_hippy_jumping = !t.went_off_board;
        f.was_onboard_or_hippy_jumping = true;
        own_wiping_ = t.wiping_out;
        return f;
    }

    net::MissionFrame standing_of(int index) const {
        const Seat& s = seats_[static_cast<std::size_t>(index)];
        if (s.standing) return *s.standing;
        net::MissionFrame none;
        none.player = index;
        net::MissionFrame shared = scope_.shared(none);
        shared.local = false;
        return shared;
    }

    // The round's next tick, when the facts of every pacing player are in: false while it waits.
    bool next_tick() {
        const std::uint32_t tick = processed_;
        std::vector<net::MissionFrame> frames;
        std::vector<int> disconnects;
        std::vector<net::FactsNotes> notes;
        for (int i = 0; i < player_count(); ++i) {
            Seat& s = seats_[static_cast<std::size_t>(i)];
            if (s.disconnected) continue;
            if (!paces(i)) {
                frames.push_back(standing_of(i));
                continue;
            }
            if (i == local_) {
                const auto it = local_frames_.find(tick);
                if (it != local_frames_.end()) {
                    frames.push_back(it->second);
                    if (const auto n = local_notes_.find(tick); n != local_notes_.end()) notes.push_back(n->second);
                } else if (!local_frames_.empty() && local_frames_.rbegin()->first > tick) {
                    frames.push_back(standing_of(i));
                } else {
                    return false;
                }
                continue;
            }
            const auto it = s.frames.find({s.stint, tick});
            if (it != s.frames.end()) {
                frames.push_back(it->second.frame);
                notes.push_back(it->second.notes);
            } else if (s.left) {
                disconnects.push_back(i);
            } else if (s.syncing && s.syncing->first == s.stint && s.syncing->second <= tick) {
                frames.push_back(standing_of(i));
            } else if (const auto later_tick = s.frames.upper_bound({s.stint, tick}); later_tick != s.frames.end() && later_tick->first.first == s.stint) {
                frames.push_back(standing_of(i)); // it began this run after the tick: it stands through it
            } else {
                return false;
            }
        }
        // Players who left while not pacing, as the pacing players' notes name them.
        for (const auto& n : notes)
            for (const std::uint8_t left : n.left)
                if (left < seats_.size() && !seats_[left].disconnected && std::find(disconnects.begin(), disconnects.end(), int(left)) == disconnects.end()) disconnects.push_back(left);
        for (const int p : disconnects) {
            seats_[static_cast<std::size_t>(p)].disconnected = true;
            pending_left_.erase(std::remove(pending_left_.begin(), pending_left_.end(), static_cast<std::uint8_t>(p)), pending_left_.end());
            post_now("playerdisconnected", {{"PlayerIndex", V::number(p)}, {"PlayerID", V::number(p)}});
            log.push_back("ONLINE_CHALLENGE player " + std::to_string(p + 1) + " disconnected at tick " + std::to_string(tick));
        }
        std::erase_if(frames, [this](const net::MissionFrame& f) { return seats_[static_cast<std::size_t>(f.player)].disconnected; });
        for (const auto& f : frames) seats_[static_cast<std::size_t>(f.player)].standing = net::standing_frame(f);
        // The tick, in the order the Rust port queues it (its career_step and system.update): the players who left (above),
        // the scene and speech ends another game announced, each player's mission messages in index order, the timers,
        // the effects, the trigger volumes, the HUD groups loaded since the last tick; then one flush delivers it all.
        tick_local_ = local_;
        for (const auto& n : notes)
            for (const auto& event : n.presented) deliver_presented(event);
        for (const auto& f : frames) messages(f);
        runtime_->advance_timers();
        fades_.update(poster());
        if (runtime_->state() != volume_state_) { // as Party Play: a state change resets the players' volume state
            volume_state_ = runtime_->state();
            for (auto& s : seats_) s.inside.clear();
        }
        for (const auto& f : frames) triggers(f);
        for (const double hash : std::exchange(hud_loaded_, {})) {
            V m = V::table();
            m.set("GroupHash", V::number(hash));
            runtime_->post("hudloaded", m);
        }
        runtime_->pump();
        drain();
        ++processed_;
        local_frames_.erase(local_frames_.begin(), local_frames_.upper_bound(tick));
        local_notes_.erase(local_notes_.begin(), local_notes_.upper_bound(tick));
        for (auto& s : seats_) std::erase_if(s.frames, [&](const auto& entry) { return entry.first.first < s.stint || (entry.first.first == s.stint && entry.first.second <= tick); });
        set_contributors();
        if (finished() && !finished_reported_) {
            finished_reported_ = true;
            log.push_back("ONLINE_CHALLENGE script finished at tick " + std::to_string(tick) + " (winner " + std::to_string(context_->winner) + "); " + std::to_string(tricks_reported_) +
                          " tricks of this game reported with their Skate 3 trick keys");
        }
        return true;
    }

    // After a tick: who paces the next one. A player who begins to pace again starts a new stint; the local one produces
    // from the tick the others wait at.
    void set_contributors() {
        const bool turn = turn_based_ && turn_ >= 0 && turn_ < player_count() && !seats_[static_cast<std::size_t>(turn_)].disconnected;
        std::uint8_t next = 0;
        for (int i = 0; i < player_count(); ++i) {
            const Seat& s = seats_[static_cast<std::size_t>(i)];
            if (!s.disconnected && (!turn || i == turn_ || s.teleporting)) next |= static_cast<std::uint8_t>(1u << i);
        }
        for (int i = 0; i < player_count(); ++i)
            if (((next >> i) & 1) && !((contributors_ >> i) & 1)) {
                ++seats_[static_cast<std::size_t>(i)].stint;
                if (i == local_) {
                    produced_ = processed_;
                    local_frames_.clear();
                    local_notes_.clear();
                }
            }
        if (next != contributors_) log.push_back("ONLINE_CHALLENGE pacing players " + std::to_string(int(next)) + " from tick " + std::to_string(processed_) + " (turn player " + std::to_string(turn_ + 1) + ")");
        contributors_ = next;
    }

    bool inside(const sa::ArenaTriggerVolume& v, const std::array<float, 3>& p) const {
        const std::array<float, 3> d{p[0] - v.rows[3][0], p[1] - v.rows[3][1], p[2] - v.rows[3][2]};
        for (int k = 0; k < 3; ++k) {
            const auto& a = v.rows[k];
            const float len = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
            if (len <= 0.f) return false;
            if (std::fabs((d[0] * a[0] + d[1] * a[1] + d[2] * a[2]) / len) > v.half_extent[static_cast<std::size_t>(k)] + v.fatness) return false;
        }
        return true;
    }
    // cTriggerVolumeManager: the player's enter / exit of the challenge's volumes (the tester's base point).
    void triggers(const net::MissionFrame& f) {
        if (!f.tester_valid) return;
        Seat& s = seats_[static_cast<std::size_t>(f.player)];
        for (const auto& vid : volumes_) {
            const auto it = index_.volumes.find(std::stoull(vid, nullptr, 16));
            if (it == index_.volumes.end()) continue;
            const bool now = inside(it->second, f.tester_base), was = s.inside.contains(vid);
            if (now == was) continue;
            if (now) s.inside.insert(vid);
            else s.inside.erase(vid);
            post_now(now ? "triggerentercollision" : "triggerexitcollision", {{"VolumeID", V::string(vid)}, {"PlayerID", V::number(f.player)}});
        }
    }
    // PhysOutModule_MissionSystem::GenerateScoringMessages on the player's frame (Party Play's mapping, per player).
    void messages(const net::MissionFrame& f) {
        const int id = f.player;
        const V pid = V::number(id);
        Seat& s = seats_[static_cast<std::size_t>(id)];
        s.in_air = f.is_in_state_air;
        s.air_first = f.current_air_initial_scorable;
        if (f.is_teleport_finished) s.teleporting = false; // before the tick's update, whatever the message's place below
        if (f.finished_air) {
            s.spins = std::abs(f.finished_air->player_spin180_count);
            if (f.finished_air->landed_successfully) s.last_trick = std::make_pair(f.finished_air->first_scorable_id, true);
            post_now("aircompleted", {{"PlayerID", pid}, {"FirstScorableId", V::number(f.finished_air->first_scorable_id)}, {"Wipedout", V::number(f.finished_air->landed_successfully ? 0 : 1)}});
        }
        if (f.sequence_begun) post_now("sequencebegin", {{"PlayerID", pid}});
        if (f.sequence_completed && f.sequence_completed->successfully) {
            // Trick.GetCompletedSequenceScore reads the frame's finished sequence score; the objectives hear the message
            // as the queue delivers it (received()).
            s.sequence = static_cast<double>(f.finished_sequence_score ? f.finished_sequence_score : f.sequence_completed->score);
            log.push_back("ONLINE_CHALLENGE player " + std::to_string(id + 1) + " line " + std::to_string(f.sequence_completed->score));
            post_now("sequencecomplete", {{"PlayerID", pid}, {"SequenceScore", V::number(static_cast<double>(f.sequence_completed->score))}, {"Wipedout", V::boolean(false)}});
        }
        s.hom = static_cast<int>(f.hom_score);
        if (f.is_wipeout_teleport_pending && !s.almost_over) post_now("wipeoutalmostover", {{"PlayerID", pid}, {"TimeToTeleport", V::number(f.time_until_wipeout_teleport)}});
        s.almost_over = f.is_wipeout_teleport_pending;
        if (f.hom_bail_completed) post_now("wipeoutover", {{"PlayerID", pid}});
        if (f.just_wiped_out) post_now("wipeout", {{"PlayerID", pid}, {"IsAPhysicsTeleport", V::boolean(f.physics_requested_teleport)}});
        int bones = 0;
        for (const std::int32_t level : f.hom_bail.bone_damage_levels) bones += level >= 2 ? 1 : 0;
        if (bones > s.bones && s.bones >= 0 && f.wiping_out) post_now("bonesbroken", {{"PlayerID", pid}});
        s.bones = bones;
        if (f.is_offboard_and_not_hippy_jumping && !f.was_offboard_and_not_hippy_jumping) post_now("skateroffboard", {{"PlayerID", pid}});
        if (f.is_teleport_finished) post_now("skaterteleportcomplete", {{"PlayerID", pid}});
    }

    std::unique_ptr<sm::ChallengeDatabase> db_;
    sm::ChallengeDatabase::Challenge challenge_;
    sm::ChallengeGraphCode graph_;
    bool loaded_ = false;
    std::shared_ptr<const sm::ChallengeDataProvider> self_;
    sa::MissionSpatialIndex index_;
    std::unique_ptr<sm::ChallengeContext> context_;
    std::unique_ptr<sm::ChallengeRuntime> runtime_;
    std::vector<Seat> seats_;
    int local_ = 0, turn_ = -1, camera_player_ = 0;
    int tick_local_ = 0;             // Online.GetLocalPlayerID this tick (see set_input_player)
    std::vector<double> hud_loaded_; // the HUD groups created since the last tick's flush: their hudloaded hashes
    // The presentation director.
    enum class Wait { none, effect, timer, teleport };
    std::map<int, std::vector<V>> presentations_; // each group's events (scene events are not kept)
    std::deque<int> presentation_queue_;
    int presenting_ = -1, presentation_value_ = 0;
    std::size_t presentation_at_ = 0;
    Wait presentation_wait_ = Wait::none;
    // The scene and speech ends other games announced, by kind.
    std::uint32_t nis_delivered_ = 0;
    std::map<std::pair<std::int32_t, std::int32_t>, std::uint32_t> speech_delivered_;
    bool turn_based_ = false, spawn_on_board_ = true, pinned_ = false, teleport_done_ = false, completed_ = false, finished_reported_ = false;
    std::uint8_t contributors_ = 0xff;
    std::uint32_t processed_ = 0, produced_ = 0, syncs_ = 0;
    std::optional<std::uint32_t> sync_round_; // the sync point this game waits at
    bool sync_told_ = false;
    std::set<std::uint32_t> released_;
    int waiting_ = 0;
    bool stopped_ = false;
    net::FactsScope scope_; // everything: every group travels (as the Rust port's own-graph games)
    net::FactsCoder local_coder_;
    std::map<std::uint32_t, net::MissionFrame> local_frames_;
    std::map<std::uint32_t, net::FactsNotes> local_notes_;
    std::vector<std::uint8_t> pending_left_;
    std::vector<OutFacts> outgoing_;
    std::optional<Result> result_;
    std::set<std::string> volumes_;
    std::string volume_state_;
    sm::ChallengeFades fades_;
    RoundRandom random_;
    // The local skater's event state between ticks.
    int own_air_first_ = -1;
    std::uint32_t own_hom_ = 0;
    bool own_wiping_ = false;
    std::map<skate3::scoring::ScorableId, bool> own_switched_; // each trick's started-switched flag, from its trick_begun
    std::uint64_t tricks_reported_ = 0;
};

} // namespace online_challenge
#endif
