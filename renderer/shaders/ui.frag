#version 450
#extension GL_EXT_nonuniform_qualifier : require
layout(set = 0, binding = 0) uniform texture2D images[];
layout(set = 0, binding = 1) uniform sampler image_samplers[2];
layout(push_constant) uniform UiPush { uint sampler_id; } pc;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 colour;
layout(location = 2) flat in uint texture_id;
layout(location = 0) out vec4 out_colour;
void main() {
    uint image_index = texture_id == 0xffffffffu ? 0u : texture_id + 1u;
    out_colour = texture(sampler2D(images[nonuniformEXT(image_index)], image_samplers[pc.sampler_id]), uv) * colour;
}

