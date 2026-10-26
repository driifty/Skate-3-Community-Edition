#version 450
// HOST: rebuild the CSM atlas as the translated blur programs read it. TU3
// samples the D24S8 surface (format 0x2D200196) through an 8888 view, and
// their ucode rebuilds depth as w*255/256 + x*255/65536 + y*255/2^24 and takes
// the stencil coverage from z (research/SHADOWS.md). No game math here.
layout(set = 0, binding = 0) uniform texture2D atlas_depth;
layout(set = 0, binding = 1) uniform utexture2D atlas_stencil;
layout(set = 0, binding = 2) uniform sampler point_sampler;
layout(location = 0) out vec4 bytes;
void main() {
    const ivec2 p = ivec2(gl_FragCoord.xy);
    const float depth = texelFetch(sampler2D(atlas_depth, point_sampler), p, 0).r;
    const uint d24 = uint(round(clamp(depth, 0.0, 1.0) * 16777215.0));
    const uint stencil = texelFetch(usampler2D(atlas_stencil, point_sampler), p, 0).r;
    bytes = vec4(float((d24 >> 8) & 255u), float(d24 & 255u), float(stencil & 255u), float(d24 >> 16)) / 255.0;
}
