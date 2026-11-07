#version 450
// skate.Park ribbon labels (RECOVERED, research/park_editor/remaining.md 6.3.2): 0x82805938 projects the label's world position with the
// scene camera's view-projection (GraphicsMan +0x78E0) and skips it while w == 0 or z / w < 0, then draws the text with cFont in camera
// index 2 (ViewMan::Init 0x82803940: SetOrthoMatrixScreenSpace(1.0) = D3DXMatrixOrthoOffCenterLH(0, W, H, 0, 0, 1) over the 1280 x 720
// back buffer, XBox2GraphicsMan::Init 0x8280A200) at screen ((x / w + 1) * 0.5 * W, (1 - (y / w + 0.123 + 1) * 0.5) * H) and depth z / w;
// font_FontVS (oPos = g_matVP . (i_matWorld . p), i_matWorld = the identity m_matTranspose) then maps each glyph corner of
// cFont 0x82808388 (pixels from that point, y down) back to clip space: ndc = (x / w + 2 dx / W, y / w + 0.123 - 2 dy / H), depth z / w.
// HOST: the port's projection (Vulkan clip: y down, reverse-Z) gives x / w, y / w and the depth; TU3's fixed 1280 x 720 pixels become
// the 720-line scale of the port's frame (W = 720 * aspect, H = 720, as the APT widescreen fix); TU3's two skips are the clipping of
// that depth (nearer than the near plane: depth > 1; behind the camera: depth < 0).
layout(location = 0) in vec3 in_anchor;
layout(location = 1) in vec2 in_offset;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in vec4 in_colour;
layout(location = 4) in uint in_texture;
layout(push_constant) uniform LabelPush { mat4 view_projection; uint sampler_id; float aspect; uint pad0; uint pad1; } pc;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 colour;
layout(location = 2) flat out uint texture_id;
void main() {
    vec4 c = pc.view_projection * vec4(in_anchor, 1.0);
    if (c.w == 0.0) { gl_Position = vec4(0.0, 0.0, -1.0, 1.0); uv = vec2(0.0); colour = vec4(0.0); texture_id = in_texture; return; }
    float iw = 1.0 / c.w;
    float x = c.x * iw;
    float y = -c.y * iw; // TU3 (D3D) NDC y is up
    float depth = c.z * iw;
    float w_px = 720.0 * pc.aspect;
    gl_Position = vec4(x + 2.0 * in_offset.x / w_px, -(y + 0.123 - 2.0 * in_offset.y / 720.0), depth, 1.0);
    uv = in_uv;
    colour = in_colour;
    texture_id = in_texture;
}
