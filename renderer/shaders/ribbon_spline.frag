#version 450
#extension GL_EXT_nonuniform_qualifier : require
// skate.Park location ribbons: the `spline` effect's pixel programs (shaders_final.big, read with tools/shader_math.py's translator;
// RECOVERED, research/park_editor/remaining.md 6.3). Interpolants from spline_defaultVS: o0 = i_intensity (c149), o1.xy = the texture
// coordinate, o1.z = the clip fade min(1 - sat((z - clip.z) / clip.w), sat((z - clip.x) / clip.y)). The vertex colour carries
// i_intensity.x / .y in r / g and the fade in a.
//   spline_defaultPS (83084C3C): rgb = sqrt(|tex.rgb^2 * i_intensity.x * (1 / tex.a) * fade|), a = 1 (the `max oC0._001` write)
//   spline_darkenPS  (83084C38): rgb = sqrt(|tex.rgb^2 * i_intensity.y|), a = sqrt(|tex.a * i_intensity.y * fade|)
// pc.mask = 1: the `*_maskstencil` techniques' depth-stencil state 8307DDF0 (stencil NOTEQUAL 0x80): the fragment is dropped where the
// stencil-128 mark (HOST: a colour mark, blur_images[1], made before the scene pass for these draws) holds 128.
// HOST (the HUD Colours mod): pc.tint.w = 1 swaps the texture's blues to pc.tint.rgb as the HUD does (ui.frag recolour), so a ribbon
// follows the picked HUD colour; other hues (the red finish gate) and the white core stay.
layout(set = 0, binding = 0) uniform texture2D images[];
layout(set = 0, binding = 1) uniform sampler image_samplers[2];
layout(set = 1, binding = 0) uniform sampler2D stencil_mark;
layout(push_constant) uniform RibbonPush { mat4 view_projection; uint sampler_id; uint program; uint mask; uint pad; vec4 tint; } pc;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 colour;
layout(location = 2) flat in uint texture_id;
layout(location = 0) out vec4 out_colour;
// ui.frag's recolour (render::recolour_ui_colour) for the blue theme: hue 170..235, saturation >= 0.25 -> min + chroma x the colour.
vec3 indicator_recolour(vec3 c, vec3 p) {
    const float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), chroma = hi - lo;
    const float sat = hi > 0.0 ? chroma / hi : 0.0;
    float hue = 0.0;
    if (chroma > 0.0) {
        if (hi == c.r) hue = 60.0 * ((c.g - c.b) / chroma);
        else if (hi == c.g) hue = 60.0 * ((c.b - c.r) / chroma + 2.0);
        else hue = 60.0 * ((c.r - c.g) / chroma + 4.0);
        if (hue < 0.0) hue += 360.0;
    }
    return sat >= 0.25 && hue >= 170.0 && hue <= 235.0 ? vec3(lo) + chroma * p : c;
}
void main() {
    if (pc.mask != 0u && abs(texelFetch(stencil_mark, ivec2(gl_FragCoord.xy), 0).r - 128.0 / 255.0) < 0.5 / 255.0) discard;
    vec4 t = texture(sampler2D(images[nonuniformEXT(texture_id + 1u)], image_samplers[pc.sampler_id]), uv);
    if (pc.tint.w > 0.0) t.rgb = indicator_recolour(t.rgb, pc.tint.rgb);
    if (pc.program == 1u) {
        // rcp of 0 is +inf on Xenos and 0 * inf = 0 there (the colour channels of a transparent texel stay 0): a large finite
        // reciprocal keeps both (the UNORM target clamps the rest).
        vec3 c = t.rgb * t.rgb * colour.r * (1.0 / max(t.a, 1e-30)) * colour.a;
        out_colour = vec4(sqrt(abs(c)), 1.0);
    } else {
        out_colour = vec4(sqrt(abs(t.rgb * t.rgb * colour.g)), sqrt(abs(t.a * colour.g * colour.a)));
    }
}
