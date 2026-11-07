#version 450
// The characters' stencil 255 (park_postfx.frag reads it as the stencil byte): every character effect's `default` technique
// (cac_*, cacstamp_*, character_skin, defaultcharacter*, defaulthair pass 2, defaultlivingworld, livingworld_stamp, defaulthom) binds
// depth-stencil state 8307DDAC (factory 0x82CF5A10: LESSEQUAL, z write, stencil ALWAYS / REPLACE, ref 0xFF; RECOVERED, cull/techs.json),
// so their visible pixels carry stencil 255. HOST: drawn after the scene into the colour mark with a depth test against the scene's
// depth (equal or nearer), not in the scene's draw order.
layout(location = 2) flat in uint material; // map.vert's flat output (kept in the interface: only .r of the mark is read)
layout(location = 0) out vec4 out_mark;
void main() { out_mark = vec4(1.0, 1.0, 1.0, material == 0xFFFFFFFFu ? 0.0 : 1.0); }
