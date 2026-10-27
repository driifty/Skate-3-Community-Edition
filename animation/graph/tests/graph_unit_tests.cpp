// Synthetic graph tests (no game data). Ports of the Skate 3 Rust reference
// tests, named after the original test functions:
//   skate-data tests/{graph_attributes,graph_binding,graph_operations,state_graph}.rs
//   skate-core graph/activation.rs, graph/controller.rs (inline tests),
//   graph/tests/intent_handlers.rs, graph/tests/conditions.rs (NumericCondition
//   and intent-map parts; the concrete ActionCondition leaves are host-module)
//   skate-game tests/graph_runtime.rs
// plus additional checks of the listing-verified operator/selection/ParseMask
// behaviour and of the registration interface.
#include "skate3/anim/graph_host.hpp"
#include "skate3/anim/graph_intents.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <limits>
#include <sstream>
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
template <class E = std::exception, class F>
std::string expect_throw(F&& f, const std::string& why) {
    try {
        f();
    } catch (const E& e) {
        ++checks;
        return e.what();
    }
    throw std::runtime_error("expected exception: " + why);
}
bool contains(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

GraphAttribute attr(std::string name, std::string text, std::uint32_t bits, std::uint8_t byte) {
    return {std::move(name), std::move(text), bits, byte};
}
GraphElement element(std::string tag, std::vector<GraphAttribute> attributes, std::vector<std::size_t> children,
                     std::size_t offset = 0) {
    return {offset, std::move(tag), std::move(attributes), std::move(children)};
}

// Binary builder from skate-data tests/state_graph.rs.
struct Rec {
    std::string key, text;
    std::uint32_t bits{};
    std::uint8_t flag{};
};
std::vector<std::uint8_t> bytes_element(const std::string& tag, const std::vector<Rec>& attributes,
                                        const std::vector<std::vector<std::uint8_t>>& children) {
    std::vector<std::uint8_t> out;
    const auto word = [&](std::uint32_t v) {
        for (int s = 24; s >= 0; s -= 8) out.push_back(static_cast<std::uint8_t>(v >> s));
    };
    const auto str = [&](const std::string& s) { out.insert(out.end(), s.begin(), s.end()); out.push_back(0); };
    str(tag);
    word(static_cast<std::uint32_t>(attributes.size()));
    for (const auto& [key, text, bits, flag] : attributes) { str(key); str(text); word(bits); out.push_back(flag); }
    word(static_cast<std::uint32_t>(children.size()));
    for (const auto& child : children) out.insert(out.end(), child.begin(), child.end());
    return out;
}

// ---------------------------------------------------------------- skate-data
void binary_attributes_keep_first_record_and_separate_native_encodings() {
    const std::vector<GraphAttribute> records{attr("value", "", 0x80000000u, 255), attr("value", "replacement", 0x3f800000u, 0)};
    const Attributes attributes(records);
    require(attributes.text("value") == std::string_view(""), "first record text wins, present empty string");
    require(attributes.float_bits("value", 0) == 0x80000000u, "first record float word");
    require(attributes.boolean_byte("value", 0) == 255, "unnormalized boolean byte");
    require(!attributes.text("missing"), "missing text");
    require(attributes.float_bits("missing", 0x3f800000u) == 0x3f800000u, "missing float default");
    require(attributes.boolean_byte("missing", 2) == 2, "missing byte default");
}

GraphAttribute battr(const char* name, const char* text, std::uint8_t byte) { return attr(name, text, 0, byte); }

void constructor_flags_priorities_expressions_and_target_resolution() {
    const StateGraph source{{
        element("state", {battr("name", "Root", 0)}, {1, 3, 4, 6}),
        element("state", {battr("name", "Off", 0), battr("enabled", "true", 0)}, {2}),
        element("behaviour", {battr("name", "Handler", 0), battr("enabled", "true", 255)}, {}),
        element("transition", {battr("target", "Off", 0), battr("priority", "urgent", 0)}, {}),
        element("state", {battr("name", "On", 0), battr("interruptable", "Root", 0)}, {5}),
        element("transition", {battr("target", "Root.On", 0), battr("priority", "med", 0)}, {}),
        element("transition", {battr("target", "Absent", 0)}, {7}),
        element("expression", {battr("op", "or", 0)}, {8}),
        element("condition", {battr("name", "Condition", 0)}, {}),
    }};
    const auto binding = Binding::from_graph(source);
    require(binding.states[0].children == std::vector<std::size_t>{1, 2}, "state children");
    require(binding.states[1].enabled == 0, "enabled byte, not text");
    require(binding.operations[0].enabled == 0, "Inherited disable wins");
    require(binding.states[2].interruptibility == 2, "named interruptibility");
    require(binding.states[2].interrupt_ancestor == std::optional<std::size_t>(0), "interrupt ancestor");
    require(binding.transitions[0].target == std::optional<std::size_t>(1), "target Off");
    require(binding.transitions[0].enabled == 0, "Target disables transition");
    require(binding.transitions[0].priority == 3, "urgent");
    require(binding.transitions[1].target == std::optional<std::size_t>(2), "dotted target");
    require(binding.transitions[1].priority == 1, "med");
    require(!binding.transitions[2].target, "unresolved target");
    require(binding.transitions[2].enabled == 0, "unresolved disables");
    require(binding.expressions[0].operator_kind == 2, "or");
    require(binding.operations[1].condition_mask == std::optional<std::uint32_t>(1), "default mask");
    // Constructor inheritance precedes Process disabling an unresolved target.
    require(binding.expressions[0].enabled == 1, "expression keeps constructor enable");
}

void condition_masks_match_tu3_parse_mask_ordinals() {
    require(parse_condition_mask(std::nullopt) == 1, "missing");
    require(parse_condition_mask("precond") == 1, "precond");
    require(parse_condition_mask("sustain") == 2, "sustain");
    require(parse_condition_mask("always") == 3, "always");
    require(parse_condition_mask("postcond") == 4, "postcond");
    require(parse_condition_mask("PRECOND") == 1, "case-sensitive");
    require(parse_condition_mask("unknown") == 1, "unknown");
}

void missing_native_operations_and_invalid_ancestry_are_explicit() {
    const StateGraph include{{element("include", {}, {})}};
    require(contains(expect_throw<GraphError>([&] { Binding::from_graph(include); }, "include"), "unsupported graph element"),
            "include refused");
    const StateGraph missing{{element("state", {battr("interruptable", "Missing", 0)}, {})}};
    require(contains(expect_throw<GraphError>([&] { Binding::from_graph(missing); }, "ancestor"), "unresolved interrupt ancestor"),
            "interrupt ancestor refused");
}

struct EventFactory {
    using Instance = std::string;
    std::vector<std::string> events;
    bool registered{};
    std::optional<std::string> create(OperationKind kind, Node parent, const Attributes& attributes) {
        const std::string name(*attributes.text("name"));
        events.push_back(std::string("create:") + operation_kind_debug_name(kind) + ":" + to_string(parent) + ":" + name);
        if (!registered) return std::nullopt;
        return name;
    }
    void add_parameter(std::string& instance, const Attributes& attributes) {
        char bits[16];
        std::snprintf(bits, sizeof bits, "%08X", attributes.float_bits("value", 0));
        events.push_back("param:" + instance + ":" + std::string(*attributes.text("name")) + ":" + bits + ":"
                         + std::to_string(attributes.boolean_byte("value", 0)));
    }
};
static_assert(OperationFactory<EventFactory>);

StateGraph operation_source() {
    return StateGraph{{
        element("state", {attr("name", "Root", 0, 0)}, {1}, 0x40),
        element("behaviour", {attr("name", "Drive", 0, 0)}, {2, 3}, 0x40),
        element("param", {attr("name", "first", 0, 0), attr("value", "one", 0x3F800000u, 7)}, {}, 0x40),
        element("param", {attr("name", "second", 0, 0), attr("value", "two", 0x40000000u, 9)}, {}, 0x40),
    }};
}

void factory_receives_complete_operation_then_ordered_typed_parameters() {
    const auto source = operation_source();
    const auto binding = Binding::from_graph(source);
    EventFactory factory;
    factory.registered = true;
    const auto instances = binding.instantiate_operations(source, factory);
    require(instances == std::vector<std::string>{"Drive"}, "instances");
    require(factory.events == std::vector<std::string>{"create:Behavior:State(0):Drive", "param:Drive:first:3F800000:7",
                                                       "param:Drive:second:40000000:9"},
            "create then ordered params");
}

void missing_registration_is_a_source_located_error() {
    const auto source = operation_source();
    const auto binding = Binding::from_graph(source);
    EventFactory factory;
    const auto error = expect_throw<GraphError>([&] { binding.instantiate_operations(source, factory); }, "unregistered");
    require(contains(error, "byte 64"), "source offset in error");
    require(contains(error, "behaviour `Drive`: unregistered operation"), "operation in error");
}

void preserves_tree_order_duplicate_attributes_and_encoded_values() {
    const auto grandchild = bytes_element("condition", {}, {});
    const auto first = bytes_element("expression", {{"op", "and", 0, 0}}, {grandchild});
    const auto second = bytes_element("behaviour", {{"value", "0", 0x80000000u, 2}, {"value", "1", 0x7fc00001u, 0}}, {});
    const auto bytes = bytes_element("state", {{"name", "Root", 0, 0}}, {first, second});
    const auto graph = StateGraph::decode(bytes);
    std::vector<std::string> tags;
    for (const auto& e : graph.elements) tags.push_back(e.tag);
    require(tags == std::vector<std::string>{"state", "expression", "condition", "behaviour"}, "preorder tags");
    require(graph.elements[0].children == std::vector<std::size_t>{1, 3}, "root children");
    require(graph.elements[1].children == std::vector<std::size_t>{2}, "expression children");
    require(graph.elements[3].attributes[0].float_bits == 0x80000000u, "negative zero word");
    require(graph.elements[3].attributes[0].boolean_byte == 2, "byte 2");
    require(graph.elements[3].attributes[1].float_bits == 0x7fc00001u, "NaN payload");
    require(graph.elements[3].attributes[1].text == "1", "duplicate retained");
    for (std::size_t i = 1; i < graph.elements.size(); ++i)
        require(graph.elements[i - 1].source_offset < graph.elements[i].source_offset, "increasing offsets");
    require(graph.encode() == bytes, "re-encode is byte exact");
}

void rejects_truncation_and_trailing_data_without_partial_graph() {
    const auto bytes = bytes_element("state", {{"name", "Root", 0, 0}}, {bytes_element("behaviour", {}, {})});
    for (std::size_t end = 0; end < bytes.size(); ++end)
        expect_throw<GraphError>([&] { StateGraph::decode(std::span(bytes).first(end)); }, "truncation at " + std::to_string(end));
    auto extra = bytes;
    extra.push_back(0);
    require(contains(expect_throw<GraphError>([&] { StateGraph::decode(extra); }, "trailing"), "trailing"), "trailing message");
    const std::uint8_t excessive[] = {'s', 't', 'a', 't', 'e', 0, 0xff, 0xff, 0xff, 0xff};
    expect_throw<GraphError>([&] { StateGraph::decode(excessive); }, "excessive count");
    const std::uint8_t bad_utf8[] = {0xC0, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    require(contains(expect_throw<GraphError>([&] { StateGraph::decode(bad_utf8); }, "utf8"), "non-UTF-8 string"), "utf8 refused");
}

// ---------------------------------------------------------------- skate-core activation
struct ValueHost final : ConditionHost {
    std::vector<std::uint32_t> values;
    std::vector<ConditionId> calls;
    std::uint32_t condition_activation(ConditionId condition, const Frame&) override {
        calls.push_back(condition);
        return values.at(condition);
    }
};

ActivationProgram program(std::uint32_t operator_kind, std::vector<Condition> conditions) {
    ActivationProgram p;
    p.state_expressions = {0};
    Expression e{operator_kind, {}};
    for (std::size_t i = 0; i < conditions.size(); ++i) e.children.push_back({ChildKind::Condition, i});
    p.expressions = {e};
    p.conditions = std::move(conditions);
    return p;
}

void excluded_conditions_do_not_participate_and_all_excluded_is_true() {
    const auto graph = program(1, {{false, 1}, {true, 2}});
    ValueHost host;
    host.values = {0, 0};
    require(graph.node_activation({NodeIdKind::State, 0}, 1, Frame{}, host), "all excluded is true");
    require(host.calls.empty(), "excluded leaves never run");
}

void included_false_condition_controls_result_and_or_short_circuits() {
    const auto graph = program(2, {{true, 1}, {true, 1}});
    ValueHost host;
    host.values = {1, 0};
    require(graph.node_activation({NodeIdKind::State, 0}, 1, Frame{}, host), "or true");
    require(host.calls == std::vector<ConditionId>{0}, "or short-circuits");
    host.values[0] = 0;
    host.calls.clear();
    require(!graph.node_activation({NodeIdKind::State, 0}, 1, Frame{}, host), "or false");
    require(host.calls == std::vector<ConditionId>{0, 1}, "both evaluated");
}

void nodes_without_expressions_are_active() {
    ActivationProgram graph;
    graph.state_expressions = {std::nullopt};
    graph.transition_expressions = {std::nullopt};
    ValueHost host;
    require(graph.node_activation({NodeIdKind::State, 0}, 1, Frame{}, host), "state");
    require(graph.node_activation({NodeIdKind::Transition, 0}, 2, Frame{}, host), "transition");
}

// Additional: 82C12508 details verified in the listing.
void expression_operator_listing_details() {
    std::uint8_t excluded = 7;
    const ExpressionChild never = [](std::size_t, std::uint8_t&) -> std::uint32_t { throw std::runtime_error("called"); };
    require(evaluate_operator(4, 1, excluded, never) == 1 && excluded == 7, "operator > 3 returns 1, excluded untouched");
    // OR keeps the full child word; AND reduces to the byte conjunction.
    const ExpressionChild word = [](std::size_t, std::uint8_t& ex) -> std::uint32_t { ex = 0; return 0x100u | 0x01u; };
    require(evaluate_operator(2, 1, excluded, word) == 0x101u && excluded == 0, "OR full word");
    require(evaluate_operator(1, 1, excluded, word) == 1u, "AND byte");
    const ExpressionChild high_only = [](std::size_t, std::uint8_t& ex) -> std::uint32_t { ex = 0; return 0x100u; };
    require(evaluate_operator(0, 1, excluded, high_only) == 0u, "operator 0 is AND; byte of 0x100 is false");
    // OR stops only when the low byte is nonzero.
    unsigned calls = 0;
    const ExpressionChild counted = [&](std::size_t, std::uint8_t& ex) -> std::uint32_t { ++calls; ex = 0; return 0x100u; };
    evaluate_operator(2, 3, excluded, counted);
    require(calls == 3, "OR continues while low byte is zero");
    // NOT: excluded child -> 1 with the child's excluded byte.
    const ExpressionChild skip = [](std::size_t, std::uint8_t& ex) -> std::uint32_t { ex = 1; return 0; };
    require(evaluate_operator(3, 1, excluded, skip) == 1 && excluded == 1, "NOT excluded");
    const ExpressionChild zero = [](std::size_t, std::uint8_t& ex) -> std::uint32_t { ex = 0; return 0x200u; };
    require(evaluate_operator(3, 1, excluded, zero) == 1 && excluded == 0, "NOT of byte zero");
    expect_throw<GraphError>([&] { evaluate_operator(3, 0, excluded, never); }, "empty NOT");
    require(parse_operator("and") == 1 && parse_operator("or") == 2 && parse_operator("not") == 3 && parse_operator("AND") == 0
                && parse_operator(std::nullopt) == 0,
            "ParseOperator");
}

// ---------------------------------------------------------------- skate-core controller
struct LogHost final : ControllerHost {
    std::vector<std::string> log;
    std::vector<std::uint32_t> values; // condition results
    std::uint32_t next{100};
    std::uint32_t condition_activation(ConditionId c, const Frame&) override {
        log.push_back("cond:" + std::to_string(c));
        return values.at(c);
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

void end_all_behaviors_uses_reverse_order_and_instance_context() {
    Controller controller(0, ControllerSemantics::Reference);
    controller.active = {{4, 40}, {7, 70}};
    LogHost host;
    controller.end_all_behaviors(host);
    require(host.log == std::vector<std::string>{"end:7:70:", "release:70", "end:4:40:", "release:40"}, "reverse End then release");
    require(controller.active.empty(), "active cleared");
}

// Root(0){ A(1){A1(2)}, B(3) }. Transition A->B guarded by condition 0 (precond),
// state A sustained by condition 1 (sustain). Behaviours: one on A, one on A1,
// one on B; a hook on the transition.
Program small_program() {
    Program p;
    p.topology.states = {
        State{std::nullopt, true, true, 1, std::nullopt, {1, 3}, {}},
        State{0, true, true, 1, std::nullopt, {2}, {0}},
        State{1, true, true, 1, std::nullopt, {}, {}},
        State{0, true, true, 1, std::nullopt, {}, {}},
    };
    p.topology.transitions = {Transition{true, 3, 0}};
    p.root = 0;
    p.activation.state_expressions = {std::nullopt, 1, std::nullopt, std::nullopt};
    p.activation.transition_expressions = {0};
    p.activation.expressions = {Expression{1, {{ChildKind::Condition, 0}}}, Expression{1, {{ChildKind::Condition, 1}}}};
    p.activation.conditions = {Condition{true, 1}, Condition{true, 2}};
    p.behaviors = {Behavior{1, true}, Behavior{2, true}, Behavior{3, true}};
    p.state_behaviors = {{}, {0}, {1}, {2}};
    p.transition_hooks = {{0}};
    return p;
}

void controller_tick_order_and_state_times() {
    const auto p = small_program();
    Controller controller(p.topology.states.size(), ControllerSemantics::Reference);
    LogHost host;
    host.values = {0, 1};
    const float quarter = 0.25f;
    controller.update(p, quarter, host);
    // Initial descent: Root uses mask 1, so A's sustain-only condition is excluded.
    require(controller.frame.current == std::optional<StateId>(2), "initial leaf A1");
    require(host.log == std::vector<std::string>{"alloc:0", "begin:0:100:000-", "alloc:1", "begin:1:101:000-", "update:0:100",
                                                 "update:1:101"},
            "enter root-to-leaf, Begin after all timers exist, then Update");
    host.log.clear();
    controller.update(p, quarter, host);
    // Transition A->B not taken (cond 0 false); A retained via interruptible
    // re-descent with sustain mask: A's condition (mask 2) is evaluated.
    require(controller.frame.current == std::optional<StateId>(2), "retained");
    require(host.log == std::vector<std::string>{"cond:0", "cond:1", "update:0:100", "update:1:101"}, "sustain evaluated");
    host.log.clear();
    host.values = {1, 1};
    controller.update(p, quarter, host);
    require(controller.frame.current == std::optional<StateId>(3) && controller.frame.last == std::optional<StateId>(2), "to B");
    // End sees the final incremented times (0 + 0.25 + 0.25 -> 2); erasure
    // follows End; hook sees erased old and not-yet-created new timers.
    require(host.log == std::vector<std::string>{"cond:0", "end:1:101:222-", "release:101", "end:0:100:222-", "release:100",
                                                 "hook:0:2---", "alloc:2", "begin:2:102:2--0", "update:2:102"},
            "exit reverse, hook, enter");
}

void selection_priorities_and_interruptibility() {
    // Root(0){ S(1), T2(2), T3(3) }, S has transitions to T2 (low) and T3 (urgent).
    Topology t;
    t.states = {State{std::nullopt, true, true, 1, std::nullopt, {1, 2, 3}, {}},
                State{0, true, true, 0, std::nullopt, {}, {0, 1}},
                State{0, true, true, 1, std::nullopt, {}, {}},
                State{0, true, true, 1, std::nullopt, {}, {}}};
    t.transitions = {Transition{true, 2, 0}, Transition{true, 3, 3}};
    std::vector<std::pair<NodeId, std::uint32_t>> calls;
    const Activate all = [&](NodeId n, std::uint32_t m) { calls.emplace_back(n, m); return true; };
    std::optional<StateId> target;
    const Selection selection{t, 0, StateId{1}};
    require(selection.next(target, all) == std::optional<TransitionId>(1) && target == std::optional<StateId>(3), "urgent first");
    // With every transition refused, a non-interruptible state is retained
    // when its ancestor chain is active under the sustain mask.
    const Activate refuse_transitions = [&](NodeId n, std::uint32_t) { return n.kind == NodeIdKind::State; };
    target.reset();
    require(!selection.next(target, refuse_transitions) && target == std::optional<StateId>(1), "retained non-interruptible");
    // Unrecognized interruptibility leaves the output slot untouched.
    t.states[1].interruptibility = 9;
    target = StateId{42};
    require(!selection.next(target, refuse_transitions) && target == std::optional<StateId>(42), "slot untouched");
    // A disabled target state is skipped without evaluating the transition.
    t.states[1].interruptibility = 1;
    t.states[3].enabled = false;
    calls.clear();
    target.reset();
    require(selection.next(target, all) == std::optional<TransitionId>(0) && target == std::optional<StateId>(2), "skip disabled");
    for (const auto& [node, mask] : calls) require(!(node.kind == NodeIdKind::Transition && node.index == 1), "not evaluated");
}

// ---------------------------------------------------------------- intents
void constant_keeps_begin_value_for_one_frame_then_removes() {
    ConstMgIntent intent(2.5f, false);
    require(intent.begin() == IntentMutation::set(2.5f), "begin");
    require(intent.update() == IntentMutation::none(), "first update keeps");
    require(intent.update() == IntentMutation::remove(), "then removes");
}
void constant_on_update_does_not_republish() {
    ConstMgIntent intent(-1.0f, true);
    require(intent.begin() == IntentMutation::set(-1.0f), "begin");
    require(intent.update() == IntentMutation::none(), "keep");
    require(intent.update() == IntentMutation::none(), "keep");
}
void constant_end_removes_without_changing_instance_state() {
    ConstMgIntent intent(2.5f, false);
    intent.begin();
    const auto previous = intent;
    require(intent.end() == IntentMutation::remove(), "end removes");
    require(intent == previous, "state unchanged");
}
void time_uses_presence_and_accumulates_instance_clock() {
    TimeMgIntent intent;
    require(intent.update(0.0f, 0.25f) == IntentMutation::set(0.25f), "presence advances");
    require(intent.update(99.0f, 0.5f) == IntentMutation::set(0.75f), "amplitude ignored");
    require(intent.update(std::nullopt, 0.5f) == IntentMutation::remove(), "absent removes");
    require(intent.elapsed == 0.0f, "absent resets");
}
void time_end_removes_without_resetting_instance_clock() {
    TimeMgIntent intent;
    require(intent.update(0.0f, 0.25f) == IntentMutation::set(0.25f), "advance");
    require(intent.end() == IntentMutation::remove(), "end");
    require(intent.elapsed == 0.25f, "clock kept");
}

NumericCondition numeric(Comparison comparison, float threshold) { return {comparison, threshold, false}; }

void comparison_preserves_presence_and_unordered_branch_semantics() {
    const auto none = numeric(Comparison::None, 0.0f);
    // HasAGIntent 82BA0EA8 presence-only form over the intent map.
    IntentMap intents;
    const auto has = [&](std::string_view name, NumericCondition n) {
        const auto value = intents.get(name);
        return value && (n.comparison == Comparison::None || n.matches(*value));
    };
    require(!has("Pushing", none), "absent");
    intents.insert("Pushing", 0.0f);
    require(has("Pushing", none), "present");
    require(!none.matches(0.0f), "None never matches");
    require(numeric(Comparison::GreaterAbsolute, 0.5f).matches(-0.75f), "greater abs");
    const float nan = std::numeric_limits<float>::quiet_NaN();
    require(numeric(Comparison::GreaterEqual, 1.0f).matches(nan), "bge unordered");
    require(numeric(Comparison::LessEqual, 1.0f).matches(nan), "ble unordered");
    require(!numeric(Comparison::Greater, 1.0f).matches(nan), "bgt unordered");
    require(!numeric(Comparison::Less, 1.0f).matches(nan), "blt unordered");
    require(numeric(Comparison::NotEqual, 1.0f).matches(nan), "bne unordered");
    require(!numeric(Comparison::Equal, 1.0f).matches(nan), "beq unordered");
    require(NumericCondition{Comparison::Less, 0.5f, true}.matches(-0.25f), "abs first");
    require(!NumericCondition{static_cast<Comparison>(8), 0.0f, false}.matches(0.0f), "ordinal > 7");
}

void numeric_constructor_precedence() {
    // Long spelling wins over short fields; unrecognized keeps Equal.
    std::vector<GraphAttribute> a{attr("less", "", 0x40000000u, 0), attr("comparison", "LessThan", 0, 0),
                                  attr("value", "", 0x3f800000u, 0), attr("abs", "", 0, 1)};
    auto n = parse_numeric_condition(Attributes(a));
    require(n.comparison == Comparison::Less && n.threshold == 1.0f && n.absolute, "long form");
    a[1].text = "Bogus";
    require(parse_numeric_condition(Attributes(a)).comparison == Comparison::Equal, "unrecognized long -> Equal");
    // Short fields in native order: greaterThanAbs precedes less.
    std::vector<GraphAttribute> s{attr("less", "", 0x40000000u, 0), attr("greaterThanAbs", "", 0x3f000000u, 0)};
    n = parse_numeric_condition(Attributes(s));
    require(n.comparison == Comparison::GreaterAbsolute && n.threshold == 0.5f && !n.absolute, "short order");
    n = parse_numeric_condition(Attributes(std::vector<GraphAttribute>{attr("", "", 0x3f800000u, 0)}));
    require(n.comparison == Comparison::None && std::bit_cast<std::uint32_t>(n.threshold) == 0, "no field: None, .rdata zero");
}

void intent_identity_follows_native_encoding() {
    IntentMap map;
    require(!map.insert("Kickflip", 1.0f), "fresh");
    // 823C3C78 folds lower case onto upper case digits (byte >= 97 -> -86).
    require(map.get("KICKFLIP") == std::optional<float>(1.0f), "case folded alias");
    require(map.insert("kickflip", 2.0f) == std::optional<float>(1.0f), "alias overwrite returns previous");
    require(map.size() == 1, "one entry");
    const std::string long_a(36, 'A'), long_b = std::string(36, 'A') + "B";
    require(intent_key(long_a) == intent_key(long_b), "36-byte limit");
    require(intent_key(std::string(35, 'A')) != intent_key(long_a), "byte 36 counts");
    require(intent_key(std::string("Ab\0cd", 5)) == intent_key("Ab"), "NUL terminates");
    require(encode_name("A") == EncodedName{11u * 79'235'168u, 0, 0, 0, 0}, "first weight 38^5");
    require(map.remove("KICKFLIP") == std::optional<float>(2.0f) && map.empty(), "remove alias");
    apply(map, "X", IntentMutation::set(3.0f));
    apply(map, "Y", IntentMutation::none());
    require(map.get("X") == std::optional<float>(3.0f) && !map.contains("Y"), "apply");
    apply(map, "x", IntentMutation::remove());
    require(map.empty(), "apply remove");
}

// Values printed by the unchanged Rust reference (key_hash/byte_hash 82B92B98,
// name_hash 82C118A0, intent_key 823C3BF8) via tools/rust_bridge_export.
// Lengths 11/12/13/23/51 cover every tail branch and the 36-byte intent limit.
void hashes_match_rust_reference_values() {
    struct Row {
        std::string_view text;
        std::uint32_t key, byte, name;
        IntentKey intent;
    };
    const Row rows[] = {
        {"", 0x00000000u, 0x82FC1624u, 0x811C9DC5u, {0, 0, 0, 0, 0, 0}},
        {"state", 0x5F91F83Du, 0x5F91F83Du, 0x5266EA90u, {0x8CBA53FAu, 0, 0, 0, 0, 0}},
        {"abcdefghijk", 0x978F2B81u, 0x978F2B81u, 0xADAA0A03u, {0x357C5C9Au, 0x52969DF6u, 0, 0, 0, 0}},
        {"abcdefghijkl", 0x0E433798u, 0x0E433798u, 0x65ADC2D5u, {0x357C5C9Au, 0x52969E0Cu, 0, 0, 0, 0}},
        {"abcdefghijklm", 0xEE05AAE8u, 0xEE05AAE8u, 0xE589B522u, {0x357C5C9Au, 0x52969E0Cu, 0x6C9FC0A0u, 0, 0, 0}},
        {"abcdefghijklmnopqrstuvw", 0xB2F40B87u, 0xB2F40B87u, 0x079ECE9Fu,
         {0x357C5C9Au, 0x52969E0Cu, 0x6FB0DF7Eu, 0x8CCB20CEu, 0, 0}},
        {"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmn_0123456789", 0x73C11639u, 0x73C11639u, 0xAE876379u,
         {0x357C5C9Au, 0x52969E0Cu, 0x6FB0DF7Eu, 0x8CCB20F0u, 0xA9CF06D4u, 0x48E332E6u}},
        {"~!x.y-z", 0x0473027Cu, 0x0473027Cu, 0xC59FA0DCu, {0xBB48575Cu, 0xAA052D80u, 0, 0, 0, 0}},
    };
    for (const auto& row : rows) {
        const std::string label(row.text);
        require(key_hash(row.text) == row.key, "key_hash " + label);
        require(byte_hash({reinterpret_cast<const std::uint8_t*>(row.text.data()), row.text.size()}) == row.byte, "byte_hash " + label);
        require(name_hash(row.text) == row.name, "name_hash " + label);
        require(intent_key(row.text) == row.intent, "intent_key " + label);
    }
}

// ---------------------------------------------------------------- skate-game graph_runtime
Binding runtime_binding() {
    Binding b;
    b.states = {BoundState{0, "root", std::nullopt, {}, {0}, {0}, 0, 1, 1, 2, 0}};
    b.transitions = {BoundTransition{1, 0, 0, 1, 3, 0, {2}}};
    b.expressions = {BoundExpression{2, 1, 1, {{NodeKind::Operation, 1}}}};
    b.operations = {
        Operation{3, {NodeKind::State, 0}, OperationKind::Behavior, "behavior", 1, std::nullopt, {6}},
        Operation{4, {NodeKind::Expression, 0}, OperationKind::Condition, "condition", 1, 3, {7, 8}},
        Operation{5, {NodeKind::Transition, 0}, OperationKind::Hook, "hook", 1, std::nullopt, {}},
    };
    b.root = 0;
    return b;
}

void preserves_topology_and_authored_operation_identity() {
    const auto compiled = CompiledGraph::from_binding(runtime_binding());
    const auto& p = compiled.program;
    require(p.root == 0, "root");
    require(p.topology.states[0].interruptibility == 2, "interruptibility");
    require(p.topology.transitions[0].target == 0 && p.topology.transitions[0].priority == 3, "transition");
    require(p.activation.state_expressions == std::vector<std::optional<ExpressionId>>{0}, "state expressions");
    require(p.activation.transition_expressions == std::vector<std::optional<ExpressionId>>{0}, "transition expressions");
    require(p.activation.expressions[0].children == std::vector<Child>{{ChildKind::Condition, 0}}, "condition child");
    require(p.activation.conditions[0].mask == 3, "mask");
    require(p.behaviors[0].owner == 0, "owner");
    require(p.state_behaviors == std::vector<std::vector<BehaviorId>>{{0}}, "state behaviours");
    require(p.transition_hooks == std::vector<std::vector<HookId>>{{0}}, "hooks");
    require(compiled.operations == OperationRemap{{0}, {1}, {2}}, "remap");
}

void refuses_an_unresolved_transition_instead_of_choosing_a_fallback() {
    auto source = runtime_binding();
    source.transitions[0].target.reset();
    try {
        CompiledGraph::from_binding(source);
    } catch (const GraphCompileError& e) {
        require(e.detail() == GraphCompileError::Detail{GraphCompileError::Kind::UnresolvedTransitionTarget, 0, 0, nullptr, {}},
                "UnresolvedTransitionTarget{0}");
        require(std::string(e.what()) == "stock graph transition 0 has no resolved target", "message");
        return;
    }
    throw std::runtime_error("unresolved transition compiled");
}

// ---------------------------------------------------------------- registration interface
struct Recorder {
    std::vector<std::string> log;
};
struct RecBehaviour final : BehaviourNode {
    Recorder& r;
    std::string name;
    std::vector<std::string> params;
    RecBehaviour(Recorder& recorder, std::string n) : r(recorder), name(std::move(n)) {}
    void add_parameter(const Attributes& p) override { params.emplace_back(p.text("name").value_or("")); }
    void allocate(std::uint32_t i, const Frame&) override { r.log.push_back("alloc:" + name + ":" + std::to_string(i)); }
    void begin(const Context& c, const Frame&) override { r.log.push_back("begin:" + name + ":" + std::to_string(c[2])); }
    void update(const Context& c, const Frame&) override { r.log.push_back("update:" + name + ":" + std::to_string(c[2])); }
    void end(const Context& c, const Frame&) override { r.log.push_back("end:" + name + ":" + std::to_string(c[2])); }
    void release(std::uint32_t i) override { r.log.push_back("release:" + name + ":" + std::to_string(i)); }
};
struct RecCondition final : ConditionNode {
    Recorder& r;
    std::string name;
    std::uint32_t& value;
    RecCondition(Recorder& recorder, std::string n, std::uint32_t& v) : r(recorder), name(std::move(n)), value(v) {}
    std::uint32_t activation(const Frame&) override { r.log.push_back("cond:" + name); return value; }
};
struct RecHook final : HookNode {
    Recorder& r;
    explicit RecHook(Recorder& recorder) : r(recorder) {}
    void fire(const Frame&) override { r.log.push_back("hook"); }
};

LoadedGraph synthetic_loaded() {
    // Root{ Idle{Wait behaviour; transition -> Go when Ready (+hook Clap)}, Go{Run behaviour(param speed)} }
    const auto c = [](std::string n) { return Rec{"name", std::move(n), 0, 0}; };
    const auto bytes = bytes_element("state", {c("Root")}, {
        bytes_element("state", {c("Idle")}, {
            bytes_element("behaviour", {c("Wait")}, {}),
            bytes_element("transition", {{"target", "Go", 0, 0}}, {
                bytes_element("expression", {{"op", "and", 0, 0}}, {bytes_element("condition", {c("Ready")}, {})}),
                bytes_element("hook", {c("Clap")}, {}),
            }),
        }),
        bytes_element("state", {c("Go")}, {bytes_element("behaviour", {c("Run")}, {bytes_element("param", {c("speed")}, {})})}),
    });
    LoadedGraph g;
    g.source = StateGraph::decode(bytes);
    g.binding = Binding::from_graph(g.source);
    g.runtime = CompiledGraph::from_binding(g.binding);
    return g;
}

void registration_lists_every_missing_name_before_construction() {
    const auto g = synthetic_loaded();
    Recorder r;
    OperationRegistry registry;
    unsigned constructed = 0;
    registry.register_behaviour("Wait", [&](const OperationDefinition&) { ++constructed; return std::make_unique<RecBehaviour>(r, "Wait"); });
    try {
        RegisteredGraph graph(g, registry, ControllerSemantics::Reference);
        throw std::runtime_error("unregistered names accepted");
    } catch (const UnregisteredOperationsError& e) {
        const auto& m = e.missing();
        require(m.size() == 3, "three missing names");
        require(m[0].kind == OperationKind::Condition && m[0].name == "Ready", "first-use order: condition Ready");
        require(m[1].kind == OperationKind::Hook && m[1].name == "Clap", "hook Clap");
        require(m[2].kind == OperationKind::Behavior && m[2].name == "Run" && m[2].count == 1, "behaviour Run");
        require(contains(e.what(), "behaviour `Run` x1"), "message lists names");
    }
    require(constructed == 0, "nothing constructed before the check");
    expect_throw<GraphError>([&] { registry.register_behaviour("Wait", [&](const OperationDefinition&) { return std::make_unique<RecBehaviour>(r, "x"); }); },
                             "duplicate registration");
}

void registered_graph_runs_through_named_operations() {
    const auto g = synthetic_loaded();
    Recorder r;
    std::uint32_t ready = 0;
    std::vector<std::string> params;
    OperationRegistry registry;
    std::optional<std::size_t> wait_state;
    registry.register_behaviour("Wait", [&](const OperationDefinition& d) {
        wait_state = d.containing_state;
        return std::make_unique<RecBehaviour>(r, "Wait");
    });
    RecBehaviour* run = nullptr;
    registry.register_behaviour("Run", [&](const OperationDefinition&) { auto p = std::make_unique<RecBehaviour>(r, "Run"); run = p.get(); return p; });
    std::optional<std::size_t> ready_state;
    registry.register_condition("Ready", [&](const OperationDefinition& d) {
        ready_state = d.containing_state;
        require(d.bound.condition_mask == std::optional<std::uint32_t>(1), "mask visible to factory");
        return std::make_unique<RecCondition>(r, "Ready", ready);
    });
    registry.register_hook("Clap", [&](const OperationDefinition&) { return std::make_unique<RecHook>(r); });
    RegisteredGraph graph(g, registry, ControllerSemantics::Reference);
    require(run && run->params == std::vector<std::string>{"speed"}, "params in authored order");
    require(wait_state == std::optional<std::size_t>(1) && ready_state == std::optional<std::size_t>(1), "containing state 82C11B88");
    graph.update(0.5f);
    graph.update(0.5f);
    ready = 1;
    graph.update(0.5f);
    graph.end_all_behaviors();
    require(r.log == std::vector<std::string>{"alloc:Wait:1", "begin:Wait:1", "update:Wait:1", "cond:Ready", "update:Wait:1",
                                              "cond:Ready", "end:Wait:1", "release:Wait:1", "hook", "alloc:Run:2", "begin:Run:2",
                                              "update:Run:2", "end:Run:2", "release:Run:2"},
            "named dispatch order");
    require(graph.frame().current == std::optional<StateId>(2) && graph.frame().state_times[2] == 0.0f, "in Go");
    // A behaviour without a parameter handler refuses an authored param.
    OperationRegistry strict;
    strict.register_behaviour("Wait", [&](const OperationDefinition&) { return std::make_unique<RecBehaviour>(r, "Wait"); });
    struct NoParams final : BehaviourNode {
        void allocate(std::uint32_t, const Frame&) override {}
        void begin(const Context&, const Frame&) override {}
        void update(const Context&, const Frame&) override {}
        void end(const Context&, const Frame&) override {}
        void release(std::uint32_t) override {}
    };
    strict.register_behaviour("Run", [](const OperationDefinition&) { return std::make_unique<NoParams>(); });
    strict.register_condition("Ready", [&](const OperationDefinition&) { return std::make_unique<RecCondition>(r, "Ready", ready); });
    strict.register_hook("Clap", [&](const OperationDefinition&) { return std::make_unique<RecHook>(r); });
    const auto error = expect_throw<GraphError>([&] { RegisteredGraph refused(g, strict); }, "param refused");
    require(contains(error, "behaviour `Run`: operation does not accept `param` children"), "param refusal located");
}

} // namespace

int main() {
    const std::pair<const char*, void (*)()> tests[] = {
        {"binary_attributes_keep_first_record_and_separate_native_encodings", binary_attributes_keep_first_record_and_separate_native_encodings},
        {"constructor_flags_priorities_expressions_and_target_resolution", constructor_flags_priorities_expressions_and_target_resolution},
        {"condition_masks_match_tu3_parse_mask_ordinals", condition_masks_match_tu3_parse_mask_ordinals},
        {"missing_native_operations_and_invalid_ancestry_are_explicit", missing_native_operations_and_invalid_ancestry_are_explicit},
        {"factory_receives_complete_operation_then_ordered_typed_parameters", factory_receives_complete_operation_then_ordered_typed_parameters},
        {"missing_registration_is_a_source_located_error", missing_registration_is_a_source_located_error},
        {"preserves_tree_order_duplicate_attributes_and_encoded_values", preserves_tree_order_duplicate_attributes_and_encoded_values},
        {"rejects_truncation_and_trailing_data_without_partial_graph", rejects_truncation_and_trailing_data_without_partial_graph},
        {"excluded_conditions_do_not_participate_and_all_excluded_is_true", excluded_conditions_do_not_participate_and_all_excluded_is_true},
        {"included_false_condition_controls_result_and_or_short_circuits", included_false_condition_controls_result_and_or_short_circuits},
        {"nodes_without_expressions_are_active", nodes_without_expressions_are_active},
        {"expression_operator_listing_details", expression_operator_listing_details},
        {"end_all_behaviors_uses_reverse_order_and_instance_context", end_all_behaviors_uses_reverse_order_and_instance_context},
        {"controller_tick_order_and_state_times", controller_tick_order_and_state_times},
        {"selection_priorities_and_interruptibility", selection_priorities_and_interruptibility},
        {"constant_keeps_begin_value_for_one_frame_then_removes", constant_keeps_begin_value_for_one_frame_then_removes},
        {"constant_on_update_does_not_republish", constant_on_update_does_not_republish},
        {"constant_end_removes_without_changing_instance_state", constant_end_removes_without_changing_instance_state},
        {"time_uses_presence_and_accumulates_instance_clock", time_uses_presence_and_accumulates_instance_clock},
        {"time_end_removes_without_resetting_instance_clock", time_end_removes_without_resetting_instance_clock},
        {"comparison_preserves_presence_and_unordered_branch_semantics", comparison_preserves_presence_and_unordered_branch_semantics},
        {"numeric_constructor_precedence", numeric_constructor_precedence},
        {"intent_identity_follows_native_encoding", intent_identity_follows_native_encoding},
        {"hashes_match_rust_reference_values", hashes_match_rust_reference_values},
        {"preserves_topology_and_authored_operation_identity", preserves_topology_and_authored_operation_identity},
        {"refuses_an_unresolved_transition_instead_of_choosing_a_fallback", refuses_an_unresolved_transition_instead_of_choosing_a_fallback},
        {"registration_lists_every_missing_name_before_construction", registration_lists_every_missing_name_before_construction},
        {"registered_graph_runs_through_named_operations", registered_graph_runs_through_named_operations},
    };
    int failures = 0;
    for (const auto& [name, test] : tests) {
        try {
            test();
        } catch (const std::exception& e) {
            ++failures;
            std::cerr << "FAIL " << name << ": " << e.what() << "\n";
        }
    }
    std::cout << (failures ? "FAILED " : "ok ") << std::size(tests) - static_cast<std::size_t>(failures) << "/" << std::size(tests)
              << " tests, " << checks << " checks\n";
    return failures ? 1 : 0;
}
