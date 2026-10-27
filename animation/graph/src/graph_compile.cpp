// Binding -> runtime bridge. RECOVERED per the Rust reference skate-game
// graph_runtime.rs (CompiledGraph::from_binding, load_graph). The Tu3Generated
// instance/constant/order data is VERIFIED against the TU3 generated tables
// (research/private/tu3/symbols/audit/REPORT.md, sections 1 and 3).
#include "skate3/anim/graph_compile.hpp"
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace skate3::anim::graph {
namespace {

std::string message(const GraphCompileError::Detail& d) {
    using K = GraphCompileError::Kind;
    switch (d.kind) {
    case K::UnresolvedTransitionTarget:
        return "stock graph transition " + std::to_string(d.index) + " has no resolved target";
    case K::InvalidOperationParent:
        return "stock graph operation " + std::to_string(d.index) + " does not have its required "
             + std::string(d.expected ? d.expected : "") + " parent";
    case K::InvalidStateBehavior:
        return "stock graph state " + std::to_string(d.index) + " references non-behavior operation "
             + std::to_string(d.operation);
    case K::InvalidTransitionHook:
        return "stock graph transition " + std::to_string(d.index) + " references non-hook operation "
             + std::to_string(d.operation);
    case K::InvalidExpressionChild:
        return "stock graph expression " + std::to_string(d.index) + " has invalid child " + to_string(d.node);
    case K::MissingConditionMask:
        return "stock graph condition " + std::to_string(d.index) + " has no parsed TU3 mask";
    }
    return "invalid compile error";
}

} // namespace

GraphCompileError::GraphCompileError(Detail detail) : GraphError(message(detail)), detail_(detail) {}

CompiledGraph CompiledGraph::from_binding(const Binding& binding) {
    using K = GraphCompileError::Kind;
    const std::size_t operation_count = binding.operations.size();
    std::vector<std::optional<std::size_t>> behavior_for_operation(operation_count), condition_for_operation(operation_count),
        hook_for_operation(operation_count);
    CompiledGraph result;
    auto& remap = result.operations;
    for (std::size_t operation_id = 0; operation_id < operation_count; ++operation_id) {
        switch (binding.operations[operation_id].kind) {
        case OperationKind::Behavior:
            behavior_for_operation[operation_id] = remap.behaviors.size();
            remap.behaviors.push_back(operation_id);
            break;
        case OperationKind::Condition:
            condition_for_operation[operation_id] = remap.conditions.size();
            remap.conditions.push_back(operation_id);
            break;
        case OperationKind::Hook:
            hook_for_operation[operation_id] = remap.hooks.size();
            remap.hooks.push_back(operation_id);
            break;
        }
    }

    auto& program = result.program;
    for (const auto& state : binding.states)
        program.topology.states.push_back(State{state.parent, state.enabled != 0, state.active != 0, state.interruptibility,
                                                state.interrupt_ancestor, state.children, state.transitions});
    for (std::size_t id = 0; id < binding.transitions.size(); ++id) {
        const auto& transition = binding.transitions[id];
        if (!transition.target) throw GraphCompileError({K::UnresolvedTransitionTarget, id, 0, nullptr, {}});
        program.topology.transitions.push_back(Transition{transition.enabled != 0, *transition.target, transition.priority});
    }

    for (const std::size_t operation_id : remap.conditions) {
        const auto& operation = binding.operations[operation_id];
        if (!operation.condition_mask) throw GraphCompileError({K::MissingConditionMask, operation_id, 0, nullptr, {}});
        program.activation.conditions.push_back(Condition{operation.enabled != 0, *operation.condition_mask});
    }

    for (std::size_t expression_id = 0; expression_id < binding.expressions.size(); ++expression_id) {
        const auto& expression = binding.expressions[expression_id];
        Expression compiled{expression.operator_kind, {}};
        for (const Node node : expression.children) {
            if (node.kind == NodeKind::Expression) {
                compiled.children.push_back({ChildKind::Expression, node.index});
            } else if (node.kind == NodeKind::Operation && condition_for_operation.at(node.index)) {
                compiled.children.push_back({ChildKind::Condition, *condition_for_operation[node.index]});
            } else {
                throw GraphCompileError({K::InvalidExpressionChild, expression_id, 0, nullptr, node});
            }
        }
        program.activation.expressions.push_back(std::move(compiled));
    }

    for (const std::size_t operation_id : remap.behaviors) {
        const auto& operation = binding.operations[operation_id];
        if (operation.parent.kind != NodeKind::State)
            throw GraphCompileError({K::InvalidOperationParent, operation_id, 0, "state", {}});
        program.behaviors.push_back(Behavior{operation.parent.index, operation.enabled != 0});
    }

    for (std::size_t state = 0; state < binding.states.size(); ++state) {
        std::vector<BehaviorId> behaviors;
        for (const std::size_t operation : binding.states[state].behaviors) {
            if (!behavior_for_operation.at(operation))
                throw GraphCompileError({K::InvalidStateBehavior, state, operation, nullptr, {}});
            behaviors.push_back(*behavior_for_operation[operation]);
        }
        program.state_behaviors.push_back(std::move(behaviors));
    }

    for (std::size_t transition = 0; transition < binding.transitions.size(); ++transition) {
        std::vector<HookId> hooks;
        for (const std::size_t operation : binding.transitions[transition].hooks) {
            if (!hook_for_operation.at(operation))
                throw GraphCompileError({K::InvalidTransitionHook, transition, operation, nullptr, {}});
            hooks.push_back(*hook_for_operation[operation]);
        }
        program.transition_hooks.push_back(std::move(hooks));
    }

    program.root = binding.root;
    for (const auto& state : binding.states) program.activation.state_expressions.push_back(state.expression);
    for (const auto& transition : binding.transitions) program.activation.transition_expressions.push_back(transition.expression);
    return result;
}

std::optional<bool> generated_condition_constant(std::string_view condition_name) {
    if (condition_name == "IsPushOffEnabled") return true;
    if (condition_name == "IsInDebugAnimationsMode") return false;
    if (condition_name == "IsInLocomotion") return false;
    return std::nullopt;
}

std::string generated_condition_key(const Operation& operation, const GraphElement& element) {
    std::vector<std::pair<std::string, std::string>> attributes;
    for (const auto& attribute : element.attributes)
        if (attribute.name != "name" && attribute.name != "mask") attributes.emplace_back(attribute.name, attribute.text);
    const auto lower = [](std::string text) {
        for (char& c : text)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return text;
    };
    std::stable_sort(attributes.begin(), attributes.end(),
                     [&](const auto& a, const auto& b) { return lower(a.first) < lower(b.first); });
    // Unambiguous serialisation (NUL cannot occur in stategraph strings).
    std::string key = operation.name;
    key += '\0';
    key += std::to_string(operation.condition_mask.value_or(0));
    for (const auto& [name, text] : attributes) {
        key += '\0';
        key += name;
        key += '\0';
        key += text;
    }
    return key;
}

CompiledGraph CompiledGraph::from_binding(const Binding& binding, const StateGraph& source) {
    CompiledGraph result = from_binding(binding);
    std::vector<std::string> keys;
    std::vector<std::optional<bool>> folded;
    for (const std::size_t operation_id : result.operations.conditions) {
        const auto& operation = binding.operations.at(operation_id);
        keys.push_back(generated_condition_key(operation, source.elements.at(operation.element)));
        folded.push_back(generated_condition_constant(operation.name));
    }
    assign_generated_instances(result.program.activation, keys, folded);
    return result;
}

LoadedGraph load_graph(const std::filesystem::path& path) {
    LoadedGraph graph;
    graph.source = StateGraph::load(path);
    graph.binding = Binding::from_graph(graph.source);
    try {
        graph.runtime = CompiledGraph::from_binding(graph.binding, graph.source);
    } catch (const GraphCompileError& error) {
        throw GraphError("Invalid runtime graph " + path.string() + ": " + error.what());
    }
    return graph;
}

} // namespace skate3::anim::graph
