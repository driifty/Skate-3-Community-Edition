#version 450
#extension GL_EXT_nonuniform_qualifier : require
// skate.Park ribbon labels: font_FontPS (shaders_final.big, the 32-bit font type 2 that cFont::LoadTexture 0x82807EA0 sets; RECOVERED,
// research/park_editor/remaining.md 6.3.2): oC0 = tfetch2D(i_textureSampler, uv) * i_colour. The atlas is the font's .rx2 (data/fe/fonts,
// the same file the port's APT text uses) in the APT texture table (images[texture + 1]); sampler: the table's clamp sampler (INFERRED:
// the font effect's sampler state was not read).
layout(set = 0, binding = 0) uniform texture2D images[];
layout(set = 0, binding = 1) uniform sampler image_samplers[2];
layout(push_constant) uniform LabelPush { mat4 view_projection; uint sampler_id; float aspect; uint pad0; uint pad1; } pc;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 colour;
layout(location = 2) flat in uint texture_id;
layout(location = 0) out vec4 out_colour;
void main() {
    out_colour = texture(sampler2D(images[nonuniformEXT(texture_id + 1u)], image_samplers[pc.sampler_id]), uv) * colour;
}
