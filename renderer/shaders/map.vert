#version 450
#ifdef SKATE3_NATIVE_CHARACTER
#extension GL_EXT_nonuniform_qualifier : require
layout(set=0,binding=0) uniform texture2D textures[];
layout(set=0,binding=1,std430) readonly buffer Materials {uvec4 materials[];};
layout(set=0,binding=2) uniform sampler samplers[3];
float native_strip(uint id,int index){return uintBitsToFloat(packUnorm4x8(texelFetch(sampler2D(textures[nonuniformEXT(id)],samplers[0]),ivec2(index,0),0)));}
vec4 native_strip4(uint id,int index){return vec4(native_strip(id,index),native_strip(id,index+1),native_strip(id,index+2),native_strip(id,index+3));}
#endif
// Visual map geometry from the converted .skate intermediate. Authored space, unchanged.
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec2 in_lightmap_uv;
layout(location = 3) in uint in_material;
layout(location = 4) in vec2 in_decal_uv;
layout(location = 5) in vec3 in_normal;
layout(location = 6) in vec4 in_tangent; // int8 frame: xyz tangent, w handedness (0 when absent)

layout(push_constant) uniform Push {
    mat4 view_projection;
    vec4 camera_position;
    uvec4 mode;   // x map view
    uvec4 extra;  // x render width, y exposure (float bits), w glass response
} pc;

layout(location = 0) out vec2 uv;
layout(location = 1) out vec2 lightmap_uv;
layout(location = 2) flat out uint material;
layout(location = 3) out vec2 decal_uv;
layout(location = 4) out vec3 world_position;
layout(location = 5) out vec3 world_normal;
layout(location = 6) out vec4 world_tangent;
layout(location = 7) out vec4 native_fog;
layout(location = 8) out vec3 native_n;
layout(location = 9) out vec3 native_t;
layout(location = 10) out vec3 native_b;
layout(location = 11) out vec2 native_uv2;

void main() {
    gl_Position = pc.view_projection * vec4(in_position, 1.0);
    uv = in_uv;                        // writer's V flip and row flip cancel: sample as stored
    lightmap_uv = abs(in_lightmap_uv); // sign bits carry frame data (pipeline convention)
    native_uv2 = in_lightmap_uv;       // character UV1: preserve signed authored coordinates
    decal_uv = in_decal_uv;            // third UV set (decal role)
    material = in_material;
    world_position = in_position;      // map geometry is authored in world space
    world_normal = in_normal;
    world_tangent = in_tangent;
    // Input bridge until original native vertex fetches are patched. Match the
    // native VS's cross(T,B) publication before interpolation, not derivatives
    // constructed from a fragment after rasterization.
    native_t=in_tangent.xyz;native_b=cross(in_normal,native_t)*in_tangent.w;native_n=cross(native_t,native_b);
    native_fog=vec4(0,0,0,1);
#ifdef SKATE3_NATIVE_CHARACTER
    uint profile=materials[3u*in_material+2u].w;
    if(profile!=0u){vec4 ramp=native_strip4(profile,1056),colour=native_strip4(profile,1060);
        precise float distance_to_view=length(in_position-pc.camera_position.xyz);
        precise float scaled=distance_to_view*ramp.x;
        precise float phase=clamp(scaled+ramp.y,0.0,1.0);
        precise float fog_amount=exp2(log2(phase)*ramp.z);
        native_fog=vec4(fog_amount*colour.rgb,1.0+fog_amount*colour.w);
    }
#endif
}
