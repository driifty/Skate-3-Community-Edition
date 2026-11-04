#version 450
#extension GL_EXT_nonuniform_qualifier : require
// Retail visualindicator_defaultPS: rgb = sqrt(tex.rgb^2 * i_colortint.rgb * m_params.y) (then the game's fog and
// tonemap, not applied here: HOST), a = tex.a * i_colortint.a. The vertex colour carries sqrt(tint * m_params.y)
// in rgb and the tint alpha in a, so rgb = tex.rgb * colour.rgb.
layout(set = 0, binding = 0) uniform texture2D images[];
layout(set = 0, binding = 1) uniform sampler image_samplers[2];
layout(push_constant) uniform RibbonPush { mat4 view_projection; uint sampler_id; } pc;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 colour;
layout(location = 2) flat in uint texture_id;
layout(location = 0) out vec4 out_colour;
void main() {
    vec4 t = texture(sampler2D(images[nonuniformEXT(texture_id + 1u)], image_samplers[pc.sampler_id]), uv);
    out_colour = vec4(t.rgb * colour.rgb, t.a * colour.a);
}
