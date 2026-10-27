#pragma once
// Lossless bridge from the stock on-disk graph binding to the recovered TU3
// dynamic-controller runtime. Port of the Rust reference skate-game
// `graph_runtime.rs` (RECOVERED per reference).
//
// Concrete operations are retained by source operation id. Registration
// (graph_host.hpp) must construct every named operation before either graph
// can execute; this module never substitutes a default handler.
#include "skate3/anim/graph_binding.hpp"
#include "skate3/anim/graph_runtime.hpp"
#include <filesystem>

namespace skate3::anim::graph {

class GraphCompileError : public GraphError {
public:
    enum class Kind : std::uint8_t {
        UnresolvedTransitionTarget, // transition
        InvalidOperationParent,     // operation, expected
        InvalidStateBehavior,       // state, operation
        InvalidTransitionHook,      // transition, operation
        InvalidExpressionChild,     // expression, node
        MissingConditionMask,       // operation
    };
    struct Detail {
        Kind kind{};
        std::size_t index{};     // transition / operation / state / expression
        std::size_t operation{}; // second id where the variant has one
        const char* expected{};  // InvalidOperationParent
        Node node{};             // InvalidExpressionChild
        bool operator==(const Detail& o) const {
            return kind == o.kind && index == o.index && operation == o.operation && node == o.node
                && std::string_view(expected ? expected : "") == std::string_view(o.expected ? o.expected : "");
        }
    };
    explicit GraphCompileError(Detail detail);
    const Detail& detail() const { return detail_; }

private:
    Detail detail_;
};

// Compact runtime ids map back to the original binding operation ids. A
// concrete host uses these tables to reach its exact factory instances.
struct OperationRemap {
    std::vector<std::size_t> behaviors;
    std::vector<std::size_t> conditions;
    std::vector<std::size_t> hooks;
    bool operator==(const OperationRemap&) const = default;
};

struct CompiledGraph {
    Program program;
    OperationRemap operations;

    // Throws GraphCompileError; no fallback for unresolved targets.
    static CompiledGraph from_binding(const Binding& binding);
    // As above, plus the Tu3Generated activation data (ActivationProgram::
    // condition_instances / instance_constants / generated_child_order) from
    // the operations' source attributes. load_graph uses this overload.
    static CompiledGraph from_binding(const Binding& binding, const StateGraph& source);
};

// TU3 generator constants (D5), VERIFIED in EvaluateExpression<1>/<2>: the
// case bodies set the cache bit without a call. MotionGraph k563
// IsPushOffEnabled = 1 (WipeOut/PushOff), k570 IsInDebugAnimationsMode = 0
// (DebugAnimations); ActionGraph k169 IsInLocomotion = 0
// (OnBoardGeneral/TransitioningToOnBoard). These are every stock instance of
// the three names; applied by authored condition name.
std::optional<bool> generated_condition_constant(std::string_view condition_name);

// Instance identity of one condition for the TU3 k rule: name, parsed mask and
// every attribute (name, text) except `name`/`mask`, sorted case-insensitively
// by key as the generator stores them (kAttribs 822816D0). GenAttributeMap
// only has text, so float words and boolean bytes are not part of the key.
std::string generated_condition_key(const Operation& operation, const GraphElement& element);

struct LoadedGraph {
    StateGraph source;
    Binding binding;
    CompiledGraph runtime;
};

// Decode, bind and compile (reference load_graph). Throws GraphError with the
// path for decode/binding failures and "Invalid runtime graph <path>: ..." for
// compile failures.
LoadedGraph load_graph(const std::filesystem::path& path);

} // namespace skate3::anim::graph
