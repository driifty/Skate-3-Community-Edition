#version 450
// skate.Park foreground ribbons (techniques 0xA885326F / 0x9802B3D5 pass 0, depth-stencil 8307DDB8: depth ALWAYS, stencil ALWAYS
// REPLACE 0x80, no alpha test): every rasterised fragment of the ribbon writes stencil 128. HOST: the port keeps that stencil as a
// colour mark (blur_images[1], the value park_mask.frag writes for the items), read by the `*_maskstencil` ribbons, the edge pass
// and the masked FE blur.
layout(location = 0) in vec2 uv;           // ribbon.vert's interface: read only so the compiler keeps it (no ribbon vertex
layout(location = 1) in vec4 colour;       // has a NaN coordinate or a negative fade)
layout(location = 2) flat in uint texture_id;
layout(location = 0) out vec4 out_mark;
void main() {
    if (uv.x != uv.x || colour.a < -1.0 || texture_id == 0xFFFFFFFEu) discard;
    out_mark = vec4(128.0 / 255.0);
}
