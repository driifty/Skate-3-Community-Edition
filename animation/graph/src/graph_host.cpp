// Operation registration and the registry-backed controller host.
#include "skate3/anim/graph_host.hpp"
#include <stdexcept>

namespace skate3::anim::graph {
namespace {

std::string describe(const std::vector<MissingOperation>& missing) {
    std::string text = "Unregistered graph operations (" + std::to_string(missing.size()) + "):";
    for (const auto& m : missing)
        text += "\n  " + std::string(operation_kind_name(m.kind)) + " `" + m.name + "` x" + std::to_string(m.count)
              + " (first: operation " + std::to_string(m.first_operation) + " at byte " + std::to_string(m.first_offset) + ")";
    return text;
}

template <class Map, class Factory>
void insert_unique(Map& map, std::string name, Factory factory, OperationKind kind) {
    if (!factory) throw GraphError(std::string("Empty factory for ") + operation_kind_name(kind) + " `" + name + "`");
    const auto [it, inserted] = map.try_emplace(std::move(name), std::move(factory));
    if (!inserted) throw GraphError(std::string("Duplicate registration of ") + operation_kind_name(kind) + " `" + it->first + "`");
}

// One constructed operation; exactly one pointer is set.
struct Constructed {
    std::unique_ptr<BehaviourNode> behaviour;
    std::unique_ptr<ConditionNode> condition;
    std::unique_ptr<HookNode> hook;
    OperationNode& node() {
        if (behaviour) return *behaviour;
        if (condition) return *condition;
        return *hook;
    }
};

// Binding::instantiate_operations factory over the registry. Operations are
// created strictly in binding order, so a counter recovers the operation id.
struct RegistryFactory {
    using Instance = Constructed;
    const LoadedGraph& graph;
    const std::map<std::string, OperationRegistry::BehaviourFactory, std::less<>>& behaviours;
    const std::map<std::string, OperationRegistry::ConditionFactory, std::less<>>& conditions;
    const std::map<std::string, OperationRegistry::HookFactory, std::less<>>& hooks;
    std::vector<std::optional<std::size_t>> containing;
    std::size_t next{};

    std::optional<Constructed> create(OperationKind kind, Node parent, const Attributes& attributes) {
        const std::size_t id = next++;
        const auto& operation = graph.binding.operations.at(id);
        if (operation.kind != kind || !(operation.parent == parent))
            throw std::logic_error("registry factory lost binding order");
        const OperationDefinition definition{graph.source, graph.binding, id, operation,
                                             graph.source.elements.at(operation.element), attributes, containing.at(id)};
        Constructed result;
        switch (kind) {
        case OperationKind::Behavior: {
            const auto found = behaviours.find(operation.name);
            if (found == behaviours.end()) return std::nullopt;
            result.behaviour = found->second(definition);
            if (!result.behaviour) throw GraphError("registered factory returned no instance");
            break;
        }
        case OperationKind::Condition: {
            const auto found = conditions.find(operation.name);
            if (found == conditions.end()) return std::nullopt;
            result.condition = found->second(definition);
            if (!result.condition) throw GraphError("registered factory returned no instance");
            break;
        }
        case OperationKind::Hook: {
            const auto found = hooks.find(operation.name);
            if (found == hooks.end()) return std::nullopt;
            result.hook = found->second(definition);
            if (!result.hook) throw GraphError("registered factory returned no instance");
            break;
        }
        }
        return result;
    }
    void add_parameter(Constructed& instance, const Attributes& parameter) { instance.node().add_parameter(parameter); }
};

} // namespace

void OperationNode::add_parameter(const Attributes&) {
    throw GraphError("operation does not accept `param` children");
}

UnregisteredOperationsError::UnregisteredOperationsError(std::vector<MissingOperation> missing)
    : GraphError(describe(missing)), missing_(std::move(missing)) {}

void OperationRegistry::register_behaviour(std::string name, BehaviourFactory factory) {
    insert_unique(behaviours_, std::move(name), std::move(factory), OperationKind::Behavior);
}
void OperationRegistry::register_condition(std::string name, ConditionFactory factory) {
    insert_unique(conditions_, std::move(name), std::move(factory), OperationKind::Condition);
}
void OperationRegistry::register_hook(std::string name, HookFactory factory) {
    insert_unique(hooks_, std::move(name), std::move(factory), OperationKind::Hook);
}

bool OperationRegistry::contains(OperationKind kind, std::string_view name) const {
    switch (kind) {
    case OperationKind::Behavior: return behaviours_.find(name) != behaviours_.end();
    case OperationKind::Condition: return conditions_.find(name) != conditions_.end();
    case OperationKind::Hook: return hooks_.find(name) != hooks_.end();
    }
    return false;
}

std::vector<MissingOperation> OperationRegistry::missing(const StateGraph& source, const Binding& binding) const {
    std::vector<MissingOperation> result;
    std::map<std::pair<OperationKind, std::string>, std::size_t> index;
    for (std::size_t id = 0; id < binding.operations.size(); ++id) {
        const auto& operation = binding.operations[id];
        if (contains(operation.kind, operation.name)) continue;
        const auto [it, inserted] = index.try_emplace({operation.kind, operation.name}, result.size());
        if (inserted)
            result.push_back({operation.kind, operation.name, 0, id, source.elements.at(operation.element).source_offset});
        ++result[it->second].count;
    }
    return result;
}

RegisteredGraph::RegisteredGraph(const LoadedGraph& graph, const OperationRegistry& registry,
                                 ControllerSemantics semantics)
    : graph_(graph), controller_(graph.runtime.program.topology.states.size(), semantics) {
    if (auto missing = registry.missing(graph.source, graph.binding); !missing.empty())
        throw UnregisteredOperationsError(std::move(missing));
    RegistryFactory factory{graph, registry.behaviours_, registry.conditions_, registry.hooks_,
                            operation_containing_states(graph.source, graph.binding), 0};
    auto constructed = graph.binding.instantiate_operations(graph.source, factory);
    const auto& remap = graph.runtime.operations;
    for (const std::size_t id : remap.behaviors) behaviours_.push_back(std::move(constructed.at(id).behaviour));
    for (const std::size_t id : remap.conditions) conditions_.push_back(std::move(constructed.at(id).condition));
    for (const std::size_t id : remap.hooks) hooks_.push_back(std::move(constructed.at(id).hook));
    for (const auto& p : behaviours_) if (!p) throw std::logic_error("behaviour remap mismatch");
    for (const auto& p : conditions_) if (!p) throw std::logic_error("condition remap mismatch");
    for (const auto& p : hooks_) if (!p) throw std::logic_error("hook remap mismatch");
}

void RegisteredGraph::update(float dt) { controller_.update(graph_.runtime.program, dt, *this); }
void RegisteredGraph::end_all_behaviors() { controller_.end_all_behaviors(*this); }

std::uint32_t RegisteredGraph::condition_activation(ConditionId condition, const Frame& frame) {
    return conditions_.at(condition)->activation(frame);
}

std::uint32_t RegisteredGraph::allocate(BehaviorId behavior, const Frame& frame) {
    const std::uint32_t handle = next_instance_;
    next_instance_ = next_instance_ + 1 == 0 ? 1 : next_instance_ + 1;
    if (!live_instances_.try_emplace(handle, behavior).second)
        throw std::logic_error("behaviour instance handle is still owned");
    behaviours_.at(behavior)->allocate(handle, frame);
    return handle;
}
void RegisteredGraph::begin(BehaviorId behavior, const Context& context, const Frame& frame) {
    behaviours_.at(behavior)->begin(context, frame);
}
void RegisteredGraph::update(BehaviorId behavior, const Context& context, const Frame& frame) {
    behaviours_.at(behavior)->update(context, frame);
}
void RegisteredGraph::end(BehaviorId behavior, const Context& context, const Frame& frame) {
    behaviours_.at(behavior)->end(context, frame);
}
void RegisteredGraph::hook(HookId hook, const Frame& frame) { hooks_.at(hook)->fire(frame); }
void RegisteredGraph::release(std::uint32_t instance) {
    const auto found = live_instances_.find(instance);
    if (found == live_instances_.end()) throw std::logic_error("release of an unknown behaviour instance");
    const BehaviorId behavior = found->second;
    live_instances_.erase(found);
    behaviours_.at(behavior)->release(instance);
}

} // namespace skate3::anim::graph
