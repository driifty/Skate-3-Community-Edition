#version 450
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#include "paint_glow.glsl"

layout(set=0,binding=0) uniform texture2D textures[];
layout(set=0,binding=1,std430) readonly buffer Materials { uvec4 materials[]; };
layout(set=0,binding=2) uniform sampler samplers[4];
layout(location=0) in vec2 uv;
layout(location=2) flat in uint material;
layout(location=3) in vec2 decal_uv;
layout(location=0) out vec4 emission;

void main() {
    const uvec4 base = materials[3u*material];
    const uvec4 detail = materials[3u*material+1u];
    float coverage = 1.0;
    if (base.z != 0u) {
        const float a = texture(sampler2D(textures[nonuniformEXT(base.x)],samplers[0]),uv).a;
        if (base.z == 1u && a < uintBitsToFloat(base.w)) discard;
        if (base.z == 2u) coverage = a;
    }
    if ((detail.w & 1024u) != 0u && !gl_FrontFacing) discard;
    const bool decal = (detail.w & 2u) != 0u && detail.x != 0u;
    const bool clamp_uv = decal && (detail.w & 1u) != 0u;
    const uint layer = painted_layer(decal ? detail.x : base.x);
    if (layer == 0u) discard;
    const vec4 ink = glow_filtered(layer,paint_glow_pixel(decal ? decal_uv : uv,clamp_uv),clamp_uv);
    if (ink.a == 0.0) discard;
    const float lit = painted_lamp(decal ? detail.x : base.x) ? painted_lamp_level() : 1.0; // a lamp bulb: with the street lamps
    if (lit <= 0.0) discard;
    // Strength is squared for additional control over low and mid settings. The compositing gain
    // is applied after filtering so the scene's LDR target never clips the emission source.
    emission = vec4(ink.rgb * ink.a * coverage * lit, 0.0);
}
