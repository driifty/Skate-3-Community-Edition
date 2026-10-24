#version 450
// Diagnostic shading only: a headlight term on derivative normals so shapes read
// clearly. This is NOT Skate 3 lighting, material or colour reproduction.
layout(location = 0) in vec3 camera_relative;
layout(location = 1) in vec3 barycentric;
layout(location = 2) flat in uvec3 ids;
layout(location = 3) flat in uint triangle;

layout(push_constant) uniform Push {
    mat4 view_projection;
    vec4 camera_position;
    uvec4 mode;
    uvec4 extra;
} pc;

layout(location = 0) out vec4 out_colour;

const uint MODE_SHADED = 0u, MODE_SURFACE = 1u, MODE_GROUP = 2u, MODE_MESH = 3u,
           MODE_SIDEDNESS = 4u, MODE_EDGES = 5u;
const uint WIRE_OFF = 0u, WIRE_OVERLAY = 1u, WIRE_ONLY = 2u;
const uint FLAG_HAS_SURFACE = 1u, FLAG_ONE_SIDED = 2u, FLAG_HAS_EDGES = 4u;
const uint NO_PICK = 0xffffffffu;

uint hash(uint x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16; return x;
}
vec3 id_colour(uint v) {
    uint h = hash(v * 0x9e3779b9u + 0x632be5abu);
    return vec3(h & 255u, (h >> 8) & 255u, (h >> 16) & 255u) / 255.0 * 0.75 + 0.2;
}

void main() {
    uint surface = ids.x & 0xffffu, group = ids.x >> 16;
    uint mesh = ids.y & 0xffffu, flags = (ids.y >> 16) & 0xffu;
    // Derivatives first: they must be evaluated in uniform control flow.
    vec3 n = normalize(cross(dFdx(camera_relative), dFdy(camera_relative)));
    vec3 w = fwidth(barycentric);

    uint filter_kind = pc.mode.w, filter_value = pc.extra.x;
    if ((filter_kind == 1u && (surface != filter_value || (flags & FLAG_HAS_SURFACE) == 0u)) ||
        (filter_kind == 2u && group != filter_value) ||
        (filter_kind == 3u && mesh != filter_value))
        discard;

    vec3 base = vec3(0.68);
    if (pc.mode.x == MODE_SURFACE)
        base = (flags & FLAG_HAS_SURFACE) != 0u ? id_colour(surface) : vec3(0.22);
    else if (pc.mode.x == MODE_GROUP) base = id_colour(group + 0x10000u);
    else if (pc.mode.x == MODE_MESH) base = id_colour(mesh + 0x20000u);
    else if (pc.mode.x == MODE_SIDEDNESS)
        // Two-sided: blue. One-sided: green when the authored corner order is
        // counter-clockwise on screen (right-handed front), red otherwise.
        base = (flags & FLAG_ONE_SIDED) == 0u ? vec3(0.25, 0.45, 0.95)
             : (gl_FrontFacing ? vec3(0.25, 0.85, 0.3) : vec3(0.95, 0.2, 0.2));
    else if (pc.mode.x == MODE_EDGES)
        base = (flags & FLAG_HAS_EDGES) != 0u ? vec3(0.55) : vec3(0.3, 0.2, 0.35);

    vec3 v = normalize(-camera_relative);
    float shade = 0.35 + 0.65 * abs(dot(n, v));
    vec3 colour = base * shade;

    // Edge k runs from corner k to k+1; it lies where the opposite corner's
    // barycentric weight is zero (edge0: z, edge1: x, edge2: y).
    vec3 d = smoothstep(vec3(0.0), w * 1.5, barycentric);
    float edge_mask = 1.0 - min(min(d.x, d.y), d.z);
    if (pc.mode.y == WIRE_ONLY && edge_mask < 0.05) discard;
    if (pc.mode.y != WIRE_OFF) {
        vec3 wire = pc.mode.y == WIRE_ONLY ? base : vec3(0.05);
        if (pc.mode.x == MODE_EDGES && (flags & FLAG_HAS_EDGES) != 0u) {
            uint k = d.z <= d.x && d.z <= d.y ? 0u : (d.x <= d.y ? 1u : 2u);
            uint edge_byte = (ids.z >> (8u * k)) & 0xffu;
            wire = edge_byte == 0u ? vec3(0.1) : id_colour(edge_byte + 0x30000u);
        }
        colour = mix(colour, wire, edge_mask);
    }
    if (triangle == pc.mode.z && pc.mode.z != NO_PICK)
        colour = mix(colour, vec3(1.0, 0.9, 0.1), 0.65);
    out_colour = vec4(colour, 1.0);
}
