#pragma once
// Host-facing registration of concrete graph operations by authored name.
//
// The TU3 parser creates each behaviour/condition/hook through the factory
// boundary 8241BFF0 from its complete attribute map, then hands each nested
// `param` map to the instance's virtual+40 in authored order (82C15F50). The
// dynamic controller (graph_runtime.hpp) then drives behaviours through
// allocate/Begin/Update/End/release, transition hooks at the transition, and
// condition leaves only when their authored mask is included.
//
// The host registers one factory per (kind, name). RegisteredGraph constructs
// every operation of a loaded graph before any execution; if any authored name
// is unregistered it throws UnregisteredOperationsError listing every missing
// (kind, name) with its count and first source offset. Nothing is defaulted.
// Hosts needing a different dispatch can implement ControllerHost directly
// (as the reference ActionHost/MotionHost do) using CompiledGraph::operations.
#include "skate3/anim/graph_compile.hpp"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>

namespace skate3::anim::graph {

// Everything a factory may read about one authored operation. References are
// valid for the lifetime of the LoadedGraph.
struct OperationDefinition {
    const StateGraph& source;
    const Binding& binding;
    std::size_t operation;                      // Binding::operations index
    const Operation& bound;                     // kind, name, parent, enabled, condition mask
    const GraphElement& element;                // file-order records, duplicates, all encodings
    const Attributes& attributes;               // native first-wins map (82C19BB0)
    std::optional<std::size_t> containing_state; // Node::GetParentState 82C11B88
};

// Common parameter boundary (parser virtual+40). The default refuses any
// `param` explicitly; operations that consume parameters override it.
class OperationNode {
public:
    virtual ~OperationNode() = default;
    virtual void add_parameter(const Attributes& parameter);
};

class BehaviourNode : public OperationNode {
public:
    // Controller allocation for one activation (82C13B20). `instance` is the
    // nonzero handle placed in context word 2 for Begin/Update/End.
    virtual void allocate(std::uint32_t instance, const Frame& frame) = 0;
    virtual void begin(const Context& context, const Frame& frame) = 0;
    virtual void update(const Context& context, const Frame& frame) = 0;
    virtual void end(const Context& context, const Frame& frame) = 0;
    // Controller ownership ends after End (82C13E58 / 82C13498).
    virtual void release(std::uint32_t instance) = 0;
};

class ConditionNode : public OperationNode {
public:
    // Condition::GetActivation (vtable+48). Called only for an enabled leaf
    // whose authored mask intersects the caller's mask. Returns the native
    // result word.
    virtual std::uint32_t activation(const Frame& frame) = 0;
};

class HookNode : public OperationNode {
public:
    // Transition hook, run after exiting End callbacks and before entering
    // Begin callbacks of the transition's tick.
    virtual void fire(const Frame& frame) = 0;
};

struct MissingOperation {
    OperationKind kind{};
    std::string name;
    std::size_t count{};           // authored operations with this (kind, name)
    std::size_t first_operation{}; // Binding::operations index
    std::size_t first_offset{};    // source byte offset of the first one
};

class UnregisteredOperationsError : public GraphError {
public:
    explicit UnregisteredOperationsError(std::vector<MissingOperation> missing);
    const std::vector<MissingOperation>& missing() const { return missing_; }

private:
    std::vector<MissingOperation> missing_;
};

class OperationRegistry {
public:
    using BehaviourFactory = std::function<std::unique_ptr<BehaviourNode>(const OperationDefinition&)>;
    using ConditionFactory = std::function<std::unique_ptr<ConditionNode>(const OperationDefinition&)>;
    using HookFactory = std::function<std::unique_ptr<HookNode>(const OperationDefinition&)>;

    // Names are matched exactly as authored (the binding's `name` text,
    // "__unknown__" when absent). Registering a name twice throws GraphError.
    void register_behaviour(std::string name, BehaviourFactory factory);
    void register_condition(std::string name, ConditionFactory factory);
    void register_hook(std::string name, HookFactory factory);
    bool contains(OperationKind kind, std::string_view name) const;

    // Every (kind, name) used by `binding` and absent here, in first-use order.
    std::vector<MissingOperation> missing(const StateGraph& source, const Binding& binding) const;

private:
    friend class RegisteredGraph;
    std::map<std::string, BehaviourFactory, std::less<>> behaviours_;
    std::map<std::string, ConditionFactory, std::less<>> conditions_;
    std::map<std::string, HookFactory, std::less<>> hooks_;
};

// A loaded graph with every operation constructed from the registry, plus its
// dynamic controller. It is the ControllerHost for its own controller.
class RegisteredGraph final : public ControllerHost {
public:
    // Throws UnregisteredOperationsError (all missing names) before creating
    // anything, then constructs operations in binding order (factory, then
    // each `param` in authored order). A factory returning null or throwing
    // fails with the operation's source location. `graph` must outlive this.
    // `semantics` selects the controller (graph_runtime.hpp).
    RegisteredGraph(const LoadedGraph& graph, const OperationRegistry& registry,
                    ControllerSemantics semantics = ControllerSemantics::Reference);

    // Per-tick entry point: Controller::update(program, dt, *this).
    void update(float dt);
    // EndAllBehaviours 82C13498 on this graph's controller.
    void end_all_behaviors();

    const LoadedGraph& graph() const { return graph_; }
    Controller& controller() { return controller_; }
    const Controller& controller() const { return controller_; }
    const Frame& frame() const { return controller_.frame; }

    // Compiled-id access (CompiledGraph::operations maps to binding ids).
    BehaviourNode& behaviour(BehaviorId id) { return *behaviours_.at(id); }
    ConditionNode& condition(ConditionId id) { return *conditions_.at(id); }
    HookNode& hook_node(HookId id) { return *hooks_.at(id); }
    std::size_t behaviour_count() const { return behaviours_.size(); }
    std::size_t condition_count() const { return conditions_.size(); }
    std::size_t hook_count() const { return hooks_.size(); }

    // Context words returned by context(); word 2 is replaced by the instance.
    // The reference hosts pass the zero context.
    Context base_context{};

    // ControllerHost (called by the controller; not for direct use).
    std::uint32_t condition_activation(ConditionId condition, const Frame& frame) override;
    Context context() const override { return base_context; }
    std::uint32_t allocate(BehaviorId behavior, const Frame& frame) override;
    void begin(BehaviorId behavior, const Context& context, const Frame& frame) override;
    void update(BehaviorId behavior, const Context& context, const Frame& frame) override;
    void end(BehaviorId behavior, const Context& context, const Frame& frame) override;
    void hook(HookId hook, const Frame& frame) override;
    void release(std::uint32_t instance) override;

private:
    const LoadedGraph& graph_;
    Controller controller_;
    std::vector<std::unique_ptr<BehaviourNode>> behaviours_; // by BehaviorId
    std::vector<std::unique_ptr<ConditionNode>> conditions_; // by ConditionId
    std::vector<std::unique_ptr<HookNode>> hooks_;           // by HookId
    std::map<std::uint32_t, BehaviorId> live_instances_;     // handle -> owning behaviour
    // Handles as the reference ActionHost/MotionHost issue them: 1, 2, ...
    // wrapping and skipping the native null handle 0.
    std::uint32_t next_instance_{1};
};

} // namespace skate3::anim::graph
