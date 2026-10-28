// Graph binding (82C15F50 constructors, 82C16708/82C169B8/82C16D68/82C16FF0
// Process, 82C16C10 FindState). RECOVERED per the Rust reference
// skate-data state_graph/binding.rs; ParseMask 82C12BB0 VERIFIED.
#include "skate3/anim/graph_binding.hpp"
#include "skate3/anim/graph_runtime.hpp"
#include <algorithm>

namespace skate3::anim::graph {

std::string to_string(Node node) {
    static constexpr const char* names[] = {"State", "Transition", "Expression", "Operation"};
    return std::string(names[static_cast<std::size_t>(node.kind)]) + "(" + std::to_string(node.index) + ")";
}

const char* operation_kind_name(OperationKind kind) {
    switch (kind) {
    case OperationKind::Behavior: return "behaviour";
    case OperationKind::Condition: return "condition";
    case OperationKind::Hook: return "hook";
    }
    return "invalid";
}
const char* operation_kind_debug_name(OperationKind kind) {
    switch (kind) {
    case OperationKind::Behavior: return "Behavior";
    case OperationKind::Condition: return "Condition";
    case OperationKind::Hook: return "Hook";
    }
    return "Invalid";
}

void throw_element_error(const StateGraph& source, std::size_t element, std::string_view message) {
    const auto& e = source.elements.at(element);
    throw GraphError("Graph " + e.tag + " at byte " + std::to_string(e.source_offset) + ": " + std::string(message));
}

void throw_operation_error(const StateGraph& source, const Operation& operation, std::string_view message) {
    throw_element_error(source, operation.element,
                        std::string(operation_kind_name(operation.kind)) + " `" + operation.name + "`: " + std::string(message));
}

std::uint32_t name_hash(std::string_view text) {
    std::uint32_t hash = 0x811c9dc5u;
    for (const char c : text) hash = (hash * 0x01000193u) ^ static_cast<std::uint8_t>(c);
    return hash;
}

std::uint32_t parse_condition_mask(std::optional<std::string_view> value) {
    // 82C12BB0 compares, in order: precond -> 1, always -> 3, postcond -> 4,
    // sustain -> 2; a null or unmatched string returns 1.
    if (value == "always") return 3;
    if (value == "postcond") return 4;
    if (value == "sustain") return 2;
    return 1;
}

std::uint8_t Binding::enabled(Node node) const {
    switch (node.kind) {
    case NodeKind::State: return states[node.index].enabled;
    case NodeKind::Transition: return transitions[node.index].enabled;
    case NodeKind::Expression: return expressions[node.index].enabled;
    case NodeKind::Operation: return operations[node.index].enabled;
    }
    return 0;
}

Binding Binding::from_graph(const StateGraph& source) {
    Binding result;
    const std::size_t count = source.elements.size();
    std::vector<std::optional<std::size_t>> parents(count);
    std::vector<std::optional<Node>> nodes(count);
    const std::uint32_t state_tag = key_hash("state"), transition_tag = key_hash("transition"),
                        expression_tag = key_hash("expression"), param_tag = key_hash("param"),
                        behaviour_tag = key_hash("behaviour"), condition_tag = key_hash("condition"),
                        hook_tag = key_hash("hook");
    for (std::size_t i = 0; i < count; ++i) {
        const auto& element = source.elements[i];
        for (const std::size_t child : element.children) {
            if (child <= i || child >= count || parents[child]) throw_element_error(source, i, "invalid preorder ownership");
            parents[child] = i;
        }
        const std::optional<Node> parent = parents[i] ? nodes[*parents[i]] : std::nullopt;
        const Attributes attrs(element.attributes);
        // Constructor inheritance: a disabled parent object disables the child.
        const std::uint8_t enabled = parent && result.enabled(*parent) == 0 ? 0 : attrs.boolean_byte("enabled", 1);
        std::string name(attrs.text("name").value_or("__unknown__"));
        const std::uint32_t tag = key_hash(element.tag);
        Node node;
        if (tag == state_tag) {
            std::optional<std::size_t> state_parent;
            if (!parent) {
                if (i != 0) throw_element_error(source, i, "state requires a state parent");
            } else if (parent->kind == NodeKind::State) {
                state_parent = parent->index;
            } else {
                throw_element_error(source, i, "state requires a state parent");
            }
            const auto interruptable = attrs.text("interruptable").value_or("true");
            const std::uint32_t interruptibility = interruptable == "true" ? 1u : interruptable == "false" ? 0u : 2u;
            const std::size_t id = result.states.size();
            result.states.push_back(BoundState{i, std::move(name), state_parent, {}, {}, {}, std::nullopt, enabled,
                                               attrs.boolean_byte("active", 1), interruptibility, std::nullopt});
            if (state_parent) result.states[*state_parent].children.push_back(id);
            node = {NodeKind::State, id};
        } else if (tag == transition_tag) {
            if (!parent || parent->kind != NodeKind::State) throw_element_error(source, i, "transition requires a state parent");
            const std::size_t owner = parent->index;
            const std::size_t id = result.transitions.size();
            const auto priority_text = attrs.text("priority");
            const std::uint32_t priority = priority_text == "med" ? 1u : priority_text == "high" ? 2u
                                         : priority_text == "urgent" ? 3u : 0u;
            result.transitions.push_back(BoundTransition{i, owner, std::nullopt, enabled, priority, std::nullopt, {}});
            result.states[owner].transitions.push_back(id);
            node = {NodeKind::Transition, id};
        } else if (tag == expression_tag) {
            const std::size_t id = result.expressions.size();
            result.expressions.push_back(BoundExpression{i, enabled, parse_operator(attrs.text("op")), {}});
            if (parent && parent->kind == NodeKind::State) result.states[parent->index].expression = id;
            else if (parent && parent->kind == NodeKind::Transition) result.transitions[parent->index].expression = id;
            else if (parent && parent->kind == NodeKind::Expression)
                result.expressions[parent->index].children.push_back({NodeKind::Expression, id});
            else throw_element_error(source, i, "expression requires state, transition or expression parent");
            node = {NodeKind::Expression, id};
        } else if (tag == param_tag) {
            if (!parent || parent->kind != NodeKind::Operation) throw_element_error(source, i, "unbound parameter handler");
            result.operations[parent->index].parameters.push_back(i);
            if (!element.children.empty()) throw_element_error(source, i, "parameter children have no native object parent");
            continue; // A parameter is consumed by its operation; it is not a graph object.
        } else {
            OperationKind kind;
            if (tag == behaviour_tag) kind = OperationKind::Behavior;
            else if (tag == condition_tag) kind = OperationKind::Condition;
            else if (tag == hook_tag) kind = OperationKind::Hook;
            else throw_element_error(source, i, "unsupported graph element");
            if (!parent) throw_element_error(source, i, "operation requires a parent");
            const std::size_t id = result.operations.size();
            if (kind == OperationKind::Behavior && parent->kind == NodeKind::State)
                result.states[parent->index].behaviors.push_back(id);
            else if (kind == OperationKind::Condition && parent->kind == NodeKind::Expression)
                result.expressions[parent->index].children.push_back({NodeKind::Operation, id});
            else if (kind == OperationKind::Hook && parent->kind == NodeKind::Transition)
                result.transitions[parent->index].hooks.push_back(id);
            else throw_element_error(source, i, "unsupported operation parent");
            std::optional<std::uint32_t> mask;
            if (kind == OperationKind::Condition) mask = parse_condition_mask(attrs.text("mask"));
            result.operations.push_back(Operation{i, *parent, kind, std::move(name), enabled, mask, {}});
            node = {NodeKind::Operation, id};
        }
        nodes[i] = node;
    }
    if (result.states.empty()) throw GraphError("Graph has no root state");
    result.process_names(source);
    return result;
}

void Binding::process_names(const StateGraph& source) {
    for (std::size_t id = 0; id < states.size(); ++id) {
        const auto& state = states[id];
        if (state.interruptibility != 2) continue;
        const Attributes attrs(source.elements[state.element].attributes);
        const auto name = attrs.text("interruptable");
        const auto target = name ? find_state(id, *name, true) : std::nullopt;
        if (!target) throw_element_error(source, state.element, "unresolved interrupt ancestor");
        std::optional<std::size_t> ancestor = id;
        while (ancestor && ancestor != target) ancestor = states[*ancestor].parent;
        if (!ancestor) throw_element_error(source, state.element, "interrupt target is not an ancestor");
        states[id].interrupt_ancestor = target;
    }
    for (auto& transition : transitions) {
        const Attributes attrs(source.elements[transition.element].attributes);
        const auto target = find_state(transition.owner, attrs.text("target").value_or(""), true);
        transition.target = target;
        // 82C16FF0 disables unresolved/disabled targets; no invented fallback.
        if (!target || states[*target].enabled == 0) transition.enabled = 0;
    }
}

std::optional<std::size_t> Binding::find_state(std::size_t start, std::string_view name, bool ascend) const {
    if (const auto dot = name.find('.'); dot != std::string_view::npos) {
        const auto found = find_state(start, name.substr(0, dot), true);
        if (!found) return std::nullopt;
        return find_state(*found, name.substr(dot + 1), false);
    }
    const std::uint32_t key = name_hash(name);
    std::size_t state = start;
    for (;;) {
        for (const std::size_t child : states[state].children)
            if (name_hash(states[child].name) == key) return child;
        if (!ascend) return std::nullopt;
        if (name_hash(states[state].name) == key) return state;
        if (!states[state].parent) return std::nullopt;
        state = *states[state].parent;
    }
}

std::vector<std::optional<std::size_t>> operation_containing_states(const StateGraph& source, const Binding& binding) {
    std::vector<std::optional<std::size_t>> element_parent(source.elements.size());
    for (std::size_t parent = 0; parent < source.elements.size(); ++parent)
        for (const std::size_t child : source.elements[parent].children) element_parent.at(child) = parent;
    std::vector<std::optional<std::size_t>> element_state(source.elements.size());
    for (std::size_t state = 0; state < binding.states.size(); ++state) element_state.at(binding.states[state].element) = state;
    std::vector<std::optional<std::size_t>> result(binding.operations.size());
    for (std::size_t operation = 0; operation < binding.operations.size(); ++operation) {
        auto element = element_parent.at(binding.operations[operation].element);
        while (element && !element_state[*element]) element = element_parent[*element];
        if (element) result[operation] = element_state[*element];
    }
    return result;
}

} // namespace skate3::anim::graph
