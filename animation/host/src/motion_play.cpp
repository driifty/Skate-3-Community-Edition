#include "skate3/anim/motion_play.hpp"
#include <bit>

namespace skate3::anim {

AttributeName attribute_key(const graph::Attributes& a, std::string_view name, std::string_view fallback) {
    return encode_name(a.text(name).value_or(fallback));
}

TransitionSettings transition_from(const graph::Attributes& a) {
    TransitionSettings t;
    const auto type = a.text("transType").value_or("");
    t.kind = type == "play" ? 1u : type == "sequence" ? 4u : type == "channelblend" ? 3u : 2u;
    t.seconds = std::bit_cast<float>(a.float_bits("time", 0x3e4ccccdu));
    t.under = a.boolean_byte("transitionUnder", 0) != 0 ? 1u : 0u;
    t.matching = a.boolean_byte("blendWithCurrentFrame", 0) != 0 ? 1u
                 : a.boolean_byte("blendMatchPhase", 0) != 0    ? 2u
                 : a.boolean_byte("blendMatchFrame", 0) != 0    ? 3u
                                                                : 0u;
    t.use_channels_from_weights = a.boolean_byte("useChannelFromWeights", 0) != 0;
    return t;
}

PlayAnimation play_animation_from(const graph::Attributes& a) {
    PlayAnimation p;
    p.animation = std::string(a.text("anim").value_or(""));
    if (const auto v = a.text("switchAnim")) p.switch_animation = std::string(*v);
    if (const auto v = a.text("mirrorAnim")) p.mirror_animation = std::string(*v);
    if (const auto v = a.text("noBoardAnim")) p.no_board_animation = std::string(*v);
    p.playback_speed = std::bit_cast<float>(a.float_bits("playBackSpeed", std::bit_cast<std::uint32_t>(1.f)));
    p.apply_posture = a.boolean_byte("applyPosture", 1) != 0;
    p.transition = transition_from(a);
    return p;
}

PlaybackParameter play_parameter_from(const graph::Attributes& a) {
    PlaybackParameter p;
    const auto from = a.text("from").value_or("");
    if (from == "intent") {
        p.source = ParameterSourceKind::MotionIntent;
        p.intent = std::string(a.text("intent").value_or(""));
    } else if (from == "lastAnim") {
        p.source = ParameterSourceKind::LastAnimation;
        p.last_attribute = attribute_key(a, "attribute", "");
    } else {
        p.source = ParameterSourceKind::FilteredIntent;
        p.intent = std::string(a.text("filteredIntent").value_or(""));
    }
    if (const auto rename = a.text("rename")) {
        const auto key = encode_name(*rename);
        if (key != encode_name("")) p.rename = key;
    }
    if (const auto* d = a.get("defaultValue")) p.default_value = std::bit_cast<float>(d->float_bits);
    p.normalized = p.source != ParameterSourceKind::LastAnimation && a.boolean_byte("normalize", 0) != 0;
    return p;
}

} // namespace skate3::anim
