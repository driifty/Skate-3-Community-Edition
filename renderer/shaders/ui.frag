#version 450
#extension GL_EXT_nonuniform_qualifier : require
layout(set = 0, binding = 0) uniform texture2D images[];
layout(set = 0, binding = 1) uniform sampler image_samplers[2];
// text / glow: the HOST HUD colour picker's colours (render::ui_palette, render/ui.hpp).
layout(push_constant) uniform UiPush { uint sampler_id; uint pad0; uint pad1; uint pad2; vec4 text; vec4 glow; } pc;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 colour;
layout(location = 2) flat in uint texture_id;
layout(location = 0) out vec4 out_colour;
// render::recolour_ui_colour (render/ui.hpp): swap the retail blue theme to the picked colour, keeping min / max.
vec3 recolour(vec3 c, uint flags) {
    const vec3 p = (flags & 0x20000000u) != 0u ? pc.glow.rgb : pc.text.rgb;
    const float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), chroma = hi - lo;
    const float sat = hi > 0.0 ? chroma / hi : 0.0;
    float hue = 0.0;
    if (chroma > 0.0) {
        if (hi == c.r) hue = 60.0 * ((c.g - c.b) / chroma);
        else if (hi == c.g) hue = 60.0 * ((c.b - c.r) / chroma + 2.0);
        else hue = 60.0 * ((c.r - c.g) / chroma + 4.0);
        if (hue < 0.0) hue += 360.0;
    }
    const bool blue = sat >= 0.25 && hue >= 170.0 && hue <= 235.0;
    if ((flags & 0x08000000u) != 0u || blue) return vec3(lo) + chroma * p;
    if ((flags & 0x10000000u) != 0u && sat < 0.25 && hi >= 0.6) return hi * p;
    return c;
}
void main() {
    const bool untextured = texture_id == 0xffffffffu;
    const uint flags = untextured ? 0u : (texture_id & 0x78000000u);
    const uint image_index = untextured ? 0u : (texture_id & ~0x78000000u) + 1u;
    vec4 c = texture(sampler2D(images[nonuniformEXT(image_index)], image_samplers[pc.sampler_id]), uv) * colour;
    if ((flags & 0x40000000u) != 0u) c.rgb = recolour(c.rgb, flags);
    out_colour = c;
}
