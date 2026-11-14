// SPDX-License-Identifier: GPL-3.0-only
// ==== Party Play ==== the deck viewer's side of TU3's Party Play rounds (research/PARTY_PLAY.md).
//
// TU3 runs a Party Play event as an ordinary challenge in game mode GM_PartyPlay: the challenge's own Lua stategraph (skate, 1up,
// spot_battle, hall_of_meat) drives the turns through natives (missions/challenge_natives). This host is the game those natives
// talk to: the players (PlayersBackEnd: "Player N" and the pro each picked), the skater on show (PartyPlayUI follows
// ChallengeManager.SetPlayer), teleports to the challenge's locators (cChallengeTeleportManager), the trigger volumes
// (cTriggerVolumeManager) and the gameplay messages the graphs wait for (aircompleted, sequencecomplete, wipeout ...), built from
// the port's ScoreModule events.
//
// HOST (labelled, not TU3): TU3 keeps one skater per player in the world; the port shows one skater and swaps it to the active
// player's pro in place (DebugViewer::replace_character, as Free Play's picker), remembering where each waiting player stands.
// Trigger volumes are tested at the deck position (TU3 uses the skater's collision). Fades, presentations (fly-throughs) and
// highlight reels are not drawn: they complete after their authored time / at once.
#pragma once
#if defined(SKATE3_HAS_MISSIONS)
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/fe_format.hpp"
#include "skate3/assets/park_world_data.hpp"
#include "skate3/assets/pause_submenus.hpp"
#include "skate3/io/long_path.hpp"
#include "skate3/missions/challenge_data.hpp"
#include "skate3/missions/challenge_natives.hpp"
#include "skate3/scoring.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <span>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace party_play {
namespace sm = skate3::missions;
namespace sa = skate3::assets;
using V = sm::ChallengeValue;
using Matrix = std::array<float, 16>; // rows: x axis, y axis, z axis, translation (location_teleport's layout)

// The setup screen's location lists, read from the game data at run time (db.big + DLC challenges, global_locators).
// RECOVERED: ChallengeAIManager's lists (0x82518E50): event 0 Spot Battle = challenge type 53, 1 S.K.A.T.E. = 4, 2 Hall of Meat =
// 33, 3 1-Up = 32 (0x82565B28); 0x82565CF8 skips ots_ind_01_ol (key BCD6C7518FC76F57), C9AC65847AD93360 and 1up_bbpk_01
// (EB6B03C256ACDD4B, the Black Box 1-Up, added only once the Black Box is unlocked). INFERRED: placed challenges (a World whose
// `world` row has a WorldStream; the templates have none) in collection order; the start is the challenge's Location locator in
// content/global_locators/**/<stream>/*.rx2 (0x00EB0009 records, the DLC packs' too), as world_district.cpp resolves a district
// start. A location whose locator is not found keeps an empty start (the travel then reports it).
inline std::array<std::vector<sa::PartyPlayScreen::Location>, 4> locations(const std::filesystem::path& big_dir) {
    std::array<std::vector<sa::PartyPlayScreen::Location>, 4> out;
    try {
        const auto lower = [](std::string s) { for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); return s; };
        std::vector<std::filesystem::path> packs;
        try { packs = sa::find_dlc_bigs(); } catch (const std::exception&) {}
        const sm::ChallengeDatabase db(big_dir / "db.big", packs);
        // every global locator by "<stream dir>/<name>" (lower case)
        std::map<std::string, std::array<float, 3>> located;
        const auto add = [&](const std::string& stream_dir, std::span<const std::uint8_t> bytes) {
            try {
                for (const auto& l : sa::parse_arena_locations(bytes))
                    located.emplace(lower(stream_dir) + "/" + lower(l.name), std::array<float, 3>{l.rows[3][0], l.rows[3][1], l.rows[3][2]});
            } catch (const std::exception&) {}
        };
        std::error_code ec;
        const auto root = big_dir.parent_path() / "content" / "global_locators";
        for (auto it = skate3::io::recursive_directory_iterator(root, ec); !ec && it != skate3::io::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file() || lower(it->path().extension().string()) != ".rx2") continue;
            skate3::io::ifstream in(it->path(), std::ios::binary);
            const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            add(it->path().parent_path().filename().string(), bytes);
        }
        for (const auto& pack_path : packs) {
            try {
                const sa::BigArchive pack(pack_path);
                for (const auto& e : pack.entries()) {
                    std::string path = lower(e.path);
                    std::replace(path.begin(), path.end(), '\\', '/');
                    const auto slash = path.rfind('/');
                    if (path.find("global_locators/") == std::string::npos || !path.ends_with(".rx2") || slash == std::string::npos) continue;
                    const auto dir = path.rfind('/', slash - 1);
                    add(path.substr(dir + 1, slash - dir - 1), pack.read(e));
                }
            } catch (const std::exception&) {}
        }
        const auto& attrib = db.attrib();
        const std::uint64_t world_class = sa::attrib_hash64("world"), stream_field = sa::attrib_hash64("WorldStream");
        constexpr std::array<int, 4> types{53, 4, 33, 32};
        std::size_t missing = 0;
        // The order (research/PARTY_PLAY.md section 7): the base game's challenges by ascending key, as the retail capture shows
        // (Wrong Hole 026C54A9930EC93B, Park This, Splitter, Kube Bowl, Sherwin Pool, Drainage Ditch, The Carvatron, Grinds of
        // Destiny, Drydocks Duel, The Wall, Twin Pools, The Ninth Dimension, Rock Blocks) with no DLC spot between them; then each
        // DLC pack's, by key. RECOVERED: 0x82565CF8 appends one challenge collection to its event's list and 0x82565E10 erases one
        // (a pack's add / remove). INFERRED: the base walk is in key order and the packs append in load order.
        auto challenges = db.challenges();
        const bool trace = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATE3_PARTY_TRACE") == 0 && e; std::free(e); return on; }();
        std::stable_sort(challenges.begin(), challenges.end(), [](const auto& a, const auto& b) { return a.source != b.source ? a.source < b.source : a.key < b.key; });
        for (const auto& c : challenges) {
            if (c.key == 0xBCD6C7518FC76F57ull || c.key == 0xC9AC65847AD93360ull || c.key == 0xEB6B03C256ACDD4Bull) continue;
            const auto event = std::find(types.begin(), types.end(), c.type);
            if (event == types.end()) continue;
            std::string stream;
            if (const auto* w = attrib.find_collection(world_class, c.world_key))
                if (const auto f = attrib.resolve_field(*w, stream_field); f && f->value && f->value->is_text()) stream = f->value->text();
            if (stream.empty()) continue; // a template
            std::string start;
            if (const auto it = located.find(lower(stream) + "/" + lower(c.start_locator)); it != located.end()) {
                char text[96];
                std::snprintf(text, sizeof text, "%.3f,%.3f,%.3f", it->second[0], it->second[1], it->second[2]);
                start = text;
            } else ++missing;
            out[static_cast<std::size_t>(event - types.begin())].push_back({c.name, c.title_id, stream, start});
            if (trace) std::printf("PARTY_PLAY location key %016llX source %d %s\n", static_cast<unsigned long long>(c.key), c.source, c.name.c_str());
        }
        std::printf("PARTY_PLAY locations from the game data: %zu Spot Battle, %zu S.K.A.T.E., %zu Hall of Meat, %zu 1-Up (%zu without a start, %zu global locators)\n",
                    out[0].size(), out[1].size(), out[2].size(), out[3].size(), missing, located.size());
    } catch (const std::exception& e) {
        std::printf("PARTY_PLAY no locations from the game data: %s\n", e.what());
    }
    return out;
}

// One 60 Hz game tick, as main.cpp's scoring block sees it.
struct Tick {
    std::array<float, 3> position{};                        // the skater on show (deck)
    bool valid = false;
    const std::vector<skate3::scoring::ScoreEvent>* events = nullptr; // this tick's ScoreModule events
    bool in_air = false, wiping_out = false, wipeout_over = false, went_off_board = false;
    bool sequence_completed = false;
    std::optional<float> sequence_points;
    int air_spin_180 = 0;                                   // the finished air's half turns (ScoreState::finished)
    // Hall of Meat: this bail's bone damage (stats_feed.hpp BailDamage = WipeoutScorer UpdateBones 82DAE9A8 / DamageBone 82DAE6F0).
    // Trick.GetHOMScore reads BailScoringOutData word 299 (PhysOut+60 +13532, ChallengeHOMManager::WipeoutOverMsg 825694D8) =
    // GetBoneScore 82DAD448 + the bonus sum 82DADA30 (moving / drop time graphs, rotation, body tweaks, entity hits; OutputBailData
    // 82DADC48). PROVISIONAL: only the bone score is ported, the bonus terms are 0.
    std::optional<std::uint32_t> hom_bone_score;
    int bones_broken = 0;                                   // bones at BreakPart or worse in this bail (a rise = a bone broke)
};

class Host final : public sm::ChallengeGame {
public:
    // ---- the viewer's side (main.cpp)
    std::function<bool(const Matrix&, bool on_board)> teleport;          // location_teleport: the skater on show
    std::function<void(int player, const std::string& recipe)> show_player; // swap the skater on show to that player's pro
    std::function<const skate3::scoring::ScorableInfo*(int)> scorable;  // the TU3 scorable table (score feed catalog)
    std::function<std::string(int)> trick_label;                         // a scorable's display name
    std::function<std::string(std::string_view)> localize;               // ID_ -> UTF-8
    std::vector<std::string> log;                                        // PARTY_PLAY lines for stdout
    bool trace_events = std::getenv("SKATE3_PARTY_TRACE") != nullptr;     // every ScoreModule event in the log

    struct Player { std::string name, recipe; Matrix at{}; bool placed = false; std::string locator; std::set<std::string> inside; std::uint64_t teleport_entry = ~0ull; std::string teleport_locator; };

    // Loads the challenge from db.big (+ packs) and the mission groups' locations / volumes; false (and `error`) when it cannot run.
    bool start(const std::filesystem::path& db_big, const std::vector<std::filesystem::path>& dlc_bigs, const std::filesystem::path& content_dir,
               const std::string& challenge, const std::vector<std::string>& recipes) {
        try {
            db_ = std::make_unique<sm::ChallengeDatabase>(db_big, dlc_bigs);
            const auto ch = db_->challenge(challenge);
            if (!ch) { error = "no challenge " + challenge + " in db.big"; return false; }
            challenge_ = *ch;
            index_ = sa::load_mission_spatial_index(content_dir, dlc_bigs);
            players_.clear();
            for (std::size_t i = 0; i < recipes.size() && i < 4; ++i) {
                Player p;
                p.recipe = recipes[i];
                // PlayersBackEnd::UpdatePlayerName 0x824FF158: ID_PARTY_PLAYER_PLAYER with the player's number.
                const auto pattern = localize ? localize("ID_PARTY_PLAYER_PLAYER") : std::string();
                p.name = pattern.empty() || pattern == "ID_PARTY_PLAYER_PLAYER" ? "Player " + std::to_string(i + 1) : sa::fe_format(pattern, {std::to_string(i + 1)});
                players_.push_back(std::move(p));
            }
            if (players_.size() < 2) { error = "Party Play needs 2-4 players"; return false; }
            self_ = db_->data(challenge_);
            for (const char* f : {"SpotVolumes", "TurnBasedStartVolume", "ScoringBoundary", "ChallengeBoundary"})
                if (const auto v = self_->field(f)) {
                    if (v->kind == V::Kind::String && v->s != "0000000000000000") volumes_.insert(v->s);
                    for (const auto& i : v->items) if (i.kind == V::Kind::String && i.s != "0000000000000000") volumes_.insert(i.s);
                }
            const auto off = self_->field("SpawnOffboard");
            spawn_on_board_ = !(off && off->truthy());
            restart();
            log.push_back("PARTY_PLAY started " + challenge + " (graph " + challenge_.graph + ", type " + std::to_string(challenge_.type) + ") with " +
                          std::to_string(players_.size()) + " players; " + std::to_string(index_.groups) + " mission groups, " +
                          std::to_string(volumes_.size()) + " challenge volumes");
            return true;
        } catch (const std::exception& e) {
            error = e.what();
            return false;
        }
    }
    // A new game of the same challenge (Rematch from the end screen when the graph has already finished).
    void restart() {
        context_ = std::make_unique<sm::ChallengeContext>();
        context_->game_mode = 2; // Challenge.GameMode.PartyPlay
        context_->challenge_name = challenge_.name;
        context_->challenge_type = challenge_.type;
        runtime_ = std::make_unique<sm::ChallengeRuntime>(db_->graph(challenge_), self_, challenge_.key);
        sm::register_challenge_natives(*runtime_, *this, *context_);
        for (auto& l : runtime_->take_log()) log.push_back("PARTY_PLAY " + l);
        delayed_.clear();
        fades_ = {};
        // INFERRED: the Party Play setup screen fades out to start the challenge (0x8260EB78 page 4) and the world stays black
        // until the graph's first Challenge.CloseLoadingScreen (spot_battle / hall_of_meat countdown, skate round_setup, 1up
        // setup_run); a rematch starts the same way.
        fades_.open_loading_screen_now();
        pinned_ = false;
        finished_reported_ = false;
        for (auto& p : players_) p.teleport_entry = ~0ull; // the new runtime counts its state entries from 0
        runtime_->start();
        drain();
    }
    std::string error;
    bool running() const { return runtime_ != nullptr; }
    const sm::ChallengeContext& context() const { return *context_; }
    sm::ChallengeContext& context() { return *context_; }
    sm::ChallengeRuntime& runtime() { return *runtime_; }
    const sm::ChallengeDatabase::Challenge& challenge() const { return challenge_; }
    const std::vector<Player>& players() const { return players_; }
    int shown() const { return shown_; }
    bool pinned() const { return pinned_; }
    // This frame's fades (sm::ChallengeFades): the challenge effect's black over the world and the FE loading fader's.
    float effect_fade() const { return fades_.effect_amount(); }
    float loading_fade() const { return fades_.loading_alpha(); }
    // The graph finished (CompleteChallenge / LeaveGame): the host shows the end of Party Play.
    bool finished() const { return context_ && context_->challenge_completed; }

    // A message from the HUD (the ready screen's A: hudcomplete; the end screen: hudcontinue / hudretry).
    void post(const std::string& message) { if (runtime_) { runtime_->post(message, V::table()); runtime_->pump(); drain(); } }

    void tick(const Tick& t) {
        if (!runtime_) return;
        ++frame_;
        position_ = t.position;
        position_valid_ = t.valid;
        // delayed completions (one sim frame later, as PhysOut / the effect manager report them)
        for (auto it = delayed_.begin(); it != delayed_.end();) {
            if (--it->frames <= 0) { runtime_->post(it->message, it->fields); it = delayed_.erase(it); }
            else ++it;
        }
        fades_.update([this](const std::string& message, V fields) { runtime_->post(message, std::move(fields)); });
        gameplay(t);
        runtime_->tick();
        drain();
        if (finished() && !finished_reported_) { finished_reported_ = true; log.push_back("PARTY_PLAY challenge complete (winner " + std::to_string(context_->winner) + ")"); }
    }

    // ---- sm::ChallengeGame
    int player_count() const override { return static_cast<int>(players_.size()); }
    std::string player_name(int id) const override { return id >= 0 && id < player_count() ? players_[static_cast<std::size_t>(id)].name : std::string(); }
    int input_player() const override { return input_; }
    // ChallengeManager / Online.SwitchCamera 0x82844960: the input player (GameInputManager vt+40), whose skater the pad drives and
    // the camera follows. INFERRED for the one-skater HOST: that player is shown too (1up switches turns with SwitchCamera only;
    // skate / spot_battle also call SetPlayer with the same id).
    void set_input_player(int id) override { input_ = id; set_active_player(id); }
    void set_active_player(int id) override {
        if (id < 0 || id >= player_count() || id == shown_) return;
        // The player who was on show stays where he is (TU3: his own skater keeps standing there).
        if (shown_ >= 0 && position_valid_) {
            auto& was = players_[static_cast<std::size_t>(shown_)];
            const auto& at = was.at;
            const float dx = at[12] - position_[0], dy = at[13] - position_[1], dz = at[14] - position_[2];
            if (!was.placed || dx * dx + dy * dy + dz * dz > 1.f) { was.at[12] = position_[0]; was.at[13] = position_[1]; was.at[14] = position_[2]; was.locator.clear(); was.placed = true; }
        }
        shown_ = id;
        auto& p = players_[static_cast<std::size_t>(id)];
        if (show_player) show_player(id, p.recipe);
        if (p.placed && teleport) {
            teleport(p.at, spawn_on_board_);
            position_ = {p.at[12], p.at[13], p.at[14]}; // the skater is there now (a later swap in this tick must not keep the old spot)
        }
        log.push_back("PARTY_PLAY active player " + std::to_string(id + 1) + " (" + p.recipe + ")");
    }
    void teleport_player(sm::ChallengeRuntime& rt, int id, const std::string& locator, int, bool, double seconds, bool set_local) override {
        if (id < 0 || id >= player_count()) return;
        const auto it = index_.locations.find(locator);
        if (it == index_.locations.end()) { log.push_back("PARTY_PLAY teleport: no location " + locator + " (player " + std::to_string(id + 1) + ")"); return; }
        Matrix m{};
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) m[static_cast<std::size_t>(4 * r + c)] = it->second.rows[r][c];
        const auto entry = rt.state_entries();
        const auto move = [this, id, locator, m, entry, set_local]() {
            auto& p = players_[static_cast<std::size_t>(id)];
            // PhysOutModule_MissionSystem::Update 0x82DF18B0: skaterteleportcomplete the next sim frame for a skater that was
            // teleported. INFERRED (HeadlessPartyGame::teleport_player, research/PARTY_PLAY.md): not for a player teleported again
            // to the same locator in the same graph state entry (spot_battle's countdown repeats its teleports on every one). No
            // position test: TU3 pins the active skater there (AI.PinAI), the port's skater settles / rolls a little, and a
            // distance test re-reported every repeat (the countdown never ended).
            const bool moved = p.teleport_entry != entry || p.teleport_locator != locator;
            p.teleport_entry = entry;
            p.teleport_locator = locator;
            p.at = m;
            p.placed = true;
            p.locator = locator;
            p.inside.clear();
            if (id == shown_ && teleport) {
                teleport(m, spawn_on_board_);
                position_ = {m[12], m[13], m[14]}; // the skater is there now (set_active_player keeps the old player's spot)
            }
            // TeleportPlayer's last argument: this player becomes the local one (SetLocalIndex + SetPlayer), swapped in here
            if (set_local) { input_ = id; set_active_player(id); }
            if (moved) { V f = V::table(); f.set("PlayerID", V::number(id)); later("skaterteleportcomplete", f, 1); }
        };
        // TeleportPlayer 0x82D54C90: a transition queues it behind FadeOut(t / 2) .. FadeIn(t / 2) (sm::ChallengeFades)
        fades_.teleport(seconds, move, [&rt](const std::string& message, V fields) { rt.post(message, std::move(fields)); });
    }
    void start_effect(sm::ChallengeRuntime& rt, int effect, double seconds) override {
        fades_.start_effect(effect, seconds, [&rt](const std::string& message, V fields) { rt.post(message, std::move(fields)); });
        log.push_back("PARTY_PLAY effect " + std::to_string(effect) + " (" + std::to_string(seconds) + " s)");
    }
    void reset_effect(sm::ChallengeRuntime&, int effect) override { fades_.reset_effect(effect); }
    void loading_screen(bool open, bool instant) override {
        fades_.loading_screen(open, instant);
        log.push_back(std::string("PARTY_PLAY loading screen ") + (open ? instant ? "opened (instant)" : "opened" : "closed"));
    }
    bool teleport_fade_in_progress() const override { return fades_.transition(); }
    // AI.PinAI / UnpinAI: message 2034883265 with the pin byte and no player id, so one flag for the skater on show. INFERRED: a
    // pinned skater takes no pad input (main.cpp neutralizes it); the retail capture shows the skater standing through the 3-2-1.
    void pin_player(int id, bool pin) override {
        if (id < 0 || id >= player_count() || pinned_ == pin) return;
        pinned_ = pin;
        log.push_back(std::string("PARTY_PLAY ") + (pin ? "pinned" : "unpinned") + " (player " + std::to_string(id + 1) + ")");
    }
    void play_presentation(sm::ChallengeRuntime&, int group) override {
        V f = V::table();
        f.set("ChallengePresentationGroup", V::handle((1ull << 24) | static_cast<std::uint64_t>(group)));
        later("presentationeventgroupfinished", f, 1);
    }
    void enter_nis(sm::ChallengeRuntime&) override { later("nischallengenotify", V::table(), 1); }
    void play_highlights(sm::ChallengeRuntime&, int) override { later("highlightreelcomplete", V::table(), 1); }
    int hom_score(int id) const override { const auto it = hom_.find(id); return it == hom_.end() ? 0 : it->second; }
    int completed_air_180s(int id) const override { const auto it = spins_.find(id); return it == spins_.end() ? 0 : it->second; }
    double completed_sequence_score(int id) const override { const auto it = sequence_.find(id); return it == sequence_.end() ? 0 : it->second; }
    bool in_air_with_valid_launch(int) const override { return in_air_ && air_first_ >= 0 && (trick_type(air_first_) == 1 || trick_type(air_first_) == 2); }
    int trick_type(int id) const override { const auto* s = scorable ? scorable(id) : nullptr; return s ? static_cast<int>(s->type) : 0; }
    std::string trick_name(int id) const override { return trick_label ? trick_label(id) : std::to_string(id); }
    int trick_index(int id) const override { return id; } // INFERRED: TrickScoringSettings::LookupTrick's index = the scorable id here
    std::optional<std::pair<int, bool>> last_trick(int id) const override { const auto it = last_trick_.find(id); if (it == last_trick_.end()) return std::nullopt; return it->second; }
    double random(double lo, double hi) override { std::uniform_real_distribution<double> d(lo, hi); return d(rng_); }
    void session_marker(bool) override {}
    void reset_dmos() override {}

private:
    struct Delayed { int frames; std::string message; V fields; };
    void later(std::string message, V fields, int frames) { delayed_.push_back({frames, std::move(message), std::move(fields)}); }
    bool moved_away(const Player& p) const {
        if (!position_valid_) return false;
        const float dx = p.at[12] - position_[0], dy = p.at[13] - position_[1], dz = p.at[14] - position_[2];
        return dx * dx + dy * dy + dz * dz > 1.f;
    }
    void drain() { for (auto& l : runtime_->take_log()) log.push_back("PARTY_PLAY " + l); }
    void post_now(const char* message, std::vector<std::pair<std::string, V>> fields) {
        V m = V::table();
        for (auto& [k, v] : fields) m.set(k, v);
        runtime_->post(message, m);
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
    void gameplay(const Tick& t) {
        if (shown_ < 0) return;
        const int id = shown_;
        const V pid = V::number(id);
        auto& p = players_[static_cast<std::size_t>(id)];
        if (p.placed && moved_away(p)) p.locator.clear(); // skated off its locator
        // INFERRED (research/PARTY_PLAY.md "Trigger volumes"): when the graph changes state the skater's volume state is reset, so a
        // skater already inside a spot volume gets triggerentercollision again in the new state. TU3 resets a volume's collision
        // state when a challenge part (re)activates (cTriggerVolumeManager::ResetTriggerVolumeCollisionState 0x82DD7EB8 from
        // cChallengeObjective::ActivateObjective / ResetObjectiveStatus and cSequenceConnectorManager::RunMainActivity); without
        // this, skate's wait_for_copy (spot volumes around the spawn) could never score.
        if (runtime_->state() != volume_state_) { volume_state_ = runtime_->state(); p.inside.clear(); }
        // cTriggerVolumeManager: enter / exit of the challenge's volumes (HOST: the deck position)
        if (t.valid)
            for (const auto& vid : volumes_) {
                const auto it = index_.volumes.find(std::stoull(vid, nullptr, 16));
                if (it == index_.volumes.end()) continue;
                const bool now = inside(it->second, t.position), was = p.inside.contains(vid);
                if (now == was) continue;
                if (now) p.inside.insert(vid); else p.inside.erase(vid);
                post_now(now ? "triggerentercollision" : "triggerexitcollision", {{"VolumeID", V::string(vid)}, {"PlayerID", pid}});
                log.push_back(std::string("PARTY_PLAY player ") + std::to_string(id + 1) + (now ? " entered " : " left ") + it->second.name.substr(0, it->second.name.find("_0x")));
            }
        // ScoreModule events -> the challenge messages (PhysOutModule_MissionSystem::GenerateScoringMessages; INFERRED mapping)
        in_air_ = t.in_air;
        if (t.events)
            for (const auto& e : *t.events) {
                using skate3::scoring::EventType;
                if (trace_events)
                    log.push_back("PARTY_PLAY score event " + std::to_string(static_cast<int>(e.type)) + " id " + std::to_string(e.id) + " tap " + std::to_string(e.tap) +
                                  " in_air " + std::to_string(t.in_air) + " value " + std::to_string(e.value) + " " + e.name);
                if (e.type == EventType::sequence_began) post_now("sequencebegin", {{"PlayerID", pid}});
                if (e.type == EventType::trick_begun && air_first_ < 0 && t.in_air && !e.tap) air_first_ = e.id;
                if (e.type == EventType::air_rewarded) { // the landed air (its tap flag marks the landing reward, not a tap trick)
                    spins_[id] = std::abs(t.air_spin_180);
                    last_trick_[id] = {air_first_, true};
                    post_now("aircompleted", {{"PlayerID", pid}, {"FirstScorableId", V::number(air_first_)}, {"Wipedout", V::number(0)}});
                    log.push_back("PARTY_PLAY player " + std::to_string(id + 1) + " landed " + (air_first_ >= 0 ? trick_name(air_first_) : std::string("an air")));
                    air_first_ = -1;
                }
                if (e.type == EventType::bailed && air_first_ >= 0) {
                    post_now("aircompleted", {{"PlayerID", pid}, {"FirstScorableId", V::number(air_first_)}, {"Wipedout", V::number(1)}});
                    air_first_ = -1;
                }
            }
        if (!t.in_air && !t.wiping_out && air_first_ >= 0 && !t.events) air_first_ = -1;
        if (t.sequence_completed && t.sequence_points) {
            sequence_[id] = *t.sequence_points;
            log.push_back("PARTY_PLAY player " + std::to_string(id + 1) + " line " + std::to_string(static_cast<int>(*t.sequence_points)));
            sm::challenge_sequence_complete(*runtime_, *context_, id, *t.sequence_points, false);
        }
        if (t.wiping_out && t.hom_bone_score) hom_[id] = static_cast<int>(*t.hom_bone_score); // read at wipeoutover (hall_of_meat)
        if (t.wiping_out && !wiping_) post_now("wipeout", {{"PlayerID", pid}, {"IsAPhysicsTeleport", V::boolean(false)}});
        if (t.wipeout_over && !wipeout_over_) post_now("wipeoutalmostover", {{"PlayerID", pid}, {"TimeToTeleport", V::number(0.5)}});
        if (!t.wiping_out && wiping_) post_now("wipeoutover", {{"PlayerID", pid}});
        if (t.bones_broken > bones_ && bones_ >= 0 && t.wiping_out) post_now("bonesbroken", {{"PlayerID", pid}});
        if (t.went_off_board) post_now("skateroffboard", {{"PlayerID", pid}});
        wiping_ = t.wiping_out;
        wipeout_over_ = t.wipeout_over;
        bones_ = t.bones_broken;
    }

    std::unique_ptr<sm::ChallengeDatabase> db_;
    sm::ChallengeDatabase::Challenge challenge_;
    std::shared_ptr<const sm::ChallengeDataProvider> self_;
    sa::MissionSpatialIndex index_;
    std::unique_ptr<sm::ChallengeContext> context_;
    std::unique_ptr<sm::ChallengeRuntime> runtime_;
    std::vector<Player> players_;
    std::set<std::string> volumes_;
    std::string volume_state_;
    std::vector<Delayed> delayed_;
    sm::ChallengeFades fades_;
    bool pinned_ = false;
    int shown_ = -1, input_ = 0;
    std::array<float, 3> position_{};
    bool position_valid_ = false, spawn_on_board_ = true, finished_reported_ = false;
    bool in_air_ = false, wiping_ = false, wipeout_over_ = false;
    int air_first_ = -1, bones_ = -1;
    std::uint64_t frame_ = 0;
    std::map<int, int> hom_, spins_;
    std::map<int, double> sequence_;
    std::map<int, std::pair<int, bool>> last_trick_;
    std::mt19937 rng_{0x5EED5u}; // HOST: Sk8::IRandom is not ported; a fixed seed keeps scripted runs repeatable
};

} // namespace party_play
#endif
