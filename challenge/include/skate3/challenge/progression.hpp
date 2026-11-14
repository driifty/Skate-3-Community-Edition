// SPDX-License-Identifier: GPL-3.0-only
// The career: TU3's Observatory (actions and their triggers) and cObservatoryStategraphEvaluator (the progression state
// graphs, run in their own Lua state), ported from the trace in the career-story notes (tu3-stategraph-runtime.md
// section 7; research/CAREER_STORY.md). The game's own progression graphs decide what a completed challenge unlocks:
// this class runs them; what a reward IS in the game (board sales, items, teammates, screens) goes to the Host.
#pragma once
#include "skate3/challenge/managers.hpp"
#include "skate3/challenge/runtime.hpp"
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::challenge {

class Progression {
public:
    explicit Progression(const assets::ChallengeDb& db, Host* host = nullptr);
    ~Progression();
    Progression(const Progression&) = delete;
    Progression& operator=(const Progression&) = delete;

    Runtime& runtime() { return runtime_; }
    std::function<void(std::string_view)> log;

    // ---- the evaluator --------------------------------------------------------------------------------------------
    // sub_82C1AF88: starts the graph, or appends it to the pending list when one is running. Graphs run strictly one at a
    // time, first in first out, each until it enters its state `complete` (sub_82C1AA20: reset, its vars cleared).
    void run_graph(const assets::ChallengeDb::Ref& graph);
    // Once per frame: finished graphs are destroyed and the next pending one starts (sub_82C1B1A8), then the Lua frame.
    void update();
    bool busy() const { return running_ != nullptr || !pending_.empty(); }
    const std::string& running_name() const { return running_name_; }

    // ---- actions (Observatory) --------------------------------------------------------------------------------------
    // Actions.ActivateAction 0x827D05E8 -> sub_82C1BF50: an existing action that is not active yet is evaluated at once; when
    // it does not fire it joins the active list. False when there is no such action.
    bool activate_action(std::string_view name);
    void deactivate_action(std::string_view name);              // sub_82C1DCE0
    void evaluate_actions();                                     // sub_82C1C178: every active action
    // A challenge's status changed (sub_82C1C698): the active actions with a kind-2 trigger on it, or a kind-1 trigger on a
    // group that contains it, are evaluated.
    void challenge_changed(std::uint64_t challenge_key);

    // ---- the data the triggers read ---------------------------------------------------------------------------------
    // Challenge status by `challenges` record key; a challenge that is not in the map is not completed (2).
    static constexpr int kNotCompleted = 2;
    std::map<std::uint64_t, int> challenge_status;
    int status(std::uint64_t challenge_key) const;
    void set_status(std::uint64_t challenge_key, int level);     // records it and re-evaluates the actions that watch it
    // Observatory::RewardData counters: [0..3] summed for trigger kind 0, [4] for kind 5, [5] for kind 4.
    std::array<std::uint64_t, 6> rewards{};
    std::set<std::uint64_t> active_challenges;                   // ChallengeStatus.ActivateChallenge (record keys)
    std::vector<std::uint64_t> active_actions;                   // Observatory::ActionData, first list (record keys)
    std::vector<std::uint64_t> flagged_actions;                  // second list: fired actions whose field EC7A860A5187B15D is set
    std::vector<std::string> fired_log;                          // names of the actions that fired, in order (for tests / the log)

    // Names for keys seen so far (challenge and action names the scripts passed), for logs and the host.
    std::string name_of(std::uint64_t key) const;
    std::uint64_t key_of(std::string_view name);

private:
    const assets::ChallengeDb& db_;
    Runtime runtime_;
    Host* host_;
    Host fallback_;
    Graph* running_{};
    std::string running_name_;
    bool finished_{};
    std::deque<assets::ChallengeDb::Ref> pending_;
    std::map<std::uint64_t, std::string> names_;
    struct PendingEvents { Graph* graph{}; std::string state; int id{}; };
    std::vector<PendingEvents> events_running_;
    int next_events_{};

    Host& host() { return host_ ? *host_ : fallback_; }
    void say(std::string_view text) const;
    assets::ChallengeDb::Ref record(std::string_view class_name, std::uint64_t key) const;
    bool evaluate(std::uint64_t action_key);                    // sub_82C1CA48: true when it fired
    void start(const assets::ChallengeDb::Ref& graph);
    void bind();
    void forward(std::string_view module, std::string_view name);
    Request make_request(std::string_view name, Call& call) const;
};

} // namespace skate3::challenge
