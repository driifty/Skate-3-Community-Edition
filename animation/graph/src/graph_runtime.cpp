// TU3 graph runtime: expression operators (82C12508), masked activation
// (82C12D48, 82C14C28), selection (82C140D8 and helpers) and the dynamic
// controller (82C13260). Port of skate-core graph/{expression,activation,
// selection,controller}.rs; provenance per function in graph_runtime.hpp.
#include "skate3/anim/graph_runtime.hpp"
#include "skate3/anim/state_graph.hpp"
#include <algorithm>
#include <map>
#include <stdexcept>

namespace skate3::anim::graph {

std::uint32_t parse_operator(std::optional<std::string_view> name) {
    if (name == "and") return 1;
    if (name == "or") return 2;
    if (name == "not") return 3;
    return 0;
}

std::uint32_t evaluate_operator(std::uint32_t operator_kind, std::size_t child_count, std::uint8_t& excluded,
                                const ExpressionChild& child) {
    if (operator_kind > 3) return 1; // Native default leaves the caller's excluded byte untouched.
    if (operator_kind == 3) {
        // 82C1255C: child[0] is read without a count check.
        if (child_count == 0) throw GraphError("stock NOT expression requires a child");
        std::uint8_t child_excluded = 1;
        const auto value = static_cast<std::uint8_t>(child(0, child_excluded));
        excluded = child_excluded;
        return child_excluded != 0 ? 1u : static_cast<std::uint32_t>(value == 0);
    }
    // Operators 0 and 1 take the AND path; 2 is OR.
    const bool is_or = operator_kind == 2;
    std::uint32_t value = is_or ? 0u : 1u;
    std::uint8_t all_excluded = 1;
    for (std::size_t index = 0; index < child_count; ++index) {
        const auto low = static_cast<std::uint8_t>(value);
        if ((is_or && low != 0) || (!is_or && low == 0)) break;
        std::uint8_t child_excluded = 1;
        const std::uint32_t result = child(index, child_excluded);
        if (child_excluded == 0) {
            all_excluded = 0;
            // OR keeps the full child word (82C126B4 mr r29,r3); AND keeps
            // the byte conjunction (82C12620..28 clrlwi/and).
            value = is_or ? result : static_cast<std::uint32_t>(static_cast<std::uint8_t>(result) & low);
        }
    }
    excluded = all_excluded;
    return all_excluded != 0 ? 1u : value;
}

// ---------------------------------------------------------------- activation

bool ActivationProgram::node_activation(NodeId node, std::uint32_t mask, const Frame& frame, ConditionHost& host) const {
    const auto& expression = node.kind == NodeIdKind::State ? state_expressions.at(node.index)
                                                            : transition_expressions.at(node.index);
    if (!expression) return true;
    std::uint8_t excluded = 1;
    const std::uint32_t result = expression_activation(*expression, mask, frame, excluded, host);
    return excluded != 0 || static_cast<std::uint8_t>(result) != 0;
}

std::uint32_t ActivationProgram::expression_activation(ExpressionId id, std::uint32_t mask, const Frame& frame,
                                                       std::uint8_t& excluded, ConditionHost& host) const {
    const auto& expression = expressions.at(id);
    return evaluate_operator(expression.operator_kind, expression.children.size(), excluded,
                             [&](std::size_t index, std::uint8_t& child_excluded) -> std::uint32_t {
                                 const Child child = expression.children[index];
                                 return child.kind == ChildKind::Expression
                                     ? expression_activation(child.index, mask, frame, child_excluded, host)
                                     : condition_activation(child.index, mask, frame, child_excluded, host);
                             });
}

// Complete Condition::GetActivationMasked gate (82C12D48).
std::uint32_t ActivationProgram::condition_activation(ConditionId id, std::uint32_t mask, const Frame& frame,
                                                      std::uint8_t& excluded, ConditionHost& host) const {
    const Condition condition = conditions.at(id);
    if (!condition.enabled || (condition.mask & mask) == 0) {
        excluded = 1;
        return 1;
    }
    const std::uint32_t result = host.condition_activation(id, frame);
    excluded = 0;
    return result;
}

// ---------------------------------------------------------------- Tu3Generated activation

bool ActivationProgram::node_activation(NodeId node, std::uint32_t mask, const Frame& frame, ConditionHost& host,
                                        ConditionCache& cache) const {
    const auto& expression = node.kind == NodeIdKind::State ? state_expressions.at(node.index)
                                                            : transition_expressions.at(node.index);
    // TemplateHC::Evaluate 8242DAE8 / SearchTransitions 82430848: expression
    // id 0xFFFF -> 1.
    if (!expression) return true;
    std::uint8_t excluded = 1;
    const std::uint32_t result = generated_expression(*expression, mask, frame, excluded, host, cache);
    return excluded != 0 || static_cast<std::uint8_t>(result) != 0;
}

std::uint32_t ActivationProgram::generated_expression(ExpressionId id, std::uint32_t mask, const Frame& frame,
                                                      std::uint8_t& excluded, ConditionHost& host,
                                                      ConditionCache& cache) const {
    const auto& expression = expressions.at(id);
    std::vector<std::size_t> derived;
    const std::vector<std::size_t>* order = id < generated_child_order.size() ? &generated_child_order[id] : nullptr;
    if (!order || order->size() != expression.children.size()) {
        for (std::size_t i = 0; i < expression.children.size(); ++i)
            if (expression.children[i].kind == ChildKind::Condition) derived.push_back(i);
        for (std::size_t i = 0; i < expression.children.size(); ++i)
            if (expression.children[i].kind == ChildKind::Expression) derived.push_back(i);
        order = &derived;
    }
    return evaluate_operator(expression.operator_kind, expression.children.size(), excluded,
                             [&](std::size_t index, std::uint8_t& child_excluded) -> std::uint32_t {
                                 const Child child = expression.children[(*order)[index]];
                                 return child.kind == ChildKind::Expression
                                     ? generated_expression(child.index, mask, frame, child_excluded, host, cache)
                                     : generated_condition(child.index, mask, frame, child_excluded, host, cache);
                             });
}

std::uint32_t ActivationProgram::generated_condition(ConditionId id, std::uint32_t mask, const Frame& frame,
                                                     std::uint8_t& excluded, ConditionHost& host,
                                                     ConditionCache& cache) const {
    // Mask exclusion is compiled into EvaluateExpression<1>/<2>; same result.
    const Condition condition = conditions.at(id);
    if (!condition.enabled || (condition.mask & mask) == 0) {
        excluded = 1;
        return 1;
    }
    excluded = 0;
    const std::size_t instance = condition_instance(id);
    // Generated case body: `if (mActive & bit) return mValues & bit;`.
    if (const auto cached = cache.get(instance)) return *cached ? 1u : 0u;
    if (instance < instance_constants.size() && instance_constants[instance]) {
        // D5: the generator stores the constant without a call.
        cache.set(instance, *instance_constants[instance]);
        return *instance_constants[instance] ? 1u : 0u;
    }
    const std::uint32_t word = host.condition_activation(id, frame);
    ++cache.host_evaluations;
    cache.set(instance, (word & 1u) != 0);
    return (word & 0xFFu) != 0 ? 1u : 0u;
}

void assign_generated_instances(ActivationProgram& activation, const std::vector<std::string>& keys,
                                const std::vector<std::optional<bool>>& folded) {
    if (keys.size() != activation.conditions.size() || folded.size() != keys.size())
        throw GraphError("generated condition identities do not match the condition table");
    std::map<std::string, std::size_t> first;
    activation.condition_instances.clear();
    activation.instance_constants.clear();
    for (std::size_t c = 0; c < keys.size(); ++c) {
        const auto [it, inserted] = first.try_emplace(keys[c], first.size());
        activation.condition_instances.push_back(it->second);
        if (inserted) activation.instance_constants.push_back(folded[c]);
    }
    activation.generated_child_order.clear();
    for (const auto& expression : activation.expressions) {
        std::vector<std::size_t> order;
        for (std::size_t i = 0; i < expression.children.size(); ++i)
            if (expression.children[i].kind == ChildKind::Condition) order.push_back(i);
        for (std::size_t i = 0; i < expression.children.size(); ++i)
            if (expression.children[i].kind == ChildKind::Expression) order.push_back(i);
        activation.generated_child_order.push_back(std::move(order));
    }
}

// ---------------------------------------------------------------- selection

std::optional<TransitionId> Selection::next(std::optional<StateId>& target, const Activate& activate) const {
    if (!current) {
        target = descend(root, 1, activate);
        return std::nullopt;
    }
    for (std::uint32_t priority = 4; priority-- > 0;) {
        if (const auto found = search_transitions(*current, priority, activate)) {
            target = found->second;
            return found->first;
        }
    }
    // Complete retained/reselected-state path 82C14248.
    const auto& state = graph.states.at(*current);
    switch (state.interruptibility) {
    case 0:
        if (ancestors_active(*current, 2, activate)) {
            target = current;
            break;
        }
        target = descend(root, 2, activate);
        break;
    case 1:
        target = descend(root, 2, activate);
        break;
    case 2: {
        if (!state.interrupt_ancestor) throw std::logic_error("native processed interrupt ancestor must resolve");
        const StateId ancestor = *state.interrupt_ancestor;
        if (ancestors_active(ancestor, 2, activate)) {
            target = descend(ancestor, 2, activate);
            if (target) return std::nullopt;
        }
        target = descend(root, 2, activate);
        break;
    }
    default:
        // Unrecognized ordinal: the dynamic 82C14248 leaves the output slot
        // untouched; TemplateHC::EvaluateState 8242DC80 returns 0xFFFF.
        if (semantics == ControllerSemantics::Tu3Generated) target.reset();
        break;
    }
    return std::nullopt;
}

// Complete 82C14710 (82C14708 is its thunk).
std::optional<StateId> Selection::descend(StateId state, std::uint32_t mask, const Activate& activate) const {
    const std::uint32_t effective_mask = mask == 2 && is_ancestor(state, current) ? 2u : 1u;
    if (!activate({NodeIdKind::State, state}, effective_mask)) return std::nullopt;
    return first_child_or_leaf(state, mask, activate);
}

std::optional<StateId> Selection::first_child_or_leaf(StateId state, std::uint32_t mask, const Activate& activate) const {
    const auto& children = graph.states.at(state).children;
    if (children.empty()) return state;
    for (const StateId child : children) {
        const auto& node = graph.states[child];
        if (node.enabled && node.active)
            if (const auto leaf = descend(child, mask, activate)) return leaf;
    }
    return std::nullopt;
}

// Complete priority-specific SearchTransitions 82C14810, leaf to root.
std::optional<std::pair<TransitionId, StateId>> Selection::search_transitions(StateId state, std::uint32_t priority,
                                                                              const Activate& activate) const {
    for (;;) {
        for (const TransitionId id : graph.states.at(state).transitions) {
            const auto& transition = graph.transitions.at(id);
            const StateId target = transition.target;
            if (transition.priority != priority || !transition.enabled || !graph.states.at(target).enabled) continue;
            if (!activate({NodeIdKind::Transition, id}, 1) || !valid_target(current, target, activate)
                || !activate({NodeIdKind::State, target}, 1))
                continue;
            if (const auto leaf = first_child_or_leaf(target, 1, activate)) return std::pair{id, *leaf};
        }
        const auto parent = graph.states[state].parent;
        if (!parent) return std::nullopt;
        state = *parent;
    }
}

// Complete ValidTarget 82C14978. Target and new ancestors use preconditions;
// a shared ancestor (other than target) and its parents use mask 2.
bool Selection::valid_target(std::optional<StateId> current_state, StateId target, const Activate& activate) const {
    std::optional<StateId> next_state = target;
    while (next_state) {
        const StateId state = *next_state;
        if (state != target && is_ancestor(state, current_state)) return ancestors_active(state, 2, activate);
        if (!activate({NodeIdKind::State, state}, 1)) return false;
        next_state = graph.states[state].parent;
    }
    return true;
}

// Complete state-parent activation chain 82C16B88 for State objects.
bool Selection::ancestors_active(StateId state, std::uint32_t mask, const Activate& activate) const {
    for (;;) {
        if (!activate({NodeIdKind::State, state}, mask)) return false;
        const auto parent = graph.states.at(state).parent;
        if (!parent) return true;
        state = *parent;
    }
}

bool Selection::is_ancestor(StateId ancestor, std::optional<StateId> state) const {
    while (state) {
        if (*state == ancestor) return true;
        state = graph.states.at(*state).parent;
    }
    return false;
}

// ---------------------------------------------------------------- controller

std::vector<StateId> state_path(const Topology& graph, std::optional<StateId> state) {
    std::vector<StateId> result;
    while (state) {
        result.push_back(*state);
        state = graph.states.at(*state).parent;
    }
    std::reverse(result.begin(), result.end());
    return result;
}

Controller::Controller(std::size_t state_count, ControllerSemantics semantics_) : semantics(semantics_) {
    frame.state_times.assign(state_count, std::nullopt);
}

void Controller::update(const Program& program, float dt, ControllerHost& host) {
    const bool generated = semantics == ControllerSemantics::Tu3Generated;
    // TemplateHC::Update 8241C5D8 / 8241C078 clears mActive before UpdateLists.
    if (generated) {
        condition_cache.clear();
        condition_cache.host_evaluations = 0;
    }
    frame.dt = dt;
    std::optional<StateId> next;
    const Selection selection{program.topology, program.root, frame.current, semantics};
    const auto transition = selection.next(next, [&](NodeId node, std::uint32_t mask) {
        return generated ? program.activation.node_activation(node, mask, frame, host, condition_cache)
                         : program.activation.node_activation(node, mask, frame, host);
    });
    const auto [exiting, entering] = prepare_lists(program, transition, next);

    for (auto& time : frame.state_times)
        if (time) *time += dt;
    exit(program, exiting, host);
    if (transition)
        for (const HookId hook : program.transition_hooks.at(*transition)) host.hook(hook, frame);
    enter(program, entering, host);
    // Tu3Generated: kStates[current]+24 (off_82292148 / off_8225FC98) updates
    // slots 0..n-1, i.e. this same active list in this order.
    for (std::size_t index = 0; index < active.size(); ++index) {
        const ActiveBehavior behavior = active[index];
        Context context = host.context();
        context[2] = behavior.instance;
        host.update(behavior.behavior, context, frame);
        if (generated) context_instance = behavior.instance;
    }
}

void Controller::end_all_behaviors(ControllerHost& host) {
    while (!active.empty()) {
        const ActiveBehavior behavior = active.back();
        Context context = host.context();
        context[2] = behavior.instance;
        host.end(behavior.behavior, context, frame);
        active.pop_back();
        host.release(behavior.instance);
    }
}

// Complete 82C13A00 / 82C122E8 / 82C12260. Explicit transitions to a current
// ancestor re-enter that ancestor, including self transitions.
std::pair<std::vector<StateId>, std::vector<StateId>> Controller::prepare_lists(const Program& program,
                                                                                std::optional<TransitionId> transition,
                                                                                std::optional<StateId> next) {
    const auto old_path = state_path(program.topology, frame.current);
    if (semantics == ControllerSemantics::Tu3Generated) {
        // TemplateHC::UpdateLists 82422360 / 82421C10 + FindCommonAncestors
        // 8242A4D0. TU3 tests whether the CURRENT state is an ancestor-or-self
        // of the target (824223E4..82422404; the dynamic 82C13A00 tests the
        // reverse). If so the bound is parent(target), else the target (no
        // transition: no bound). The common prefix keeps only states whose
        // breadth-first index is below the bound's (8242A548), which on the
        // selected path are exactly the bound's proper ancestors. Net effect
        // (D1): a transition to the current state also exits and re-enters its
        // parent; every other case matches the Reference lists. The IndexSet
        // insert that follows (824224C8 / 82421D00) writes a dead local.
        const auto next_path = state_path(program.topology, next);
        std::size_t common = 0;
        while (common < old_path.size() && common < next_path.size() && old_path[common] == next_path[common]) ++common;
        if (transition) {
            const StateId target = program.topology.transitions.at(*transition).target;
            const auto target_path = state_path(program.topology, target);
            const bool current_on_target_path =
                frame.current && std::find(target_path.begin(), target_path.end(), *frame.current) != target_path.end();
            const std::optional<StateId> bound =
                current_on_target_path ? program.topology.states.at(target).parent : std::optional<StateId>(target);
            if (bound) common = std::min(common, state_path(program.topology, bound).size() - 1);
        }
        std::vector<StateId> exiting(old_path.begin() + static_cast<std::ptrdiff_t>(common), old_path.end());
        std::vector<StateId> entering(next_path.begin() + static_cast<std::ptrdiff_t>(common), next_path.end());
        frame.last = frame.current;
        frame.current = next;
        return {std::move(exiting), std::move(entering)};
    }
    std::optional<StateId> boundary = next;
    if (transition) {
        const StateId target = program.topology.transitions.at(*transition).target;
        boundary = std::find(old_path.begin(), old_path.end(), target) != old_path.end()
            ? program.topology.states[target].parent
            : std::optional<StateId>(target);
    }
    const auto boundary_path = state_path(program.topology, boundary);
    std::size_t common = 0;
    while (common < old_path.size() && common < boundary_path.size() && old_path[common] == boundary_path[common]) ++common;
    std::vector<StateId> exiting(old_path.begin() + static_cast<std::ptrdiff_t>(common), old_path.end());
    const auto next_path = state_path(program.topology, next);
    // The common prefix is a prefix of `next` by construction (boundary is an
    // ancestor-or-self of next); slicing beyond its length mirrors the
    // reference's panic as an explicit error.
    if (common > next_path.size()) throw std::logic_error("controller boundary is not on the selected path");
    std::vector<StateId> entering(next_path.begin() + static_cast<std::ptrdiff_t>(common), next_path.end());
    frame.last = frame.current;
    frame.current = next;
    return {std::move(exiting), std::move(entering)};
}

void Controller::exit(const Program& program, const std::vector<StateId>& exiting, ControllerHost& host) {
    for (std::size_t index = active.size(); index-- > 0;) {
        const ActiveBehavior behavior = active[index];
        const StateId owner = program.behaviors.at(behavior.behavior).owner;
        if (std::find(exiting.begin(), exiting.end(), owner) == exiting.end()) continue;
        Context context = host.context();
        context[2] = behavior.instance;
        host.end(behavior.behavior, context, frame);
        active.erase(active.begin() + static_cast<std::ptrdiff_t>(index));
        host.release(behavior.instance);
    }
    // End observes the old state's final incremented time. Erasure follows
    // every End callback, before transition hooks and new state timers.
    for (const StateId state : exiting) frame.state_times.at(state) = std::nullopt;
}

void Controller::enter(const Program& program, const std::vector<StateId>& entering, ControllerHost& host) {
    const bool generated = semantics == ControllerSemantics::Tu3Generated;
    // Reference (82C13B20): all new state timers exist before the first
    // allocation or Begin. Tu3Generated (UpdateEnterStates 824226D8, D6): each
    // entering state's timer is created right before that state's Begins.
    if (!generated)
        for (const StateId state : entering) frame.state_times.at(state) = 0.0f;
    for (const StateId state : entering) {
        if (generated) frame.state_times.at(state) = 0.0f;
        for (const BehaviorId behavior : program.state_behaviors.at(state)) {
            if (!program.behaviors.at(behavior).enabled) continue;
            const std::uint32_t instance = host.allocate(behavior, frame);
            active.push_back({behavior, instance});
            Context context = host.context();
            context[2] = instance;
            host.begin(behavior, context, frame);
        }
    }
}

} // namespace skate3::anim::graph
