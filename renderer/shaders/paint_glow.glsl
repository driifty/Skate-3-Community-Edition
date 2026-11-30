layout(set = 0, binding = 17, std430) readonly buffer GlowPaint { uint glow_words[]; };

uint painted_layer(uint texture_id) {
    if (texture_id == 0u || texture_id >= 65536u) return 0u;
    return glow_words[texture_id] & 0x7fffffffu;
}
// A Glow Painter lamp texture (bit 31 of its lookup word): lit with the street lamps (vk_renderer.cpp write_glow_paint).
bool painted_lamp(uint texture_id) {
    return texture_id != 0u && texture_id < 65536u && (glow_words[texture_id] & 0x80000000u) != 0u;
}
// How lit the painted lamps are this frame, 0..1 (word 0, written by vk_renderer.cpp every frame).
float painted_lamp_level() { return clamp(uintBitsToFloat(glow_words[0]), 0.0, 1.0); }

vec4 glow_texel(uint layer, ivec2 point, bool clamp_uv) {
    const ivec2 p = clamp_uv ? clamp(point,ivec2(0),ivec2(511)) : (point & 511);
    const uint at = uint(p.y * 512 + p.x);
    const vec4 ink = unpackUnorm4x8(glow_words[65536u + (layer - 1u) * 262144u + at]);
    return vec4(ink.rgb * ink.a, ink.a);
}

vec2 paint_glow_pixel(vec2 uv, bool clamp_uv) {
    return (clamp_uv ? clamp(uv,0.0,1.0) : fract(uv)) * 512.0 - 0.5;
}

vec4 glow_filtered(uint layer, vec2 pixel, bool clamp_uv) {
    const ivec2 p = ivec2(floor(pixel));
    const vec2 f = fract(pixel);
    return mix(mix(glow_texel(layer,p,clamp_uv),glow_texel(layer,p+ivec2(1,0),clamp_uv),f.x),
               mix(glow_texel(layer,p+ivec2(0,1),clamp_uv),glow_texel(layer,p+ivec2(1,1),clamp_uv),f.x),f.y);
}
