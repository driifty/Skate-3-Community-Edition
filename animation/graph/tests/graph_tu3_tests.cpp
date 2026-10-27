// ControllerSemantics::Tu3Generated unit tests: the TemplateHC differences
// D1, D2, D4, D5, D6 and the EvaluateState ordinal rule (research/private/tu3/
// symbols/audit/REPORT.md section 3), each against Reference on the same input.
// Synthetic graphs always run; with `--stock ROOT` the stock graphs are also
// checked where the difference is reachable through the activation boundary
// (D2 RandomCond aliasing in RidingIdle/Random, D5 folded conditions, the k
// rule instance counts 571 / 172).
#include "skate3/anim/graph_compile.hpp"
#include <algorithm>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <functional>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace skate3::anim::graph;
unsigned checks = 0;
void require(bool ok, const std::string& why) {
    ++checks;
    if (!ok) throw std::runtime_error(why);
}
std::string join(const std::vector<std::string>& v) {
    std::string s;
    for (const auto& x : v) s += (s.empty() ? "" : " ") + x;
    return s;
}

// Records every controller callback; condition values come from `value`.
struct LogHost : ControllerHost {
    std::vector<std::string> log;
    std::function<std::uint32_t(ConditionId)> value = [](ConditionId) { return 0u; };
    std::uint32_t next = 100;
    std::uint32_t condition_activation(ConditionId c, const Frame&) override {
        log.push_back("cond:" + std::to_string(c));
        return value(c);
    }
    Context context() const override { return {1, 2, 0, 4, 5, 6}; }
    std::uint32_t allocate(BehaviorId b, const Frame&) override {
        log.push_back("alloc:" + std::to_string(b));
        return next++;
    }
    void begin(BehaviorId b, const Context& c, const Frame& f) override {
        log.push_back("begin:" + std::to_string(b) + ":" + std::to_string(c[2]) + ":" + times(f));
    }
    void update(BehaviorId b, const Context& c, const Frame&) override {
        log.push_back("update:" + std::to_string(b) + ":" + std::to_string(c[2]));
    }
    void end(BehaviorId b, const Context& c, const Frame& f) override {
        log.push_back("end:" + std::to_string(b) + ":" + std::to_string(c[2]) + ":" + times(f));
    }
    void hook(HookId h, const Frame& f) override { log.push_back("hook:" + std::to_string(h) + ":" + times(f)); }
    void release(std::uint32_t i) override { log.push_back("release:" + std::to_string(i)); }
    static std::string times(const Frame& f) {
        std::string s;
        for (const auto& t : f.state_times) s += t ? std::to_string(static_cast<int>(*t * 4.0f)) : std::string("-");
        return s;
    }
};

std::vector<std::string> without(const std::vector<std::string>& log, std::string_view prefix) {
    std::vector<std::string> out;
    for (const auto& line : log)
        if (line.rfind(prefix, 0) != 0) out.push_back(line);
    return out;
}

// ---------------------------------------------------------------- D1
// Root(0){ P(1){ L(2) } }. L owns transition 0 -> L (self) guarded by
// condition 0 (precondition). One behaviour per state (b0 Root, b1 P, b2 L)
// and a hook on the transition.
Program self_transition_program() {
    Program p;
    p.topology.states = {State{std::nullopt, true, true, 1, std::nullopt, {1}, {}},
                         State{0, true, true, 1, std::nullopt, {2}, {}},
                         State{1, true, true, 1, std::nullopt, {}, {0}}};
    p.topology.transitions = {Transition{true, 2, 0}};
    p.root = 0;
    p.activation.state_expressions = {std::nullopt, std::nullopt, std::nullopt};
    p.activation.transition_expressions = {0};
    p.activation.expressions = {Expression{1, {{ChildKind::Condition, 0}}}};
    p.activation.conditions = {Condition{true, 1}};
    p.behaviors = {Behavior{0, true}, Behavior{1, true}, Behavior{2, true}};
    p.state_behaviors = {{0}, {1}, {2}};
    p.transition_hooks = {{0}};
    return p;
}

void d1_self_transition_reenters_parent() {
    const auto p = self_transition_program();
    for (const auto semantics : {ControllerSemantics::Reference, ControllerSemantics::Tu3Generated}) {
        Controller controller(p.topology.states.size(), semantics);
        LogHost host;
        controller.update(p, 0.25f, host); // enter Root, P, L (condition false)
        host.log.clear();
        host.value = [](ConditionId) { return 1u; };
        controller.update(p, 0.25f, host); // L -> L fires
        const auto log = without(host.log, "cond:");
        require(controller.frame.current == std::optional<StateId>(2), "self transition stays in L");
        if (semantics == ControllerSemantics::Reference) {
            // 82C13A00: target L is on the old path -> boundary parent(L) = P;
            // only L exits and re-enters; P keeps its timer.
            require(log == std::vector<std::string>{"end:2:102:111", "release:102", "hook:0:11-", "alloc:2",
                                                    "begin:2:103:110", "update:0:100", "update:1:101", "update:2:103"},
                    "Reference self transition: " + join(log));
        } else {
            // TemplateHC 82422360 + 8242A4D0: bound parent(L) = P is excluded
            // from the common prefix -> End L, End P (reverse), hook, then P's
            // timer and Begin, then L's timer and Begin (D6 interleaving).
            require(log == std::vector<std::string>{"end:2:102:111", "release:102", "end:1:101:111", "release:101",
                                                    "hook:0:1--", "alloc:1", "begin:1:103:10-", "alloc:2",
                                                    "begin:2:104:100", "update:0:100", "update:1:103", "update:2:104"},
                    "Tu3Generated self transition: " + join(log));
            require(controller.context_instance == 104, "D7 word 2 keeps the last updated instance");
        }
        host.log.clear();
        host.value = [](ConditionId) { return 0u; };
        controller.update(p, 0.25f, host);
        require(controller.frame.state_times[1] == std::optional<float>(semantics == ControllerSemantics::Reference ? 0.5f : 0.25f),
                "P timer reset only by Tu3Generated");
    }
}

// A transition from L to its ancestor P re-enters P in both controllers.
void d1_ancestor_target_matches_reference() {
    auto p = self_transition_program();
    p.topology.transitions = {Transition{true, 1, 0}};
    std::vector<std::string> logs[2];
    int i = 0;
    for (const auto semantics : {ControllerSemantics::Reference, ControllerSemantics::Tu3Generated}) {
        Controller controller(p.topology.states.size(), semantics);
        LogHost host;
        controller.update(p, 0.25f, host);
        host.log.clear();
        host.value = [](ConditionId) { return 1u; };
        controller.update(p, 0.25f, host);
        logs[i++] = without(host.log, "begin:"); // Begin times differ only by D6
    }
    require(logs[0] == logs[1], "ancestor target: same lists " + join(logs[0]) + " | " + join(logs[1]));
    require(std::find(logs[0].begin(), logs[0].end(), "end:1:101:111") != logs[0].end(), "P re-entered");
}

// ---------------------------------------------------------------- D6
void d6_enter_interleaves_timers_and_begins() {
    auto p = self_transition_program();
    for (const auto semantics : {ControllerSemantics::Reference, ControllerSemantics::Tu3Generated}) {
        Controller controller(p.topology.states.size(), semantics);
        LogHost host;
        controller.update(p, 0.25f, host);
        const auto begins = [&] {
            std::vector<std::string> v;
            for (const auto& l : host.log)
                if (l.rfind("begin:", 0) == 0) v.push_back(l);
            return v;
        }();
        if (semantics == ControllerSemantics::Reference)
            require(begins == std::vector<std::string>{"begin:0:100:000", "begin:1:101:000", "begin:2:102:000"},
                    "Reference: all timers before the first Begin " + join(begins));
        else
            require(begins == std::vector<std::string>{"begin:0:100:0--", "begin:1:101:00-", "begin:2:102:000"},
                    "Tu3Generated: timer then Begins, state by state " + join(begins));
    }
}

// ---------------------------------------------------------------- D2
// Root(0){ A(1){ R1(2), R2(3) }, B(4) }. R1 and R2 are guarded by condition
// elements 0 and 1, both the same instance (RandomCond, no attributes).
Program random_program() {
    Program p;
    p.topology.states = {State{std::nullopt, true, true, 1, std::nullopt, {1, 4}, {}},
                         State{0, true, true, 1, std::nullopt, {2, 3}, {}},
                         State{1, true, true, 1, std::nullopt, {}, {}},
                         State{1, true, true, 1, std::nullopt, {}, {}},
                         State{0, true, true, 1, std::nullopt, {}, {}}};
    p.root = 0;
    p.activation.state_expressions = {std::nullopt, std::nullopt, 0, 1, std::nullopt};
    p.activation.expressions = {Expression{0, {{ChildKind::Condition, 0}}}, Expression{0, {{ChildKind::Condition, 1}}}};
    p.activation.conditions = {Condition{true, 1}, Condition{true, 1}};
    assign_generated_instances(p.activation, {"RandomCond", "RandomCond"}, {std::nullopt, std::nullopt});
    p.state_behaviors = {{}, {}, {}, {}, {}};
    return p;
}

void d2_random_condition_is_drawn_once_per_update() {
    const auto p = random_program();
    require(p.activation.condition_instances == std::vector<std::size_t>{0, 0}, "k rule shares the instance");
    for (const auto semantics : {ControllerSemantics::Reference, ControllerSemantics::Tu3Generated}) {
        Controller controller(p.topology.states.size(), semantics);
        LogHost host;
        std::deque<std::uint32_t> draws{0, 1, 0, 1};
        host.value = [&](ConditionId) {
            const auto v = draws.front();
            draws.pop_front();
            return v;
        };
        controller.update(p, 0.25f, host);
        const auto conds = host.log.size() - without(host.log, "cond:").size();
        if (semantics == ControllerSemantics::Reference) {
            // R1 draws 0, R2 draws again (1) -> R2.
            require(conds == 2 && controller.frame.current == std::optional<StateId>(3), "Reference: two draws, R2");
        } else {
            // R1 draws 0; R2 reads the cached bit -> A has no child -> B.
            require(conds == 1 && controller.frame.current == std::optional<StateId>(4), "Tu3Generated: one draw, B");
            require(controller.condition_cache.host_evaluations == 1, "one host evaluation this Update");
            // Next Update starts with a cleared cache: a fresh single draw.
            host.log.clear();
            controller.update(p, 0.25f, host); // current B: re-descent from root (interruptible)
            const auto again = host.log.size() - without(host.log, "cond:").size();
            require(again == 1, "cache cleared at Update start, one draw again");
        }
    }
}

// Within one Update the target precondition evaluated by ValidTarget is not
// re-evaluated by the descent into the target (TemplateHC SearchTransitions).
void d2_valid_target_reuses_cached_precondition() {
    Program p;
    p.topology.states = {State{std::nullopt, true, true, 1, std::nullopt, {1, 2}, {}},
                         State{0, true, true, 1, std::nullopt, {}, {0}},
                         State{0, true, true, 1, std::nullopt, {}, {}}};
    p.topology.transitions = {Transition{true, 2, 0}};
    p.root = 0;
    p.activation.state_expressions = {std::nullopt, std::nullopt, 0};
    p.activation.transition_expressions = {std::nullopt};
    p.activation.expressions = {Expression{1, {{ChildKind::Condition, 0}}}};
    p.activation.conditions = {Condition{true, 1}};
    p.state_behaviors = {{}, {}, {}};
    p.transition_hooks = {{}};
    for (const auto semantics : {ControllerSemantics::Reference, ControllerSemantics::Tu3Generated}) {
        Controller controller(p.topology.states.size(), semantics);
        LogHost host;
        host.value = [](ConditionId) { return 0u; };
        controller.update(p, 0.25f, host); // root descent: S1 (S2 precondition false)
        require(controller.frame.current == std::optional<StateId>(1), "start in S1");
        host.log.clear();
        host.value = [](ConditionId) { return 1u; };
        controller.update(p, 0.25f, host); // S1 -> S2
        require(controller.frame.current == std::optional<StateId>(2), "to S2");
        const auto conds = host.log.size() - without(host.log, "cond:").size();
        require(conds == (semantics == ControllerSemantics::Reference ? 2u : 1u), "precondition evaluations");
    }
}

// ---------------------------------------------------------------- D4 / D5
void d4_conditions_before_nested_expressions() {
    // and( or(c0, c1), c2 ): TU3 evaluates c2 first.
    ActivationProgram a;
    a.state_expressions = {0};
    a.expressions = {Expression{1, {{ChildKind::Expression, 1}, {ChildKind::Condition, 2}}},
                     Expression{2, {{ChildKind::Condition, 0}, {ChildKind::Condition, 1}}}};
    a.conditions = {Condition{true, 1}, Condition{true, 1}, Condition{true, 1}};
    assign_generated_instances(a, {"a", "b", "c"}, {std::nullopt, std::nullopt, std::nullopt});
    LogHost host;
    host.value = [](ConditionId c) { return c == 2 ? 0u : 1u; };
    Frame frame;
    require(!a.node_activation({NodeIdKind::State, 0}, 1, frame, host), "Reference result");
    require(host.log == std::vector<std::string>{"cond:0", "cond:2"}, "Reference authored order " + join(host.log));
    host.log.clear();
    ConditionCache cache;
    require(!a.node_activation({NodeIdKind::State, 0}, 1, frame, host, cache), "Tu3 result");
    require(host.log == std::vector<std::string>{"cond:2"}, "Tu3 condition first, short-circuit " + join(host.log));
}

void d5_folded_instances_are_never_evaluated() {
    ActivationProgram a;
    a.state_expressions = {0, 1};
    a.expressions = {Expression{1, {{ChildKind::Condition, 0}, {ChildKind::Condition, 1}}},
                     Expression{0, {{ChildKind::Condition, 2}}}};
    a.conditions = {Condition{true, 1}, Condition{true, 1}, Condition{true, 3}};
    assign_generated_instances(a, {"IsPushOffEnabled", "x", "IsInDebugAnimationsMode"},
                               {generated_condition_constant("IsPushOffEnabled"), std::nullopt,
                                generated_condition_constant("IsInDebugAnimationsMode")});
    LogHost host;
    host.value = [](ConditionId c) { return c == 1 ? 1u : 0u; };
    Frame frame;
    ConditionCache cache;
    require(a.node_activation({NodeIdKind::State, 0}, 1, frame, host, cache), "IsPushOffEnabled folded to 1");
    require(!a.node_activation({NodeIdKind::State, 1}, 2, frame, host, cache), "IsInDebugAnimationsMode folded to 0");
    require(host.log == std::vector<std::string>{"cond:1"}, "only the unfolded condition reaches the host " + join(host.log));
    require(!generated_condition_constant("IsRidingFakie"), "unlisted names are not folded");
    require(generated_condition_constant("IsInLocomotion") == std::optional<bool>(false), "IsInLocomotion folded to 0");
}

void evaluate_state_unknown_ordinal_selects_nothing() {
    Topology t;
    t.states = {State{std::nullopt, true, true, 1, std::nullopt, {1}, {}}, State{0, true, true, 9, std::nullopt, {}, {}}};
    const Activate all = [](NodeId, std::uint32_t) { return true; };
    std::optional<StateId> target = StateId{42};
    require(!Selection{t, 0, StateId{1}}.next(target, all) && target == std::optional<StateId>(42), "Reference untouched");
    require(!Selection{t, 0, StateId{1}, ControllerSemantics::Tu3Generated}.next(target, all) && !target,
            "Tu3Generated: EvaluateState 8242DC80 returns 0xFFFF");
}

void k_rule_numbers_instances_by_first_occurrence() {
    ActivationProgram a;
    a.conditions = {Condition{true, 1}, Condition{true, 3}, Condition{true, 1}, Condition{true, 1}};
    assign_generated_instances(a, {"A", "B", "A", "C"}, {std::nullopt, true, std::nullopt, std::nullopt});
    require(a.condition_instances == std::vector<std::size_t>{0, 1, 0, 2}, "first-occurrence numbering");
    require(a.instance_constants.size() == 3 && a.instance_constants[1] == std::optional<bool>(true), "constants per instance");
}

// ---------------------------------------------------------------- stock
std::optional<StateId> state_by_path(const Binding& b, std::string_view dotted) {
    for (std::size_t s = 0; s < b.states.size(); ++s) {
        std::string path;
        for (std::optional<std::size_t> x = s; x; x = b.states[*x].parent)
            path = b.states[*x].name + (path.empty() ? "" : "." + path);
        if (path == dotted) return s;
    }
    return std::nullopt;
}
std::vector<ConditionId> conditions_named(const LoadedGraph& g, ExpressionId e, std::string_view name) {
    std::vector<ConditionId> out;
    for (const auto& child : g.runtime.program.activation.expressions.at(e).children) {
        if (child.kind == ChildKind::Expression) {
            const auto sub = conditions_named(g, child.index, name);
            out.insert(out.end(), sub.begin(), sub.end());
        } else if (g.binding.operations.at(g.runtime.operations.conditions.at(child.index)).name == name) {
            out.push_back(child.index);
        }
    }
    return out;
}
std::size_t distinct_instances(const ActivationProgram& a) {
    return std::set<std::size_t>(a.condition_instances.begin(), a.condition_instances.end()).size();
}

// Condition host for activation-level stock checks.
struct ScriptHost : ConditionHost {
    std::function<std::uint32_t(ConditionId)> value;
    std::vector<ConditionId> calls;
    std::uint32_t condition_activation(ConditionId c, const Frame&) override {
        calls.push_back(c);
        return value(c);
    }
};

void stock_checks(const std::filesystem::path& root) {
    const auto dir = root / "private/stock/data/state";
    const auto motion = load_graph(dir / "MotionGraph_OnBoard.stategraph");
    const auto action = load_graph(dir / "ActionGraph_OnBoard.stategraph");
    // k rule: kConditions 822CC858 x571 (0x23B, Init 823E77B8) and 82266678 x172
    // (0xAC, Init 823D2978).
    require(distinct_instances(motion.runtime.program.activation) == 571, "MotionGraph has 571 instances");
    require(distinct_instances(action.runtime.program.activation) == 172, "ActionGraph has 172 instances");

    // D2: RidingIdle/Random/Rand1 and Rand2 are and0(RandomCond) on one shared
    // instance (k459). After Rand1 fails, Rand2 reads the cached bit.
    const auto& ma = motion.runtime.program.activation;
    const auto rand1 = state_by_path(motion.binding, "Motion.OnBoard.OnGround.RidingIdle.Random.Rand1");
    const auto rand2 = state_by_path(motion.binding, "Motion.OnBoard.OnGround.RidingIdle.Random.Rand2");
    require(rand1 && rand2, "stock Rand1/Rand2 states");
    const auto c1 = conditions_named(motion, *ma.state_expressions.at(*rand1), "RandomCond");
    const auto c2 = conditions_named(motion, *ma.state_expressions.at(*rand2), "RandomCond");
    require(c1.size() == 1 && c2.size() == 1 && c1[0] != c2[0], "one RandomCond element each");
    require(ma.condition_instance(c1[0]) == ma.condition_instance(c2[0]) && ma.condition_instance(c1[0]) == 459,
            "shared instance k459");
    {
        std::deque<std::uint32_t> draws{0, 1};
        ScriptHost host;
        host.value = [&](ConditionId c) {
            if (c != c1[0] && c != c2[0]) throw std::runtime_error("unexpected condition");
            const auto v = draws.front();
            draws.pop_front();
            return v;
        };
        Frame frame;
        ConditionCache cache;
        require(!ma.node_activation({NodeIdKind::State, *rand1}, 1, frame, host, cache), "Rand1 fails (draw 0)");
        require(!ma.node_activation({NodeIdKind::State, *rand2}, 1, frame, host, cache), "Rand2 cached: fails");
        require(host.calls == std::vector<ConditionId>{c1[0]}, "Tu3Generated: one draw");
        host.calls.clear();
        draws = {0, 1};
        require(!ma.node_activation({NodeIdKind::State, *rand1}, 1, frame, host), "Reference Rand1 fails");
        require(ma.node_activation({NodeIdKind::State, *rand2}, 1, frame, host), "Reference Rand2 redraws: passes");
        require(host.calls == std::vector<ConditionId>{c1[0], c2[0]}, "Reference: two draws");
    }

    // D5 on the stock graphs: the folded names never reach the host.
    struct Folded {
        const LoadedGraph* graph;
        const char* path;
        const char* name;
        std::uint32_t reference_masks; // masks under which Reference (all hosts true) calls it
    };
    for (const Folded f : {Folded{&motion, "Motion.WipeOut.PushOff", "IsPushOffEnabled", 1},
                           Folded{&motion, "Motion.DebugAnimations", "IsInDebugAnimationsMode", 3},
                           Folded{&action, "Action.OnBoardGeneral.TransitioningToOnBoard", "IsInLocomotion", 0}}) {
        const auto& a = f.graph->runtime.program.activation;
        const auto state = state_by_path(f.graph->binding, f.path);
        require(state && a.state_expressions.at(*state), std::string("stock state ") + f.path);
        const auto folded = conditions_named(*f.graph, *a.state_expressions[*state], f.name);
        require(folded.size() == 1, std::string("one ") + f.name);
        require(a.instance_constants.at(a.condition_instance(folded[0])).has_value(), std::string(f.name) + " is folded");
        for (const std::uint32_t mask : {1u, 2u}) {
            for (const std::uint32_t others : {0u, 1u}) {
                ScriptHost host;
                host.value = [&](ConditionId c) {
                    if (c == folded[0]) throw std::runtime_error(std::string("folded ") + f.name + " reached the host");
                    return others;
                };
                Frame frame;
                ConditionCache cache;
                (void)a.node_activation({NodeIdKind::State, *state}, mask, frame, host, cache);
            }
            ScriptHost reference;
            reference.value = [](ConditionId) { return 1u; };
            Frame frame;
            (void)a.node_activation({NodeIdKind::State, *state}, mask, frame, reference);
            const bool reached = std::find(reference.calls.begin(), reference.calls.end(), folded[0]) != reference.calls.end();
            if (f.reference_masks & mask) require(reached, std::string("Reference evaluates ") + f.name);
        }
    }
    // PushOff = and(IsPushOffEnabled, k564, or(k565, k566)) with the others true.
    {
        const auto& a = motion.runtime.program.activation;
        const auto state = *state_by_path(motion.binding, "Motion.WipeOut.PushOff");
        ScriptHost host;
        host.value = [](ConditionId) { return 1u; };
        Frame frame;
        ConditionCache cache;
        require(a.node_activation({NodeIdKind::State, state}, 1, frame, host, cache), "PushOff active with the fold");
        ScriptHost off;
        off.value = [&](ConditionId c) {
            return motion.binding.operations.at(motion.runtime.operations.conditions.at(c)).name == "IsPushOffEnabled" ? 0u : 1u;
        };
        require(!a.node_activation({NodeIdKind::State, state}, 1, frame, off), "Reference follows the host value");
        ConditionCache cache2;
        require(a.node_activation({NodeIdKind::State, state}, 1, frame, off, cache2), "Tu3Generated ignores the host value");
    }
    std::printf("stock Tu3Generated checks passed\n");
}

} // namespace

int main(int argc, char** argv) {
    try {
        d1_self_transition_reenters_parent();
        d1_ancestor_target_matches_reference();
        d6_enter_interleaves_timers_and_begins();
        d2_random_condition_is_drawn_once_per_update();
        d2_valid_target_reuses_cached_precondition();
        d4_conditions_before_nested_expressions();
        d5_folded_instances_are_never_evaluated();
        evaluate_state_unknown_ordinal_selects_nothing();
        k_rule_numbers_instances_by_first_occurrence();
        if (argc > 2 && std::string(argv[1]) == "--stock") {
            const std::filesystem::path root = argv[2];
            if (std::filesystem::exists(root / "private/stock/data/state/MotionGraph_OnBoard.stategraph"))
                stock_checks(root);
            else
                std::printf("stock checks skipped: no stock graphs under %s\n", root.string().c_str());
        }
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << "\n";
        return 1;
    }
    std::printf("graph Tu3Generated tests: %u checks passed\n", checks);
    return 0;
}
