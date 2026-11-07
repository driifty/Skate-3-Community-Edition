#version 450
// TU3 postfx_edgedetectstencilPS (postfx technique 0x9F45916F, run by PostFX 0x827F7928 when active effect 0x200 is set, i.e.
// RenderMan+0xDDF = GodHand cursor+12, 0x8288DBC8 / 0x8288DF10), re-expressed from the translated listing (RECOVERED):
// 9 taps on a 3 x 3 grid at f_EdgeOffset; a tap counts when its stencil reads 128 (|s - 0.50196| < 0.05) and gives
// saturate(100 (|L + R - 2C| + |U + D - 2C|) - 1) from its 4 neighbours at f_EdgeOffset; out.rgb = source.rgb + (sum / 9)
// f_HighlightColour.rgb (RenderMan+0xE00: selection[0] valid / selection[3] invalid), out.a = source.a. The source add is the
// pipeline's additive blend here. f_EdgeOffset = post_fx/edgedetect E5E6683FC59F2177 (2.0 pixels) / target size.
layout(set = 0, binding = 0) uniform sampler2D marks; // park_mask.frag: 128 / 255 on the marked silhouettes, 0 elsewhere
layout(push_constant) uniform EdgePush { vec4 offset; vec4 colour; } pc; // offset.xy: the edge offset in target pixels
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 out_colour;

float mark(ivec2 p) { return texelFetch(marks, clamp(p, ivec2(0), textureSize(marks, 0) - 1), 0).r; }

float tap(ivec2 p, ivec2 o) {
    const float c = mark(p);
    if (!(0.05 > abs(c - 0.501960814))) return 0.0; // literals c255.x, c254.y
    const float g = abs(mark(p - ivec2(o.x, 0)) + mark(p + ivec2(o.x, 0)) - 2.0 * c)
                  + abs(mark(p + ivec2(0, o.y)) + mark(p - ivec2(0, o.y)) - 2.0 * c);
    return clamp(g * 100.0 - 1.0, 0.0, 1.0); // literals c254.x 100, c255.w -1
}

void main() {
    const ivec2 p = ivec2(gl_FragCoord.xy), o = ivec2(pc.offset.xy);
    float sum = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) sum += tap(p + ivec2(i * o.x, j * o.y), o);
    out_colour = vec4(sum * 0.111111112 * pc.colour.rgb, 0.0); // literal c255.z 1/9
}
