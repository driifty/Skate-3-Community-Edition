#version 450
// HOST full-target triangle for the shadow post passes. Stands in for
// shadow_quadTransformVS, whose vertex fetch formats are not recovered; the
// source UV is derived per pixel in the fragment shader instead.
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
