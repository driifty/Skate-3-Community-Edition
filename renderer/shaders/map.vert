#version 450
layout(set=0,binding=1,std430) readonly buffer Materials {uvec4 materials[];};
#if defined(SKATE3_NATIVE_CHARACTER) || defined(SKATE3_NATIVE_WORLD)
#extension GL_EXT_nonuniform_qualifier : require
layout(set=0,binding=0) uniform texture2D textures[];
layout(set=0,binding=2) uniform sampler samplers[4];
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
layout(location = 12) in float in_binormal_z; // S3SKTR05 aliases the final four vertex bytes as float

// The frame block (map.frag ShadowFrame, binding 10): only g_fAnimationTime, its `water_time` member (GraphicsMan+0x443D0, device
// parameter 0xE5A76988, written by Sk8::WorldPresentation::Update 0x82791628; vk_renderer.cpp ShadowUniform asserts the offset).
layout(set = 0, binding = 10, std140) uniform ShadowFrame { layout(offset = 336) vec4 water_time; } s3_frame;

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
// HOST: the split world variant (SKATE3_MAP_SPLIT without SKATE3_NATIVE_CHARACTER, the world map pipelines) has no character fog: only
// the character programs read it, and the world variant of map.frag has no input for it (docs/rendering/WORLD_MATERIALS.md).
#if !defined(SKATE3_MAP_SPLIT) || defined(SKATE3_NATIVE_CHARACTER)
#define SKATE3_MAP_FOG 1
layout(location = 7) out vec4 native_fog;
#endif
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
    // Input bridge until original native vertex fetches are patched. The native
    // character VS (e.g. cacstamp_shift_defaultVS o1..o3) publishes authored T, B
    // and cross(T,B), which is the authored outward normal. Bundles without
    // authored T/B (board V2/V3, character V1/V4) only carry a UV-derived int8 T
    // whose w is the UV handedness, so cross(T, cross(N,T)*w) = w*N: every
    // mirrored-UV face would be lit inside out (the deck's whole top and bottom
    // are w = -1). Publish the bundle's authored normal for N instead; T/B stay
    // the explicit HOST reconstruction (normal-map xy orientation unverified).
    native_t=in_tangent.xyz;native_b=cross(in_normal,native_t)*in_tangent.w;native_n=in_normal;
    if((materials[3u*in_material+1u].w&32u)!=0u){
        native_t=in_normal;native_b=vec3(in_decal_uv,in_binormal_z);native_n=cross(native_t,native_b);
        world_normal=native_n;world_tangent=vec4(native_t,1);
    }
    if((materials[3u*in_material+1u].w&64u)!=0u){
        // The converted map stores B in its signed-byte frame, not T.
        native_n=in_normal;native_b=in_tangent.xyz;
        native_t=cross(native_b,native_n)*in_tangent.w;
    }
    if((materials[3u*in_material+1u].w&2048u)!=0u){
        // visual_material_flags::uv_scroll. RECOVERED, TU3 scrollincandescent_defaultVS (shaders_final.big, translated listing):
        //   10  mul r1.x, c9.xxxx, c7.xxxx      g_fAnimationTime.x * i_uAnimationSpeed.x
        //   11  maxs r0._, c9.xx                (g_fAnimationTime.x)
        //   12  muls_prev r1._y__, c8.x         * i_vAnimationSpeed.x
        //   13  add r1.xy__, r1.xyyy, r0.yzzz   + the first uv set
        //   14  max o0, r1, r1                  o0 = (scrolled uv, second uv set)
        // A product then a sum (no fused multiply-add). The bank (viewer/src/retail_world.cpp) holds the material's speeds in words 28
        // / 29. HOST bridge: this uv is TU3's (u, 1 - v) (map.frag native inputs[0]), so the v term is subtracted here.
        uint profile=materials[3u*in_material+2u].w;
        uint index=(in_material-1u)*96u+28u;
        float speed_u=uintBitsToFloat(packUnorm4x8(texelFetch(sampler2D(textures[nonuniformEXT(profile)],samplers[0]),ivec2(index%256u,index/256u),0)));
        index+=1u;
        float speed_v=uintBitsToFloat(packUnorm4x8(texelFetch(sampler2D(textures[nonuniformEXT(profile)],samplers[0]),ivec2(index%256u,index/256u),0)));
        precise float du=s3_frame.water_time.x*speed_u;
        precise float dv=s3_frame.water_time.x*speed_v;
        precise float u=in_uv.x+du;
        precise float v=in_uv.y-dv;
        uv=vec2(u,v);
    }
    if((materials[3u*in_material+1u].w&128u)!=0u){
        uint profile=materials[3u*in_material+2u].w;
        uint index=(in_material-1u)*96u+20u; // retail_world.cpp words_per_material
        float anchor=uintBitsToFloat(packUnorm4x8(texelFetch(sampler2D(textures[nonuniformEXT(profile)],samplers[0]),ivec2(index%256u,index/256u),0)));
        gl_Position=pc.view_projection*vec4(in_position+vec3(pc.camera_position.x,anchor,pc.camera_position.z),1);
        gl_Position.z=0.0000001*gl_Position.w; // reference reverse-Z far placement
    }
#ifdef SKATE3_MAP_FOG
    native_fog=vec4(0,0,0,1);
#endif
#ifdef SKATE3_NATIVE_CHARACTER
    uint profile=materials[3u*in_material+2u].w;
    if(profile!=0u&&(materials[3u*in_material+1u].w&8u)!=0u){vec4 ramp=native_strip4(profile,1056),colour=native_strip4(profile,1060);
        precise float distance_to_view=length(in_position-pc.camera_position.xyz);
        precise float scaled=distance_to_view*ramp.x;
        precise float phase=clamp(scaled+ramp.y,0.0,1.0);
        precise float fog_amount=exp2(log2(phase)*ramp.z);
        native_fog=vec4(fog_amount*colour.rgb,1.0+fog_amount*colour.w);
    }
#endif
}
