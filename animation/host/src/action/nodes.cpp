// ActionGraph operation configuration and factory (skate-game
// graph_host/action_nodes.rs). Provenance in the header.
#include "skate3/anim/action/nodes.hpp"
#include <bit>
#include <stdexcept>

namespace skate3::anim::action {

namespace {
std::optional<std::string> owned_text(const graph::Attributes& attributes, std::string_view name) {
    if (const auto text = attributes.text(name)) return std::string(*text);
    return std::nullopt;
}
std::optional<float> float_word(const graph::Attributes& attributes, std::string_view name) {
    if (const auto* attribute = attributes.get(name)) return std::bit_cast<float>(attribute->float_bits);
    return std::nullopt;
}
} // namespace

std::uint32_t parse_filter(std::optional<std::string_view> name) {
    if (!name) return 0;
    if (*name == "negate") return 1;
    if (*name == "abs") return 2;
    if (*name == "oneMinus") return 3;
    if (*name == "clamp") return 4;
    if (*name == "angleFlip") return 5;
    if (*name == "angleRot90") return 6;
    if (*name == "angleRotN90") return 7;
    return 0;
}

Parameter parse_parameter(const graph::Attributes& a) {
    Parameter p;
    p.name = owned_text(a, "name");
    p.mg_intent = owned_text(a, "MGIntent");
    p.mg_intent_mag = owned_text(a, "MGIntentMag");
    p.mg_intent_angle = owned_text(a, "MGIntentAngle");
    p.ag_intent = owned_text(a, "AGIntent");
    p.text = owned_text(a, "value");
    if (const auto* value = a.get("value")) {
        p.float_bits = value->float_bits;
        p.boolean_byte = value->boolean_byte;
    }
    p.default_value = float_word(a, "defaultValue");
    p.scale = float_word(a, "scale");
    p.on_update = a.boolean_byte("onUpdate", 1) != 0;
    auto filter1 = a.text("filter1");
    if (!filter1) filter1 = a.text("filter");
    p.filters = {parse_filter(filter1), parse_filter(a.text("filter2")), parse_filter(a.text("fakieFilter")),
                 parse_filter(a.text("mirrorFilter"))};
    p.angle_filter = parse_filter(a.text("angleFilter"));
    p.negate_on_mirror = a.boolean_byte("negateOnMirror", 1) != 0;
    return p;
}

std::optional<UnsupportedOperation> ActionInstance::unsupported() const {
    if (const auto* u = std::get_if<op::Unsupported>(&operation)) return UnsupportedOperation{u->kind, u->name};
    return std::nullopt;
}

namespace {
// action_nodes.rs ActionFactory::operation.
ActionOperation named_operation(graph::OperationKind kind, std::string_view name) {
    using K = graph::OperationKind;
    if (kind == K::Condition && name == "PhysicsRequestsDismount") return op::PhysicsRequestsDismount{};
    if (kind == K::Condition && name == "IsLandingOnBoard") return op::IsLandingOnBoard{};
    if (kind == K::Behavior && name == "CreateMGIntentFromAGIntent") return op::CreateMgIntent{};
    if (kind == K::Behavior && name == "CreateMGTimeIntentFromAGIntent") return op::CreateMgTimeIntent{};
    if (kind == K::Behavior && name == "CreateConstMGIntent") return op::CreateConstMgIntent{};
    if (kind == K::Behavior && name == "BoardAdjust") return op::BoardAdjust{};
    if (kind == K::Behavior && name == "JuiceHook") return op::JuiceHook{};
    if (kind == K::Behavior && name == "BodyFlippingSignal") return op::BodyFlippingSignal{};
    return op::Unsupported{kind, std::string(name)};
}
} // namespace

std::optional<ActionInstance> ActionFactory::create(graph::OperationKind kind, graph::Node,
                                                    const graph::Attributes& attributes) {
    const auto name = attributes.text("name");
    if (!name) throw std::runtime_error("operation has no name attribute");
    ActionInstance instance{op::Unsupported{}, parse_parameter(attributes), {}};
    if (kind == graph::OperationKind::Condition) {
        if (auto extra = parse_extra_condition(attributes)) instance.operation = op::ExtraCondition{std::move(*extra)};
        else if (auto core = parse_core_condition(attributes)) instance.operation = op::Condition{std::move(*core)};
        else instance.operation = named_operation(kind, *name);
    } else if (kind == graph::OperationKind::Behavior && *name == "CreateTrickIntentFromGesture") {
        op::CreateTrickIntentFromGesture trick;
        try {
            trick.group = input::parse_gesture_group(attributes.text("group").value_or("Square"));
        } catch (const std::invalid_argument& error) {
            throw std::runtime_error(error.what());
        }
        if (const auto override_name = attributes.text("override")) trick.override_name = std::string(*override_name);
        instance.operation = std::move(trick);
    } else if (kind == graph::OperationKind::Behavior && *name == "PrintText2D") {
        instance.operation = op::PrintText{std::string(attributes.text("text").value_or(""))};
    } else {
        instance.operation = named_operation(kind, *name);
    }
    return instance;
}

void ActionFactory::add_parameter(ActionInstance& instance, const graph::Attributes& attributes) {
    instance.parameters.push_back(parse_parameter(attributes));
}

} // namespace skate3::anim::action
