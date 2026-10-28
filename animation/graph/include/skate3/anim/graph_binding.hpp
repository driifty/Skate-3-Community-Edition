#pragma once
// Dynamic graph object construction and name binding from TU3 82C15F50,
// 82C11930, 82C16708, 82C169B8, 82C16D68, 82C16FF0 and 82C16C10. Port of the
// Rust reference skate-data `state_graph/binding.rs` (RECOVERED per reference;
// ParseMask 82C12BB0 VERIFIED against the TU3 listing).
// Concrete operations are created through the native factory boundary
// (8241BFF0) and receive each nested `param` map in authored order through the
// parser's virtual+40 dispatch.
#include "skate3/anim/state_graph.hpp"
#include <concepts>
#include <exception>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace skate3::anim::graph {

enum class NodeKind : std::uint8_t { State, Transition, Expression, Operation };
struct Node {
    NodeKind kind{};
    std::size_t index{};
    bool operator==(const Node&) const = default;
};
std::string to_string(Node node); // "State(0)", as the reference's Debug form

struct BoundState {
    std::size_t element{};
    std::string name;
    std::optional<std::size_t> parent;
    std::vector<std::size_t> children;
    std::vector<std::size_t> behaviors;   // operation ids
    std::vector<std::size_t> transitions; // transition ids
    std::optional<std::size_t> expression;
    std::uint8_t enabled{};
    std::uint8_t active{};
    // Native state+36: 0=false, 1=true, 2=resolved ancestor name.
    std::uint32_t interruptibility{};
    std::optional<std::size_t> interrupt_ancestor;
};

struct BoundTransition {
    std::size_t element{};
    std::size_t owner{};
    std::optional<std::size_t> target;
    std::uint8_t enabled{};
    std::uint32_t priority{};
    std::optional<std::size_t> expression;
    std::vector<std::size_t> hooks; // operation ids
};

struct BoundExpression {
    std::size_t element{};
    std::uint8_t enabled{};
    std::uint32_t operator_kind{};
    // Ordered nested expressions and concrete condition operations.
    std::vector<Node> children;
};

enum class OperationKind : std::uint8_t { Behavior, Condition, Hook };
const char* operation_kind_name(OperationKind kind);     // "behaviour"/"condition"/"hook" (stock tags)
const char* operation_kind_debug_name(OperationKind kind); // "Behavior"/"Condition"/"Hook"

struct Operation {
    std::size_t element{};
    Node parent{};
    OperationKind kind{};
    std::string name;
    std::uint8_t enabled{};
    // Condition::mMask from 82C12CB0/82C12BB0. Other kinds have no mask.
    std::optional<std::uint32_t> condition_mask;
    // Ordered `param` elements, consumed by the concrete virtual+40 handler.
    std::vector<std::size_t> parameters;
};

// Readable boundary for 8241BFF0 (factory create) and the parser's virtual+40
// parameter dispatch in 82C15F50. A missing registration is represented by an
// empty optional and is rejected by instantiate_operations with source context.
// Factory errors are thrown as exceptions and re-thrown with source context.
template <class F>
concept OperationFactory = requires(F& factory, OperationKind kind, Node parent, const Attributes& attributes,
                                    typename F::Instance& instance) {
    { factory.create(kind, parent, attributes) } -> std::same_as<std::optional<typename F::Instance>>;
    { factory.add_parameter(instance, attributes) } -> std::same_as<void>;
};

struct Binding {
    std::vector<BoundState> states;
    std::vector<BoundTransition> transitions;
    std::vector<BoundExpression> expressions;
    std::vector<Operation> operations;
    std::size_t root{};

    // Binds the compiled dynamic graph structure, not its registered gameplay
    // operations. The source graph remains the owner of raw typed attributes.
    // Throws GraphError ("Graph <tag> at byte <offset>: <message>").
    static Binding from_graph(const StateGraph& source);

    // Instantiates every concrete operation from its complete attribute map,
    // then passes its `param` maps one at a time in stock child order. The
    // first unregistered or failing operation throws with source context;
    // OperationRegistry (graph_host.hpp) reports every missing name first.
    template <OperationFactory F>
    std::vector<typename F::Instance> instantiate_operations(const StateGraph& source, F& factory) const;

    // Complete 82C16C10 search: first direct child, then self/ancestors if
    // allowed. Dotted paths search their first component with ascent enabled,
    // even if the caller disabled ascent, then resolve the suffix locally.
    std::optional<std::size_t> find_state(std::size_t start, std::string_view name, bool ascend) const;

    std::uint8_t enabled(Node node) const;

private:
    void process_names(const StateGraph& source);
};

// Node::GetParentState 82C11B88 as the reference host binds it
// (graph_host/condition_nodes.rs bind_current_states): per operation id, climb
// source elements from the operation's parent element through expressions and
// transitions to the containing state. RECOVERED per reference.
std::vector<std::optional<std::size_t>> operation_containing_states(const StateGraph& source, const Binding& binding);

// Native interned-name comparison 82C118A0 uses FNV-1, without string equality
// after the hash comparison. This differs from BinaryAttributeMap's key hash.
std::uint32_t name_hash(std::string_view text);

// StateGraph::ParseMask 82C12BB0 (VERIFIED: strings at 820C4388..820C43A4).
// Case-sensitive; "precond"/missing/unrecognized -> 1, "sustain" -> 2,
// "always" -> 3, "postcond" -> 4.
std::uint32_t parse_condition_mask(std::optional<std::string_view> value);

// "Graph <tag> at byte <offset>: <message>"
[[noreturn]] void throw_element_error(const StateGraph& source, std::size_t element, std::string_view message);
// "... <kind> `<name>`: <message>"
[[noreturn]] void throw_operation_error(const StateGraph& source, const Operation& operation, std::string_view message);

template <OperationFactory F>
std::vector<typename F::Instance> Binding::instantiate_operations(const StateGraph& source, F& factory) const {
    std::vector<typename F::Instance> instances;
    instances.reserve(operations.size());
    for (const auto& operation : operations) {
        const Attributes attributes(source.elements.at(operation.element).attributes);
        std::optional<typename F::Instance> instance;
        try {
            instance = factory.create(operation.kind, operation.parent, attributes);
        } catch (const std::exception& error) {
            throw_operation_error(source, operation, error.what());
        }
        if (!instance) throw_operation_error(source, operation, "unregistered operation");
        for (const std::size_t element : operation.parameters) {
            const Attributes parameter(source.elements.at(element).attributes);
            try {
                factory.add_parameter(*instance, parameter);
            } catch (const std::exception& error) {
                throw_operation_error(source, operation, error.what());
            }
        }
        instances.push_back(std::move(*instance));
    }
    return instances;
}

} // namespace skate3::anim::graph
