#pragma once
// Recovered generic TU3 graph runtime: expression operators, masked
// activation, dynamic-controller state selection and the controller tick.
// Stock topology is supplied as data (graph_compile.hpp); concrete behaviours
// and conditions are owned by the host. Port of the Rust reference
// skate-core `graph/{expression,activation,selection,controller}.rs`.
//
// Provenance (TU3 listing checks in this port):
//   VERIFIED  ExpressionOperator::GetActivationMasked 82C12508
//   VERIFIED  Condition::GetActivationMasked 82C12D48
//   VERIFIED  Node::GetActivation 82C14C28 (null expression -> active)
//   VERIFIED  GetNextState 82C140D8 (initial descent; priorities 3,2,1,0)
//   VERIFIED  82C14248 retained path (ordinal 0: keep current if its chain
//             holds under mask 2, else root re-descent; 2: interrupt ancestor
//             chain/descent, then root; >= 3: output slot untouched)
//   RECOVERED per reference: ParseOperator 82C12438,
//             82C14710 descent, SearchTransitions 82C14810, ValidTarget
//             82C14978, 82C16B88 ancestor chain, controller 82C13260,
//             lists 82C13A00/82C122E8/82C12260, Enter 82C13B20, Exit 82C13E58,
//             EndAllBehaviours 82C13498.
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace skate3::anim::graph {

// ---------------------------------------------------------------- semantics
// Which TU3 controller the runtime reproduces (research/private/tu3/symbols/
// audit/REPORT.md, sections 3-4).
//   Reference     DynamicHierarchicalController (82C13260 family) as ported
//                 from the Rust reference. Every Rust parity test uses it.
//   Tu3Generated  GenUtil::TemplateHC<HCDelegate_{Action,Motion}Graph_OnBoard>
//                 (Update 8241C078 / 8241C5D8), which AbstractHierarchical-
//                 Controller::Create 82413C90 instantiates for the skater once
//                 SkaterManager::InitPlayer 82598B30 enables the generated
//                 graphs. VERIFIED differences implemented here:
//                   D1 a transition whose target is the current state also
//                      exits/re-enters the target's parent (UpdateLists
//                      82422360 / 82421C10, FindCommonAncestors 8242A4D0);
//                   D2 one evaluation per condition instance per Update
//                      (cache cleared at Update start, ctrl+0x368 / +0x300);
//                   D3 instances shared by (name, attributes, mask);
//                   D4 condition children before nested expressions;
//                   D5 IsPushOffEnabled = 1, IsInDebugAnimationsMode = 0,
//                      IsInLocomotion = 0, never evaluated;
//                   D6 entering states: time = 0 then that state's Begins,
//                      state by state (UpdateEnterStates 824226D8);
//                   D7 Context word 2 stays set after Update (see
//                      Controller::context_instance);
//                   EvaluateState 8242DC80 ordinal >= 3 selects no state.
enum class ControllerSemantics : std::uint8_t { Reference, Tu3Generated };

using StateId = std::size_t;
using TransitionId = std::size_t;
using ConditionId = std::size_t;
using ExpressionId = std::size_t;
using BehaviorId = std::size_t;
using HookId = std::size_t;

// ---------------------------------------------------------------- expression
// ParseOperator 82C12438: case-sensitive strings, zero for missing/unknown.
// 1=and, 2=or, 3=not. Operator 0 evaluates as AND (82C12508 jump table).
std::uint32_t parse_operator(std::optional<std::string_view> name);

// ExpressionOperator::GetActivationMasked 82C12508. Excluded children do not
// participate in AND/OR/NOT; evaluation is lazy and in child order, because
// condition operations may read or modify their own instance state.
// `child(index, excluded)` receives the initially-true excluded byte and
// returns the native result word. Operators above 3 return 1 and leave the
// caller's excluded byte untouched. NOT requires a first child: the native
// reads child[0] unconditionally, so an empty NOT throws GraphError here.
using ExpressionChild = std::function<std::uint32_t(std::size_t, std::uint8_t&)>;
std::uint32_t evaluate_operator(std::uint32_t operator_kind, std::size_t child_count, std::uint8_t& excluded,
                                const ExpressionChild& child);

// ---------------------------------------------------------------- controller frame
struct Frame {
    float dt{};
    std::optional<StateId> current;
    std::optional<StateId> last;
    // Missing entries correspond to absent native state-time map entries.
    std::vector<std::optional<float>> state_times;
};

// ---------------------------------------------------------------- activation
enum class NodeIdKind : std::uint8_t { State, Transition };
struct NodeId {
    NodeIdKind kind{};
    std::size_t index{};
    bool operator==(const NodeId&) const = default;
};

enum class ChildKind : std::uint8_t { Expression, Condition };
struct Child {
    ChildKind kind{};
    std::size_t index{};
    bool operator==(const Child&) const = default;
};

struct Expression {
    std::uint32_t operator_kind{};
    // Native child vector order. Evaluation is lazy, so this order is visible.
    std::vector<Child> children;
};

struct Condition {
    bool enabled{};
    // Parsed CondMask bits from the stock condition's `mask` attribute.
    std::uint32_t mask{};
};

// Concrete condition implementations are registered by the host. The graph
// runtime decides whether they run; the host only evaluates an included leaf
// and returns the native result word (low byte is the AND truth value; OR
// propagates the full word).
class ConditionHost {
public:
    virtual ~ConditionHost() = default;
    virtual std::uint32_t condition_activation(ConditionId condition, const Frame& frame) = 0;
};

// Tu3Generated condition-result cache: TemplateHC mActive/mValues bitsets
// (MotionGraph ctrl+0x368, 18+18 words; ActionGraph ctrl+0x300, 6+6 words),
// one entry per shared condition instance. Cleared at the start of every
// Update (8241C5D8 / 8241C078), in Init (823E77B8 / 823D2978) and Reload.
class ConditionCache {
public:
    void clear() { entries_.assign(entries_.size(), 0); }
    std::optional<bool> get(std::size_t instance) const {
        if (instance >= entries_.size() || entries_[instance] == 0) return std::nullopt;
        return entries_[instance] == 2;
    }
    void set(std::size_t instance, bool value) {
        if (instance >= entries_.size()) entries_.resize(instance + 1, 0);
        entries_[instance] = value ? 2 : 1;
    }
    // Host condition calls since the last clear (diagnostic).
    std::size_t host_evaluations{};

private:
    std::vector<std::uint8_t> entries_; // 0 = not evaluated this Update, 1 = false, 2 = true
};

struct ActivationProgram {
    std::vector<std::optional<ExpressionId>> state_expressions;
    std::vector<std::optional<ExpressionId>> transition_expressions;
    std::vector<Expression> expressions;
    std::vector<Condition> conditions;

    // ---- Tu3Generated data (CompiledGraph::from_binding(binding, source)).
    // ConditionId -> shared instance k. TU3 instance k is the k-th distinct
    // (name, attribute texts without name/mask sorted by key, parsed mask) in
    // stock preorder (VERIFIED against kConditions 822CC858 x571 and 82266678
    // x172). Empty: every condition is its own instance.
    std::vector<std::size_t> condition_instances;
    // Instance -> value the generator hard-wired (D5); never evaluated.
    std::vector<std::optional<bool>> instance_constants;
    // Per expression: child evaluation order of EvaluateExpression<1>/<2>
    // (823E7878/82400F80, 823D2A38/823D9988): condition children first, then
    // nested expressions, each in authored order (VERIFIED for every stock
    // expression and mask). Empty: derived from `expressions` on the fly.
    std::vector<std::vector<std::size_t>> generated_child_order;

    // Complete Node::GetActivation boundary (82C14C28), with the caller's mask
    // (1 = precondition, 2 = sustain; a condition is included when its
    // authored mask intersects it).
    bool node_activation(NodeId node, std::uint32_t mask, const Frame& frame, ConditionHost& host) const;

    // Tu3Generated: EvaluateExpression<mask> (null expression -> active).
    // Exclusion, NOT/AND/OR and short-circuiting as above, but children in
    // generated_child_order, condition results read from `cache` when this
    // Update already evaluated the instance, folded instances never reach the
    // host. The first evaluation of an instance calls the host with that use's
    // own ConditionId (TU3 stores the evaluating state into cond+0x10 before
    // each call, so the use's containing state is the condition's parent).
    // Its byte is the result (clrlwi r3,24); only bit 0 is cached (insrwi 1).
    bool node_activation(NodeId node, std::uint32_t mask, const Frame& frame, ConditionHost& host,
                         ConditionCache& cache) const;

    std::size_t condition_instance(ConditionId id) const {
        return id < condition_instances.size() ? condition_instances[id] : id;
    }

private:
    std::uint32_t expression_activation(ExpressionId id, std::uint32_t mask, const Frame& frame, std::uint8_t& excluded,
                                        ConditionHost& host) const;
    std::uint32_t condition_activation(ConditionId id, std::uint32_t mask, const Frame& frame, std::uint8_t& excluded,
                                       ConditionHost& host) const;
    std::uint32_t generated_expression(ExpressionId id, std::uint32_t mask, const Frame& frame, std::uint8_t& excluded,
                                       ConditionHost& host, ConditionCache& cache) const;
    std::uint32_t generated_condition(ConditionId id, std::uint32_t mask, const Frame& frame, std::uint8_t& excluded,
                                      ConditionHost& host, ConditionCache& cache) const;
};

// Fill the Tu3Generated fields of `activation`: keys[c] is the instance key of
// ConditionId c (identity including the parsed mask; equal keys share one
// instance, numbered by first occurrence) and folded[c] its generator
// constant, if any. Also derives generated_child_order.
void assign_generated_instances(ActivationProgram& activation, const std::vector<std::string>& keys,
                                const std::vector<std::optional<bool>>& folded);

// ---------------------------------------------------------------- selection
struct State {
    std::optional<StateId> parent;
    bool enabled{};
    bool active{};
    // Native state+36: 0=false, 1=true, 2=resolved ancestor name.
    std::uint32_t interruptibility{};
    std::optional<StateId> interrupt_ancestor;
    std::vector<StateId> children;
    std::vector<TransitionId> transitions;
};

struct Transition {
    bool enabled{};
    StateId target{};
    std::uint32_t priority{};
};

struct Topology {
    std::vector<State> states;
    std::vector<Transition> transitions;
};

// Node::GetActivation callback with an explicit mask.
using Activate = std::function<bool(NodeId, std::uint32_t)>;

// Native dynamic-controller selection: 82C140D8 and its state-search helpers.
// Topology and flags come from loaded graph objects, never a riding state
// machine.
struct Selection {
    const Topology& graph;
    StateId root{};
    std::optional<StateId> current;
    // Tu3Generated: EvaluateState 8242DC80 returns no state for an
    // interruptibility ordinal >= 3 (Reference leaves the slot untouched).
    // Everything else in selection is identical in both controllers (VERIFIED:
    // GetNextState 8242A608, SearchTransitions 82430848, ValidTarget 82432E98,
    // Evaluate 8242DAE8, GetStateParentActivation<2> 82430988).
    ControllerSemantics semantics = ControllerSemantics::Reference;

    // Complete GetNextState 82C140D8. The output slot is explicit because an
    // unrecognized interruptibility ordinal leaves it untouched in TU3.
    // Returns the taken transition, if any.
    std::optional<TransitionId> next(std::optional<StateId>& target, const Activate& activate) const;

private:
    std::optional<StateId> descend(StateId state, std::uint32_t mask, const Activate& activate) const;
    std::optional<StateId> first_child_or_leaf(StateId state, std::uint32_t mask, const Activate& activate) const;
    std::optional<std::pair<TransitionId, StateId>> search_transitions(StateId state, std::uint32_t priority,
                                                                       const Activate& activate) const;
    bool valid_target(std::optional<StateId> current_state, StateId target, const Activate& activate) const;
    bool ancestors_active(StateId state, std::uint32_t mask, const Activate& activate) const;
    bool is_ancestor(StateId ancestor, std::optional<StateId> state) const;
};

// ---------------------------------------------------------------- controller
struct Behavior {
    StateId owner{};
    bool enabled{};
};

struct Program {
    Topology topology;
    StateId root{};
    ActivationProgram activation;
    std::vector<Behavior> behaviors;
    // State+64 vector, in authored order.
    std::vector<std::vector<BehaviorId>> state_behaviors;
    // Transition+44 vector, in authored order.
    std::vector<std::vector<HookId>> transition_hooks;
};

// The native six-word context. Pointer words are opaque handles at this
// platform-independent boundary; word 2 carries the behaviour instance.
using Context = std::array<std::uint32_t, 6>;

struct ActiveBehavior {
    BehaviorId behavior{};
    // Opaque host instance handle; zero is the native null instance.
    std::uint32_t instance{};
    bool operator==(const ActiveBehavior&) const = default;
};

// Concrete nodes run immediately. Effects of End, hooks and Begin are visible
// to subsequent calls in this tick. The host resolves context handles and owns
// instance lifetime (including external references).
class ControllerHost : public ConditionHost {
public:
    virtual Context context() const = 0;
    virtual std::uint32_t allocate(BehaviorId behavior, const Frame& frame) = 0;
    virtual void begin(BehaviorId behavior, const Context& context, const Frame& frame) = 0;
    virtual void update(BehaviorId behavior, const Context& context, const Frame& frame) = 0;
    virtual void end(BehaviorId behavior, const Context& context, const Frame& frame) = 0;
    virtual void hook(HookId hook, const Frame& frame) = 0;
    // Release the controller's instance ownership after its End callback.
    virtual void release(std::uint32_t instance) = 0;
};

// Dynamic controller 82C13260. A host exception propagates out of update()
// with the tick partially applied; the caller must treat the controller as
// failed (the reference hosts likewise abort the frame on any error).
class Controller {
public:
    explicit Controller(std::size_t state_count, ControllerSemantics semantics = ControllerSemantics::Reference);

    // One graph tick: select (82C140D8), prepare exit/enter lists (82C13A00),
    // advance live state times by dt, End exiting behaviours in reverse active
    // order (82C13E58), erase their state times, run the taken transition's
    // hooks, create entering state times, allocate+Begin entering behaviours
    // (82C13B20), then Update every active behaviour in active order.
    // Tu3Generated (TemplateHC::Update 8241C5D8): clears the condition cache
    // first, uses the generated activation, D1 lists and D6 enter order; the
    // per-state update function kStates[current]+24 updates the same active
    // behaviours in the same order (VERIFIED for all 2088 + 234 states).
    void update(const Program& program, float dt, ControllerHost& host);

    // DynamicHierarchicalController::EndAllBehaviours (82C13498). Visits
    // active behaviours in reverse order and does not alter the current state
    // or state-time map; graph reset remains a separate act. TemplateHC
    // EndAllBehaviours 8241C890 is identical.
    void end_all_behaviors(ControllerHost& host);

    ControllerSemantics semantics;
    Frame frame;
    std::vector<ActiveBehavior> active;
    // Tu3Generated per-Update condition-instance cache (D2).
    ConditionCache condition_cache;
    // D7: the generated per-state update functions write each slot's instance
    // into the controller's real Context (ctx+8, word 2) and leave the last one
    // there after Update; the dynamic controller only passes copies. Recorded
    // here after every Tu3Generated Update. Not otherwise observable through
    // this interface: ControllerHost::context() returns a value, Begin/Update/
    // End receive copies (TU3 Begin/End also copy), and condition_activation /
    // hook receive no context at all.
    std::uint32_t context_instance{};

private:
    std::pair<std::vector<StateId>, std::vector<StateId>> prepare_lists(const Program& program,
                                                                        std::optional<TransitionId> transition,
                                                                        std::optional<StateId> next);
    void exit(const Program& program, const std::vector<StateId>& exiting, ControllerHost& host);
    void enter(const Program& program, const std::vector<StateId>& entering, ControllerHost& host);
};

// Root-to-leaf state path (empty for no state).
std::vector<StateId> state_path(const Topology& graph, std::optional<StateId> state);

} // namespace skate3::anim::graph
