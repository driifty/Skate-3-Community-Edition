#version 450
// ==== replay studio ==== (HOST, Community Edition) the reworked Replay Editor's look (FrameParams::replay_fx), drawn over the finished
// frame after the post effects and TU3's lens pass and before the UI: exposure, white balance, contrast, saturation, sharpening, a
// fisheye (barrel) lens with colour fringes, vignette, scan lines, film grain, an FX pack's colour LUT and overlay picture, and the
// frame's shape (letterbox / pillarbox). Not a TU3 shader.
layout(set = 0, binding = 0) uniform sampler2D screen;
layout(set = 0, binding = 1) uniform sampler2D lut;     // 1024 x 32: 32 slices of 32 x 32, blue picks the slice (the game's own layout)
layout(set = 0, binding = 2) uniform sampler2D overlay; // straight alpha
layout(push_constant) uniform ReplayFxPush {
    vec4 colour;  // x exposure (EV), y contrast, z saturation, w sharpen
    vec4 balance; // x temperature, y tint, z the image's width / height, w the frame shape (width / height, 0 = the image's)
    vec4 lens;    // x fisheye, y chromatic, z vignette, w scan lines
    vec4 film;    // x grain, y time (s), z the image's height (pixels), w tan(the camera's vertical FOV / 2) (0: the plain barrel)
    vec4 blend;   // x LUT strength, y overlay opacity, z half the picture's vertical field as seen (radians; the fisheye)
} pc;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 out_colour;

float hash(vec2 p) { // a cheap per-pixel noise (Dave Hoskins' hash12)
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec3 lut_lookup(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    const float slice = c.b * 31.0;
    const float s0 = floor(slice), s1 = min(s0 + 1.0, 31.0);
    const float x = c.r * 31.0 + 0.5, y = (c.g * 31.0 + 0.5) / 32.0;
    const vec3 a = texture(lut, vec2((s0 * 32.0 + x) / 1024.0, y)).rgb;
    const vec3 b = texture(lut, vec2((s1 * 32.0 + x) / 1024.0, y)).rgb;
    return mix(a, b, slice - s0);
}

void main() {
    const float aspect = max(pc.balance.z, 0.1);
    // the frame's shape: bars outside it (and the overlay fitted inside it)
    vec2 frame = vec2(1.0);
    if (pc.balance.w > 0.0) frame = pc.balance.w > aspect ? vec2(1.0, aspect / pc.balance.w) : vec2(pc.balance.w / aspect, 1.0);
    const vec2 c = uv - 0.5;
    if (abs(c.x) > 0.5 * frame.x || abs(c.y) > 0.5 * frame.y) { out_colour = vec4(0.0, 0.0, 0.0, 1.0); return; }

    // the lens: colour fringes grow towards the edges. The fisheye is a lens: the picture keeps its vertical field (2 x blend.z), and
    // a point at angle theta off the middle lands at a radius between the plain lens's (tan theta) and, at 1, a fisheye's (in
    // proportion to theta); it is read from the rendered (rectilinear, wider: film.w = tan of its half field) picture. Past 82 degrees
    // off the middle, or off the rendered picture, it is black (a fisheye's image circle). Without the fields: the plain barrel.
    const vec2 square = vec2(c.x * aspect, c.y);
    const float r2 = dot(square, square);
    const float corner2 = 0.25 * (aspect * aspect + 1.0);
    vec2 bent = c;
    float lens_cover = 1.0; // 0 outside the lens's image
    if (pc.lens.x > 0.0 && pc.film.w > 0.0 && pc.blend.z > 0.0) {
        const float a = clamp(pc.lens.x, 0.0, 1.0), h = pc.blend.z, t = pc.film.w;
        const float r = sqrt(r2);
        const float theta = mix(atan(2.0 * r * tan(h)), 2.0 * r * h, a);
        const float scale = r > 1e-5 ? tan(min(theta, 1.5)) / (2.0 * t * r) : mix(tan(h), h, a) / t;
        bent = c * scale;
        const float dtheta = max(fwidth(theta), 1e-5); // a soft edge, a pixel wide
        lens_cover = clamp((1.43 - theta) / dtheta + 0.5, 0.0, 1.0);
        const vec2 inside = (0.5 - abs(bent)) / max(fwidth(bent), vec2(1e-6));
        lens_cover *= clamp(min(inside.x, inside.y) + 0.5, 0.0, 1.0);
    } else if (pc.lens.x > 0.0) {
        const float k = pc.lens.x * 0.55;
        bent = c * (1.0 + k * r2) / (1.0 + k * corner2);
    }
    const float fringe = pc.lens.y * 0.012 * r2 / corner2;
    vec3 col;
    if (fringe > 0.0) {
        col.r = texture(screen, bent * (1.0 + fringe) + 0.5).r;
        col.g = texture(screen, bent + 0.5).g;
        col.b = texture(screen, bent * (1.0 - fringe) + 0.5).b;
    } else col = texture(screen, bent + 0.5).rgb;
    col *= lens_cover;

    // sharpening: the pixel against its four neighbours
    if (pc.colour.w > 0.0) {
        const vec2 texel = 1.0 / vec2(textureSize(screen, 0));
        const vec3 around = texture(screen, bent + 0.5 + vec2(texel.x, 0.0)).rgb + texture(screen, bent + 0.5 - vec2(texel.x, 0.0)).rgb +
                            texture(screen, bent + 0.5 + vec2(0.0, texel.y)).rgb + texture(screen, bent + 0.5 - vec2(0.0, texel.y)).rgb;
        col = max(col + (col - around * 0.25) * pc.colour.w * 1.5, 0.0);
    }

    // colour: exposure, white balance, contrast about mid grey, saturation
    col *= exp2(pc.colour.x);
    const float t = pc.balance.x, g = pc.balance.y;
    col *= vec3(1.0 + 0.2 * t + 0.06 * g, 1.0 - 0.12 * g, 1.0 - 0.2 * t + 0.06 * g);
    col = (col - 0.5) * pc.colour.y + 0.5;
    const float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = max(mix(vec3(luma), col, pc.colour.z), 0.0);
    if (pc.blend.x > 0.0) col = mix(col, lut_lookup(col), clamp(pc.blend.x, 0.0, 1.0));

    // vignette: the corners of the frame darken
    if (pc.lens.z > 0.0) {
        const vec2 f = c / frame * 2.0;
        const float rv = length(f) * 0.7071;
        col *= 1.0 - pc.lens.z * smoothstep(0.35, 1.05, rv);
    }
    // scan lines (a camcorder): darker every other line of a 480-line picture, a slow roll
    if (pc.lens.w > 0.0) {
        const float line = 0.5 + 0.5 * sin((uv.y * 480.0 + pc.film.y * 6.0) * 3.14159265);
        col *= 1.0 - pc.lens.w * 0.35 * line;
        col += pc.lens.w * 0.03 * sin(uv.y * 3.0 - pc.film.y * 1.3);
    }
    // film grain: new every frame, stronger in the shadows
    if (pc.film.x > 0.0) {
        const vec2 cell = floor(uv * vec2(aspect, 1.0) * max(pc.film.z, 1.0) * 0.6);
        const float n = hash(cell + vec2(floor(pc.film.y * 24.0) * 17.0, 0.0)) - 0.5;
        col += n * pc.film.x * 0.22 * (1.0 - 0.5 * clamp(luma, 0.0, 1.0));
    }
    // the pack's overlay picture, fitted to the frame
    if (pc.blend.y > 0.0) {
        const vec4 o = texture(overlay, c / frame + 0.5);
        col = mix(col, o.rgb, o.a * clamp(pc.blend.y, 0.0, 1.0));
    }
    out_colour = vec4(clamp(col, 0.0, 1.0), 1.0);
}
