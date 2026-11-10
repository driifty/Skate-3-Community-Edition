#include "skate3/anim/input/listener.hpp"
#include "skate3/anim/input/native_math.hpp"

namespace skate3::anim::input {

InputListener::InputListener(std::optional<GestureInput> gestures) : gestures_(std::move(gestures)) {
    controller_.initialize();
}

TickIntents InputListener::tick(ActionMap& map, const ListenerContext& context) {
    controller_.update(map, context.timestep, context.state_502, context.state_104, context.magnitude_held);
    TickIntents out;
    // 82594310 clears the AG map (82BC1B68) before Listener::Fill.
    const auto publish = [&](const Intent& intent) {
        out.action_intents.insert(intent.name, intent.value);
        out.published.push_back({std::string(intent.name), intent.value});
    };
    for (const auto& i : produce_riding(controller_, context.actor_flags, context.preferences)) publish(i);
    for (const auto& i : produce_manual(controller_, context.actor_flags)) publish(i);
    for (const auto& i : produce_gameplay_gestures(controller_)) publish(i);
    for (Intent i : produce_wipeout(controller_, context.actor_flags, context.physical_capabilities_204)) {
        if (context.reverse_wipeout_control_x && i.name == "WipeoutControlX") i.value = -i.value;
        publish(i);
    }
    for (const auto& i : produce_anticipation(controller_)) publish(i);
    for (const auto& i : produce_trick(controller_, context.actor_flags, rust_reference_trick_)) publish(i);
    if (gestures_) {
        const auto& words = controller_.words();
        const std::array<std::array<float, 2>, 2> axes{{{bits(words[7]), bits(words[8])}, {bits(words[9]), bits(words[10])}}};
        out.gestures = gestures_->publish(axes, context.gesture_difficulty, context.actor_flags, context.physical_state,
                                          out.action_intents, out.published);
    }
    for (const auto& i : produce_grind(controller_)) publish(i);
    if (context.offboard_observation)
        for (const auto& i : produce_offboard_analog(controller_, *context.offboard_observation)) publish(i);
    for (const auto& i : produce_offboard_discrete(controller_, context.actor_flags, context.air_reckoning_active,
                                                   context.object_move ? &*context.object_move : nullptr))
        publish(i);
    // ==== skate3-phys ==== NoInput after every producer (Skate 2 port's Skate 3 animation_phase.rs; TU3 8259ADC8).
    const bool pushing = out.action_intents.contains("NewPush") || out.action_intents.contains("Pushing");
    if (no_input(controller_, pushing, context.air_reckoning_active)) publish({"NoInput", 1.0f});
    return out;
}

std::optional<GameplayActions> PadInput::tick(const std::array<std::optional<XboxState>, device_slots>& states,
                                              const std::array<bool, device_slots>& subtype_7, std::size_t device) {
    // 8296D288/8296D0D0: write the inactive cache, publish one batch.
    const std::size_t next = active_ ^ 1u;
    for (std::size_t slot = 0; slot < device_slots; ++slot) {
        if (states[slot]) {
            // ==== skate3-phys ==== gameplay reads the line after PlayerInputData Pack / Unpack (82898920 -> 82695438).
            const auto converted = convert_xbox(*states[slot], subtype_7[slot] ? 1 : 0);
            const auto values = round_trip_ ? player_input_round_trip(converted) : converted;
            cache_[next][slot] = HistoryRecord(values);
        } else {
            cache_[next][slot].clear_count();
        }
    }
    active_ = next;
    history_.publish(cache_[active_]);
    // 82699230 drains first, then updates each Pad once.
    if (!history_.drain_to_latest(pads_)) return std::nullopt;
    return GameplayActions::from_pad(pads_.at(device));
}

} // namespace skate3::anim::input
