#version 450
// TU3 post-effect set 286 (PostFX 0x827F4D28 when RenderMan+0x34786 = the world's IsSkatePark; the set's 0x10 bit is cleared
// unconditionally at 0x827F4FFC, so 0x10E runs): effect 0x100 (0x827F2688, `postfx_visualfxPS`), effect 8 (0x827EE4D8:
// `bloom_dof_motionblur_dof_dowsamplePS`, `bloom_dof_tap9dofMotionBlurPS`, `bloom_dof_tap9dofPS`) and the full uber (ApplyUber
// 0x827F2DC8, `postfx_uberPS`). Re-expressed from the translated listings of the user's shaders_final.big programs (the shader-math
// bundle's .named.xenos.txt, RECOVERED), instruction by instruction: each step names its listing line; Xenos co-issued scalar ops
// read the registers before their vector op writes. Literals are the programs' own (c253..c255). research/park_editor/remaining.md
// 6.2.4.
// HOST resource adapters (not program math): f_depth_texture (the 1152 x 640 D24S8 depth-stencil read as 8888, depth rebuilt from
// three bytes) = the port's reverse-Z depth turned into TU3's D3D depth with the frame's (X, Y) (depth_adapter) and the stencil byte
// = the port's colour mark (park_mask.frag 128 / 255 for the items, park_char_mark.frag 255 for the characters: 8307DDAC);
// the literal texel steps of the 1152 x 640 target (motionblur_dof_dowsamplePS c255.xy) = the port's internal target's texel; the
// D3D half-pixel offset (f_uvOffset) = Vulkan texel centres; f_tint_texture = null in TU3 (only the fast uber sets it) = 0;
// f_overlay_texture (xray.Texture) = 0.5 (with f_OverlayAdd = 0, RECOVERED, its texel does not change the result).
layout(set = 0, binding = 0) uniform sampler2D src0;   // per stage: scene / offscreen / DOF target
layout(set = 0, binding = 1) uniform sampler2D src1;   // visualfx: f_bloom_texture; uber: f_dof_texture
layout(set = 0, binding = 2) uniform sampler2D depth;  // the port's scene depth (reverse-Z, single-sampled), point sampler
layout(set = 0, binding = 3) uniform sampler2D marks;  // the stencil mark (0, 128 / 255, 255 / 255)
layout(set = 0, binding = 5) uniform sampler2D colour_lut; // ==== colour grade toggle ==== the map's colour cube (1024 x 32, bloom.frag's layout)
layout(set = 0, binding = 4, std140) uniform ParkPostFx {
    vec4 vfx[17];          // postfx_visualfxPS c0..c16 (CTAB order: f_bloomColor .. f_StencilLerpMod)
    vec4 blur_xxx, blur_yyy, blur_www; // VS f_BlurMatrixXXX / YYY / WWW (postfx_blurVS / bloom_dof_blurVS: o1)
    vec4 uber[6];          // postfx_uberPS c0..c5 (f_Hom_Params, f_Hom_Vig_Params, f_ScanlineOffset, f_bTint, f_OverlayAdd, f_FinalMult)
    vec4 taps_mb[9];       // f_sampleOffsets4x4_1 of tap9dofMotionBlurPS (InitWeights_DirBlur9Quadratic, angle 0)
    vec4 taps_dof[9];      // f_sampleOffsets4x4_1 of tap9dofPS (angle pi / 2)
    vec4 depth_adapter;    // HOST: (X, Y, port near plane, 0), X / Y = f_DOFCameraInfoX / Y
    vec4 texel;            // (1 / W, 1 / H) of the full-size target, (1 / w, 1 / h) of the half-size DOF target
    vec4 misc;             // x: bloom scale (HOST --no-bloom comparison: 0)
} u;
layout(push_constant) uniform Push { vec4 target; } pc; // xy: target size, z: stage (0 visualfx, 1 downsample, 2 tap9dofMotionBlur, 3 tap9dof, 4 uber), w: 1 = grade (uber)
layout(location = 0) out vec4 out_colour;

// HOST: TU3's dp3(r.ywx, (1.51991853e-05, 0.99609381, 0.00389099144)) over the D24S8 bytes = its D3D depth, here rebuilt from the
// port's depth: z_view = near / depth, d = Y + X / z_view, clamped as TU3's depth buffer is (cleared to 1.0 = the far plane).
float tu3_depth(vec2 uv) {
    const ivec2 size = textureSize(depth, 0);
    const float pd = texelFetch(depth, clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1), 0).r;
    return pd <= 0.0 ? 1.0 : clamp(u.depth_adapter.y + u.depth_adapter.x * pd / u.depth_adapter.z, 0.0, 1.0);
}
float tu3_stencil(vec2 uv) { // the stencil byte / 255 (r.z of the D24S8-as-8888 read)
    const ivec2 size = textureSize(marks, 0);
    return texelFetch(marks, clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1), 0).r;
}

void main() {
    const int stage = int(pc.target.z);
    // VS o0.zw / o1: the quad's uv at the pixel centre (D3D9-style: j / W, the NDC of the pixel's centre there; HOST: Vulkan puts
    // that NDC at (j + 0.5) / W), o0.xy = uv + f_uvOffset (half a texel of the target: the texel centre = gl_FragCoord / size).
    const vec2 raw = gl_FragCoord.xy / pc.target.xy;
    vec4 r0 = vec4(raw, raw);
    if (stage == 0) {
        // postfx_visualfxPS (effect 0x100 into the offscreen target PostFX+0xEC). c253 = (-0.2, 1, 1.41412354, 2),
        // c254 = (1.51991853e-05, 0.99609381, 0.00389099144, 0.00392156886), c255 = (0.2, 0.3, 0.5, 1).
        const vec4 c253 = vec4(-0.200000003, 1.0, 1.41412354, 2.0);
        const vec4 c255 = vec4(0.200000003, 0.300000012, 0.5, 1.0);
        vec4 r1 = vec4(raw.x * u.blur_xxx.xyz + raw.y * u.blur_yyy.xyz + u.blur_www.xyz, 0.0); // VS o1 (interpolated)
        vec4 r2, r3, r4, r5, r6;
        r2.z = tu3_stencil(r0.xy);                                   //  4 tfetch2D r2, tf1 (f_depth_texture): stencil byte
        r4.xyz = texture(src0, r0.xy).xyz;                           //  5 tfetch2D r4.xyz, tf0 (f_screen_texture)
        r3.xyz = texture(src1, r0.xy).xyz * u.misc.x;                //  6 tfetch2D r3.xyz, tf3 (f_bloom_texture)
        r3.xyz = r4.zxy * c253.z + r3.zxy;                           //  7
        r0.y = tu3_depth(r0.xy);                                     //  8 dp3 r0.y, r2.ywx, c254.xyz
        r6.zw = u.vfx[2].yx - u.vfx[1].yx;                           //  9 add r6.zw, c2.yyyx, -c1.yyyx
        r3.w = r0.y - u.vfx[4].x;                                    //  9 + subsc r3.w, -c4.x, -r0.y
        r1.xyz = r0.y * u.vfx[6].xyz + r1.xyz;                       // 10
        r0.yz = r1.z * r0.zw + r1.xy;                                // 11 mad r0.yz, r1.zzzz, r0.zzww, r1.xxyy
        r0.w = dot(r3.xyz, c255.xyz);                                // 12 dp3
        r0.x = 1.0 / r3.w;                                           // 12 + rcp
        r1.xyz = r0.w * u.vfx[0].zyx - r3.xzy;                       // 13
        r4.xyz = r1.xyz * u.vfx[0].w + r3.xzy;                       // 14
        r0.xw = r0.x * c253.xy;                                      // 15 mul r0.x__w, r0.xxxx, c253.xyyy
        r0.xw = r0.xw * u.vfx[3].x;                                  // 16
        r4.w = c255.w;                                               // 16 + maxs r4.w, c255.ww
        r5.xy = clamp(r0.w * u.vfx[13].xy + u.vfx[14].xy, 0.0, 1.0); // 17 mad_sat
        r3.x = dot(u.vfx[7].zxyw, r4.xzyw);                          // 18
        const float s19 = clamp(r2.z, 0.0, 1.0);                     // 19 + maxs_sat r2.x, r2.zz
        r3.y = dot(u.vfx[8].zxyw, r4.xzyw);                          // 19
        r2.x = s19;
        r3.z = dot(u.vfx[9].zxyw, r4.xzyw);                          // 20
        r2.y = -c255.w - (-r2.x);                                    // 20 + subsc r2.y, -c255.w, -r2.x
        r3.w = dot(u.vfx[10].zxyw, r4.xzyw);                         // 21
        r1.y = u.vfx[5].x * r0.y;                                    // 21 + mulsc r1.y, c5.x, r0.y
        const float s22 = u.vfx[5].x * r0.z;                         // 22 + mulsc r0.y, c5.x, r0.z
        r1.x = r0.w >= u.vfx[1].y ? 1.0 : 0.0;                       // 22 sge
        r0.y = s22;
        r6.x = dot(u.vfx[12].zxyw, r4.xzyw);                         // 23
        r2.z = r1.y * r1.y;                                          // 23 + muls r2.z, r1.yy
        r6.y = dot(u.vfx[11].zxyw, r4.xzyw);                         // 24
        r2.w = r0.y * r0.y;                                          // 24 + muls r2.w, r0.yy
        r1.yw = clamp(r2.xy + r2.xx, 0.0, 1.0);                      // 25 add_sat r1._y_w, r2.xxyy, r2.xxxx
        r1.xz = r6.zw * r1.x + u.vfx[1].yx;                          // 26 mad r1.x_z_, r6.zwww, r1.xxxx, c1.yxxx
        r3 *= r5.xxxy;                                               // 27
        r0.z = c253.w + r0.x;                                        // 27 + addsc r0.z, c253.w, r0.x
        r3.yz = r6.xy * r5.y + r3.zy;                                // 28 mad r3._yz_, r6.xxyy, r5.yyyy, r3.zzyy
        const float s29 = r2.z + r2.w;                               // 29 + adds r0.w, r2.zw
        r0.y = r1.x - r0.w;                                          // 29
        r0.w = s29;
        const float s30 = r3.x + r3.w;                               // 30 + adds r3.x, r3.xw
        r0.xy = clamp(r0.yz * r1.zw, 0.0, 1.0);                      // 30 mul_sat
        r3.x = s30;
        const float s31 = r2.x + r2.x;                               // 31 + adds r0.z, r2.xx
        r4.xyz = r4.zxy - r3.xyz;                                    // 31
        r0.z = s31;
        r4.w = -r0.y + c255.w;                                       // 32
        r0.y = u.vfx[16].x * r1.y;                                   // 32 + mulsc r0.y, c16.x, r1.y
        r1 = r0.yyyw * r4.xzyw;                                      // 33
        r0.z = clamp(c255.w - r0.z, 0.0, 1.0);                       // 33 + subsc_sat r0.z, c255.w, r0.z
        const float s34 = c255.z * r0.x;                             // 34 + mulsc r0.y, c255.z, r0.x
        r0.z = clamp(r1.w * r0.z, 0.0, 1.0);                         // 34 mul_sat
        r0.y = s34;
        vec4 o;
        o.xyz = r3.xzy + r1.xyz;                                     // 35
        r0.z = max(r0.z, 0.00392156886);                             // 36 max r0.z, c254.w
        r0.x = u.vfx[15].x * r0.y;                                   // 36 + mulsc r0.x, c15.x, r0.y
        o.w = clamp(max(r0.z, r0.x), 0.0, 1.0);                      // 37 max_sat oC0.w
        out_colour = o;
    } else if (stage == 1) {
        // bloom_dof_motionblur_dof_dowsamplePS (effect 8 pass 1, technique 0xDF34EC84, offscreen -> the W/2 x H/2 DOF target):
        // c255 = (0.000868055562, 0.00156250002, 0.25, 0.00100000005); xy = one texel of the 1152 x 640 source (HOST: texel.xy).
        // f_uvOffset here is the FULL-size target's half pixel (GetHalfPixelOffset(PostFX+0xEC), 0x827EE5F0).
        const vec4 c255 = vec4(u.texel.xy, 0.25, 0.00100000005);
        r0.xy = raw - 0.5 * u.texel.xy; // j / w + 0.5 / W: the centre of the 2 x 2 block's first source texel
        vec4 r1, r2, r3, r4, r5;
        r1.yz = r0.yx;                                               //  2 max r1._yz_, r0.yyxx, r0.yyxx
        r1.xw = r0.xy + c255.xy;                                     //  3 add r1.x__w, r0.xyyy, c255.xyyy
        r4 = texture(src0, r1.xy);                                   //  4
        r5 = texture(src0, r1.zw);                                   //  5
        r1 = texture(src0, r1.xw);                                   //  6
        r2 = texture(src0, r0.xy);                                   //  7
        r3.x = r2.w + c255.w;                                        //  8
        r0.xyz = r1.xzy * r1.w;                                      //  9
        r0.yzw = r5.xyz * r5.w + r0.xzy;                             // 10 mad r0._yzw, r5.xxyz, r5.wwww, r0.xxzy
        r0.x = r3.x + r4.w;                                          // 11
        r0.x = r0.x + r5.w;                                          // 12
        r0.yzw = r4.xzy * r4.w + r0.ywz;                             // 13 mad r0._yzw, r4.xxzy, r4.wwww, r0.yywz
        r1.xyz = r3.x * r2.xyz + r0.ywz;                             // 14
        r0.x = r0.x + r1.w;                                          // 15
        r0.y = 1.0 / r0.x;                                           // 16 rcp
        out_colour = vec4(r1.xyz * r0.y, c255.z * r0.x);             // 17 mul oC0.xyz + mulsc oC0.w, c255.z, r0.x
    } else if (stage == 2) {
        // bloom_dof_tap9dofMotionBlurPS (technique 0x60357371, DOF target -> itself through 0x827F7168, angle 0).
        // c254 = (1, 1.5, 9.99999975e-05, 0.00392156886), c255 = (1.51991853e-05, 0.99609381, 0.00389099144, 0).
        const vec4 c254 = vec4(1.0, 1.5, 9.99999975e-05, 0.00392156886);
        const vec4 c0 = u.vfx[5], c1 = u.vfx[6], c2 = u.vfx[15]; // f_MotionBlur_Intensity, ZZZ, f_maxCoC (PostFX+0x200)
        vec4 r1 = vec4(raw.x * u.blur_xxx.xyz + raw.y * u.blur_yyy.xyz + u.blur_www.xyz, 0.0); // VS o1
        vec4 r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12;
        r2.xy = r0.xy + u.taps_mb[4].xy;                             //  6
        r1.w = texture(src0, r2.xy).w;                               //  7 tfetch2D r1.___w
        const float d = tu3_depth(r0.xy);                            //  8 tfetch2D r2.xyw_, tf1 (f_depth_texture)
        r2.x = c2.x * r1.w;                                          //  9 + mulsc r2.x, c2.x, r1.w
        r2.y = d;                                                    //  9 dp3 r2.y, r2.yzx, c255.xyz
        r2.x = max(r2.x, c254.y);                                    // 10
        r1.xyz = r2.y * c1.xzy + r1.xzy;                             // 11
        r1.xy = r1.y * r0.zw + r1.xz;                                // 12 mad r1.xy, r1.yyyy, r0.zwww, r1.xzzz
        r1.yz = r1.xy * c0.x;                                        // 13 mul r1._yz_, r1.xxyy, c0.xxxx
        r0.w = dot(r1.yz, r1.yz) + 0.0;                              // 14 dp2add r0.w, r1.yz, r1.yz, c255.w
        const float s15 = clamp(sqrt(abs(r0.w)), 0.0, 1.0);          // 15 + sqrt_sat r0.w, |r0.w|
        r1.x = r1.y - r2.x;                                          // 15
        r0.w = s15;
        const float s16 = c254.z + r0.w;                             // 16 + addsc r0.w, c254.z, r0.w
        r1.yz = r1.zx * r0.w;                                        // 16 mul r1._yz_, r1.zzxx, r0.wwww
        r0.w = s16;
        r1.x = r1.z + r2.x;                                          // 17
        r2.xy = r1.xy * u.taps_mb[8].w + r0.xy;                      // 18
        r4.xy = r1.xy * u.taps_mb[6].w;                              // 19
        r6.xy = r1.xy * u.taps_mb[4].w;                              // 20
        r5.xy = r1.xy * u.taps_mb[2].w;                              // 21
        r4.z = u.taps_mb[7].w * r1.x;                                // 21 + mulsc
        r3.xy = r1.xy * u.taps_mb[0].w;                              // 22
        r6.z = u.taps_mb[5].w * r1.x;                                // 22 + mulsc
        r3.zw = r1.xy * u.taps_mb[1].w;                              // 23 mul r3.__zw, r1.xxxy, c4.wwww
        r5.z = u.taps_mb[3].w * r1.x;                                // 23 + mulsc
        r3 = r3 + r0.xyxy;                                           // 24
        r5.w = u.taps_mb[3].w * r1.y;                                // 24 + mulsc
        r5 = r5 + r0.xyxy;                                           // 25
        r6.w = u.taps_mb[5].w * r1.y;                                // 25 + mulsc
        r6 = r6 + r0.xyxy;                                           // 26
        r4.w = u.taps_mb[7].w * r1.y;                                // 26 + mulsc
        r1 = r4 + r0.xyxy;                                           // 27
        r4 = texture(src0, r1.zw);                                   // 28
        r1 = texture(src0, r1.xy);                                   // 29
        r12 = texture(src0, r6.zw);                                  // 30
        r10 = texture(src0, r6.xy);                                  // 31
        r9 = texture(src0, r5.zw);                                   // 32
        r8 = texture(src0, r5.xy);                                   // 33
        r7 = texture(src0, r3.zw);                                   // 34
        r5 = texture(src0, r3.xy);                                   // 35
        r2 = texture(src0, r2.xy);                                   // 36
        r0.x = texture(src0, r0.xy).w;                               // 37 tfetch2D r0.w___
        r3.x = clamp(r0.w + u.taps_mb[6].z, 0.0, 1.0);               // 38 add_sat
        r0.y = clamp(u.taps_mb[7].z + r0.w, 0.0, 1.0);               // 38 + addsc_sat
        r3.y = clamp(r0.w + u.taps_mb[8].z, 0.0, 1.0);               // 39
        r0.z = clamp(u.taps_mb[0].z + r0.w, 0.0, 1.0);               // 39 + addsc_sat
        r3.w = clamp(r3.y * r2.w + r0.w, 0.0, 1.0);                  // 40 mad_sat
        r6.x = r0.z * r5.w;                                          // 41
        r0.z = clamp(u.taps_mb[1].z + r0.w, 0.0, 1.0);               // 41 + addsc_sat
        r6.y = r0.z * r7.w;                                          // 42
        r0.z = clamp(u.taps_mb[2].z + r0.w, 0.0, 1.0);               // 42 +
        r6.z = r0.z * r8.w;                                          // 43
        r0.z = clamp(u.taps_mb[3].z + r0.w, 0.0, 1.0);               // 43 +
        r6.w = r0.z * r9.w;                                          // 44
        r0.z = clamp(u.taps_mb[4].z + r0.w, 0.0, 1.0);               // 44 +
        r11.x = r0.z * r10.w;                                        // 45
        r0.z = clamp(u.taps_mb[5].z + r0.w, 0.0, 1.0);               // 45 +
        r11.z = r3.x * r1.w;                                         // 46
        float ps = r0.z;                                             // 46 + maxs r0._, r0.zz (previous scalar)
        r11.w = r0.y * r4.w;                                         // 47
        r11.y = r12.w * ps;                                          // 47 + muls_prev r11.y, r12.w
        r11 = clamp(r0.w + r11, 0.0, 1.0);                           // 48 add_sat r11, r0.wwww, r11
        ps = r0.x;                                                   // 48 + maxs r0.x, r0.xx
        r6 = clamp(r0.w + r6, 0.0, 1.0);                             // 49
        ps = r11.w;                                                  // 49 + maxs r0._, r11.ww
        r5.w = dot(r6.wzxy, c254.xxxx);                              // 50 dp4
        r3.x = r4.x * ps;                                            // 50 + muls_prev r3.x, r4.x
        r1.xyz = r11.z * r1.xyz;                                     // 51
        ps = r11.w;                                                  // 51 + maxs r0._, r11.ww
        r1.w = dot(r11.wzyx, c254.xxxx);                             // 52 dp4
        r3.y = r4.y * ps;                                            // 52 + muls_prev r3.y, r4.y
        r0.yzw = r11.y * r12.xxyz.yzw;                               // 53 mul r0._yzw, r11.yyyy, r12.xxyz
        ps = r11.w;                                                  // 53 + maxs r0._, r11.ww
        r0.yzw = r11.x * r10.xxzy.yzw + r0.yywz.yzw;                 // 54 mad r0._yzw, r11.xxxx, r10.xxzy, r0.yywz
        r0.yzw = r6.w * r9.xxyz.yzw + r0.yywz.yzw;                   // 55
        r0.yzw = r6.z * r8.xxzy.yzw + r0.yywz.yzw;                   // 56
        r0.yzw = r6.y * r7.xxyz.yzw + r0.yywz.yzw;                   // 57
        r5.xyz = r6.x * r5.xzy + r0.ywz;                             // 58
        r1 = r5.xzyw + r1;                                           // 59
        r3.z = r4.z * ps;                                            // 59 + muls_prev r3.z, r4.z
        r1 = r1.xzyw + r3.xzyw;                                      // 60
        r0.y = c254.w;                                               // 60 + maxs r0.y, c254.ww
        r0.z = 1.0 / r1.w;                                           // 61 rcp
        r1.xyz = r3.w * r2.xyz + r1.xzy;                             // 62
        out_colour = vec4(r1.xyz * r0.z, max(r0.x, r0.y));           // 63 mul oC0.xyz + maxs oC0.w, r0.xy
    } else if (stage == 3) {
        // bloom_dof_tap9dofPS (technique 0x699192F3, DOF target -> itself through 0x827F7168, angle pi / 2). c255.x = 0.1.
        const float c0x = u.vfx[15].x; // f_maxCoC (PostFX+0x200)
        vec4 r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12;
        r1 = texture(src0, r0.xy);                                   //  5
        r0.z = c0x * r1.w;                                           //  6 mulsc
        r0.z = max(r0.z, 0.100000001);                               //  7
        r5.xy = r0.z * u.taps_dof[7].xy;                             //  8
        r4.xy = r0.z * u.taps_dof[5].xy;                             //  9
        r3.xy = r0.z * u.taps_dof[2].xy;                             // 10
        r5.z = u.taps_dof[8].x * r0.z;                               // 10 + mulsc
        r2.xy = r0.z * u.taps_dof[0].xy;                             // 11
        r4.z = u.taps_dof[6].x * r0.z;                               // 11 + mulsc
        r2.zw = r0.z * u.taps_dof[1].xy;                             // 12 mul r2.__zw, r0.zzzz, c2.xxxy
        r3.z = u.taps_dof[3].x * r0.z;                               // 12 + mulsc
        r2 = r2 + r0.xyxy;                                           // 13
        r3.w = u.taps_dof[3].y * r0.z;                               // 13 + mulsc
        r3 = r3 + r0.xyxy;                                           // 14
        r4.w = u.taps_dof[6].y * r0.z;                               // 14 + mulsc
        r4 = r4 + r0.xyxy;                                           // 15
        r5.w = u.taps_dof[8].y * r0.z;                               // 15 + mulsc
        r0 = r5 + r0.xyxy;                                           // 16
        r12 = texture(src0, r0.zw);                                  // 17
        r11 = texture(src0, r0.xy);                                  // 18
        r10 = texture(src0, r4.zw);                                  // 19
        r9 = texture(src0, r4.xy);                                   // 20
        r8 = texture(src0, r3.zw);                                   // 21
        r7 = texture(src0, r3.xy);                                   // 22
        r6 = texture(src0, r2.zw);                                   // 23
        r5 = texture(src0, r2.xy);                                   // 24
        r3.y = r8.w * u.taps_dof[3].z;                               // 25
        r0.x = r7.w;                                                 // 25 + maxs r0.x, r7.ww
        r3.x = r1.w * u.taps_dof[4].z;                               // 26
        r3.z = u.taps_dof[2].z * r0.x;                               // 26 + mulsc r3.z, c3.z, r0.x
        r2.z = r10.w * u.taps_dof[6].z;                              // 27
        r0.y = r9.w;                                                 // 27 + maxs r0.y, r9.ww
        r2.x = r12.w * u.taps_dof[8].z;                              // 28
        r0.x = r11.w;                                                // 28 + maxs r0.x, r11.ww
        r4.xyz = r2.x * r12.xyz;                                     // 29
        r2.y = u.taps_dof[7].z * r0.x;                               // 29 + mulsc r2.y, c8.z, r0.x
        r0.xzw = r2.y * r11.xyz;                                     // 30 mul r0.x_zw, r2.yyyy, r11.xyyz
        r2.w = u.taps_dof[5].z * r0.y;                               // 30 + mulsc r2.w, c6.z, r0.y
        r0.xyz = r2.z * r10.xzy + r0.xwz;                            // 31
        r0.xyz = r2.w * r9.xyz + r0.xzy;                             // 32
        r0.xyz = r3.x * r1.xzy + r0.xzy;                             // 33
        r0.xyz = r3.y * r8.xyz + r0.xzy;                             // 34
        r0.xyz = r3.z * r7.xzy + r0.xzy;                             // 35
        r4.w = r6.w * u.taps_dof[1].z;                               // 36
        r5.w = u.taps_dof[0].z * r5.w;                               // 36 + mulsc r5.w, c1.z, r5.w
        r0.xyz = r4.w * r6.xyz + r0.xzy;                             // 37
        r5.xyz = r5.w * r5.xzy + r0.xzy;                             // 38
        r0 = r5.wxzy + r4.wxyz;                                      // 39
        r3.z = r0.x + r3.z;                                          // 40
        r3.y = r3.z + r3.y;                                          // 41
        r3.x = r3.y + r3.x;                                          // 42
        r2.w = r3.x + r2.w;                                          // 43
        r2.z = r2.w + r2.z;                                          // 44
        r2.y = r2.z + r2.y;                                          // 45
        r2.x = r2.y + r2.x;                                          // 46
        r0.x = 1.0 / r2.x;                                           // 47 rcp
        out_colour = vec4(r0.yzw * r0.x, r1.w);                      // 48 mul oC0.xyz + maxs oC0.w, r1.ww
    } else {
        // postfx_uberPS (ApplyUber 0x827F2DC8): c253 = (2, 0.5, -1, 0), c254 = (0.015625, 0.984375, 0.96875, -0.96875),
        // c255 = (1, 0, 0, 0). HOST: the output alpha (r0.w * f_FinalMult.w = 0 in TU3) is written 1: the port's later passes and
        // captures keep the internal image opaque; TU3's front buffer ignores it.
        const vec4 c253 = vec4(2.0, 0.5, -1.0, 0.0);
        const vec4 c254 = vec4(0.015625, 0.984375, 0.96875, -0.96875);
        const vec4 c0 = u.uber[0], c1 = u.uber[1], c2 = u.uber[2], c3 = u.uber[3], c4 = u.uber[4], c5 = u.uber[5];
        vec4 r1, r2, r3, r4, r5;
        r2.x = r0.x * c253.x + c253.z;                               //  4
        r1.x = c2.x + r0.y;                                          //  5 addsc
        r4.y = fract(r1.x);                                          //  6 frcs
        r2.y = r4.y * c253.x + c253.z;                               //  7
        r1.zw = r2.xy * c0.y - r2.xy;                                //  8 mad r1.__zw, r2.xxxy, c0.yyyy, -r2.xxxy
        r1.xy = abs(r2.xy) - c1.w;                                   //  9
        r1.xy = max(r1.xy, c253.w);                                  // 10
        const float s11 = r1.x + r1.y;                               // 11 + adds r2.z, r1.xy
        r2.xy = abs(r2.xy) - c0.z;                                   // 11
        r2.z = s11;
        r2.xyz = r2.xyz * c0.zzw;                                    // 12
        r1.xy = max(r2.xy, c253.w);                                  // 13
        r4.zw = r1.zw * r1.xy;                                       // 14
        r4.x = r0.x;                                                 // 14 + maxs r4.x, r0.xx
        r3 = texture(src1, r4.xy);                                   // 15 tf7 (f_dof_texture)
        r1 = texture(src0, r4.xy);                                   // 16 tf0 (f_offscreen_texture)
        r5 = r3 - r1;                                                // 17
        r3 = r5 * r3.w + r1;                                         // 18
        r1.xyz = r3.yxz * c254.zwz + c254.xyx;                       // 19 (the colour-cube coordinate)
        r5.y = r4.w + r4.y;                                          // 20
        r5.x = r0.x + r0.x;                                          // 20 + adds r5.x, r0.xx
        r0.xy = r5.xy + r4.zy;                                       // 21
        r0.xy = r0.xy * c253.y;                                      // 22
        r0 = texture(src0, r0.xy);                                   // 23 tf0 (f_offscreen_texture)
        r5 = vec4(0.0);                                              // 24 tfetch3D tf4 (f_tint_texture: null, HOST 0)
        r1 = vec4(0.5);                                              // 25 tfetch2D tf6 (f_overlay_texture, HOST 0.5)
        r2.w = tu3_stencil(r4.xy);                                   // 26 tfetch2D r2.___z, tf1 (the stencil byte)
        r4 = r2.w * c4;                                              // 27
        r1 = r1 * c253.x + c253.z;                                   // 28
        r1 = r1 * c4 + 1.0;                                          // 29 mad r1, r1, c4, c255.xxxx
        r5 = -r3 + r5;                                               // 30
        r5 = r5 * c3.x + r3;                                         // 31
        r1 = r5 * r1;                                                // 32
        r3 = r3 - r1;                                                // 33
        r1 = r4 * r3 + r1;                                           // 34
        r3 = r1 - r0;                                                // 35
        r0 = r3 * c0.x + r0;                                         // 36
        r1 = r1 + r0;                                                // 37
        r0 = r1 * c253.y;                                            // 38
        r3.xyz = c1.xyz * c253.y;                                    // 39
        r1.w = r0.w - r0.w;                                          // 39 + subs r1.w, r0.ww
        r1.xyz = r3.xyz * r1.xyz - r0.xyz;                           // 40
        r0 = r2.z * r1 + r0;                                         // 41
        vec3 c = clamp((r0 * c5).xyz, 0.0, 1.0);                     // 42 mul oC0, r0, c5 (alpha: HOST, see above)
        if (pc.target.w > 0.5) { // ==== colour grade toggle ==== HOST: the map's colour cube, exactly as bloom.frag's fast uber applies it
            vec3 lp = clamp(vec3(c.g, 1.0 - c.r, c.b), 0.0, 1.0) * 31.0;
            float lz = floor(lp.z);
            vec2 la = vec2((lp.x + 0.5 + 32.0 * lz) / 1024.0, (lp.y + 0.5) / 32.0);
            vec2 lb = vec2((lp.x + 0.5 + 32.0 * min(lz + 1.0, 31.0)) / 1024.0, (lp.y + 0.5) / 32.0);
            c = mix(texture(colour_lut, la).rgb, texture(colour_lut, lb).rgb, fract(lp.z));
        }
        out_colour = vec4(clamp(c, 0.0, 1.0), 1.0);
    }
}
