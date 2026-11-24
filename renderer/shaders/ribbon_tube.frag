#version 450
#extension GL_EXT_nonuniform_qualifier : require
// SPDX-License-Identifier: GPL-3.0-only
// HOST (Graphics Overhaul's Neon Indicators; not TU3): the glowing tube of a location ribbon (ribbon_tube.vert). A lit neon tube:
// emissive, its colour at the edges and a white-hot core where it faces the camera, with a faint glint of the sky along its top
// (the glass); drawn after the ribbon's own glow strips, which glow round it. Opacity sqrt(TU3's clip fade): the strips' brightness
// falls the same way (spline_defaultPS: sqrt(c^2 x fade)). The colour is the ribbon texture's own (the retail blue, a race finish's
// red), swapped to the HUD Colours mod's colour as the strips are (ribbon_spline.frag).
// Also the neon paths (neon_path.vert: the follow trail, the follow endpoint arrow, a skater's trail), whose own colour wins.
// pc.program 1, the bloom (a neon sign's glow in the air round it): the shell 4 x the tube's radius (ribbon_tube.vert), added on top
// after the tubes: exp(-k (d / R)^2) of the distance d of the view ray from the tube's axis (d / R = sqrt(1 - facing^2) on the shell),
// in the tube's colour, x Graphics Overhaul's Light Bloom (bloom, 0..2; 1 = a small glow).
layout(set = 0, binding = 0) uniform texture2D images[];
layout(set = 0, binding = 1) uniform sampler image_samplers[2];
layout(push_constant) uniform RibbonPush { mat4 view_projection; uint sampler_id; uint program; uint mask; uint block; vec4 tint; } pc;
layout(location = 0) in vec3 world_position;
layout(location = 1) in vec3 world_normal;
layout(location = 2) in float along;
layout(location = 3) in float fade;
layout(location = 4) flat in uint texture_id;
layout(location = 5) in vec3 view;
layout(location = 6) flat in float intensity;
layout(location = 7) flat in float bloom;
layout(location = 8) flat in vec4 colour_override; // a neon path's own colour (w > 0: neon_path.vert), used as it is
layout(location = 0) out vec4 out_colour;

// ribbon_spline.frag's indicator_recolour (ui.frag's blue-theme swap).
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
float saturation(vec3 c) {
    const float hi = max(c.r, max(c.g, c.b));
    return hi > 0.0 ? (hi - min(c.r, min(c.g, c.b))) / hi : 0.0;
}

void main() {
    const vec3 n = normalize(world_normal), v = normalize(view);
    const float facing = dot(n, v);
    if (facing < -0.05) discard; // the far half (the near half covers it)
    const float f = clamp(facing, 0.0, 1.0);
    // The tube's hue: the strip texture across its width (v = 0.5 is the middle of the glow), the most saturated of three rows,
    // at full brightness (spline_defaultPS divides by alpha: the texture is premultiplied).
    vec3 hue = vec3(0.0);
    float best = -1.0;
    for (int k = 0; k < 3; ++k) {
        const vec4 t = texture(sampler2D(images[nonuniformEXT(texture_id + 1u)], image_samplers[pc.sampler_id]),
                               vec2(along, 0.5 - 0.12 * float(k)));
        const vec3 c = t.rgb / max(t.a, 1e-3);
        const float s = saturation(c) * max(c.r, max(c.g, c.b));
        if (s > best) { best = s; hue = c; }
    }
    hue /= max(max(hue.r, max(hue.g, hue.b)), 1e-3);
    if (pc.tint.w > 0.0) hue = indicator_recolour(hue, pc.tint.rgb);
    if (colour_override.w > 0.0) hue = colour_override.rgb / max(max(colour_override.r, max(colour_override.g, colour_override.b)), 1e-3);
    if (pc.program == 1u) {
        const float glow = exp(-6.0 * (1.0 - f * f)) * 0.3 * bloom * sqrt(clamp(fade, 0.0, 1.0));
        out_colour = vec4(mix(hue, vec3(1.0), 0.2) * glow, 0.0);
        return;
    }
    // neon: the colour at full strength at the edges, white-hot along the middle
    const float core = smoothstep(0.25, 0.95, f);
    vec3 c = mix(hue, mix(hue, vec3(1.0), 0.8), core);
    c *= 0.88 + 0.12 * f;
    // the glass: a faint reflection of the sky along the upper side
    const vec3 r = reflect(-v, n);
    c += vec3(0.35) * pow(max(r.y, 0.0), 24.0) * (1.0 - core);
    out_colour = vec4(min(c * clamp(intensity, 0.75, 1.25), vec3(1.0)), sqrt(clamp(fade, 0.0, 1.0)));
}
