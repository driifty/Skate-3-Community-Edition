#version 450
#extension GL_EXT_nonuniform_qualifier : require
// Retail particles (Sk8::ParticleSystem, research/PARTICLES.md): the lionREC effect's `default` technique (82CDE0F8).
// lionREC_RenderPS: oC0 = tfetch2D(i_textureSampler, uv) * colour (all four channels; the vertex colour is the particle's D3DCOLOR,
// CreateColorRGBA8 82D9A1B8). Blend state 8307DECC (82CF74F0..82CF7574): alpha test GREATEREQUAL ref 1 (= 1/255), alpha blend on.
// The vertex program (lionREC_RenderVS: oPos = g_matVP . p, colour and uv passed through) is ribbon.vert.
layout(set = 0, binding = 0) uniform texture2D images[];
layout(set = 0, binding = 1) uniform sampler image_samplers[2];
layout(push_constant) uniform RibbonPush { mat4 view_projection; uint sampler_id; } pc;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 colour;
layout(location = 2) flat in uint texture_id;
layout(location = 0) out vec4 out_colour;
void main() {
    vec4 c = texture(sampler2D(images[nonuniformEXT(texture_id + 1u)], image_samplers[pc.sampler_id]), uv) * colour;
    if (c.a < 1.0 / 255.0) discard; // alpharef 1, GREATEREQUAL
    out_colour = c;
}
