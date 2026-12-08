// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== First Person Bhop ==== Source engine player movement (the plugin mod plugins/bhop; research/modding/FIRST_PERSON_BHOP.md).
//
// A port of the walking / air movement of Valve's public Source SDK 2013 (mp/src/game/shared/gamemovement.cpp: FullWalkMove,
// StartGravity / FinishGravity, CheckJumpButton with Half-Life 2's jump speed boost, Friction, WalkMove, StepMove, StayOnGround,
// Accelerate, AirMove, AirAccelerate, TryPlayerMove, ClipVelocity, CategorizePosition, CheckVelocity, the duck in the air) to the
// game's world: metres, +y up, a capsule swept through the world's collision instead of Source's box trace. The numbers of each game
// (gravity, friction, accelerations, speeds, jump impulse, hull) are Source units in `Style` and converted here (1 unit = 1 inch).
//   Half-Life 2:          the SDK's numbers and its CheckJumpButton boost. Going backwards faster than the boost's limit, a jump adds
//                         the excess again (Accelerated Back Hopping, the quirk speedruns use).
//   Portal:               Half-Life 2's code for a suitless player (150 u/s) with low air acceleration: holding S after an ABH keeps
//                         the forward hops accelerating (AFH), as SourceRuns describes for Portal (portal_style).
//   CS:GO:                CS:GO's documented cvars (sv_accelerate 5.5, sv_airaccelerate 150 as on bhop servers, sv_friction 5.2, sv_stopspeed 80,
//                         sv_gravity 800, sv_jump_impulse 301.993377, 250 u/s with a knife), as on a bhop server: no stamina, no
//                         speed cap. Nothing of CS:GO's own code is used (it is not public).
// Plain C++ with no game types: the plugin DLL and its test build it.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace bhop {

struct V3 {
    float x = 0.f, y = 0.f, z = 0.f;
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline V3& operator+=(V3& a, V3 b) { return a = a + b; }
inline V3& operator-=(V3& a, V3 b) { return a = a - b; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(V3 a) { return std::sqrt(dot(a, a)); }
inline float length_2d(V3 a) { return std::sqrt(a.x * a.x + a.z * a.z); }
inline V3 normalized(V3 a) { const float l = length(a); return l > 0.f ? a * (1.f / l) : V3{}; }

inline constexpr float kUnit = 0.0254f; // metres per Source unit
inline constexpr float kPi = 3.14159265358979f;

// One game's movement numbers (Source units, seconds).
struct Style {
    std::string name;
    float tick_rate = 66.6666667f;   // usercmds a second (HL2 / Portal 66.67, CS:GO 64)
    float gravity = 600.f;           // sv_gravity
    float friction = 4.f;            // sv_friction
    float stop_speed = 100.f;        // sv_stopspeed
    float accelerate = 10.f;         // sv_accelerate
    float air_accelerate = 10.f;     // sv_airaccelerate
    float air_speed_cap = 30.f;      // CGameMovement::GetAirSpeedCap
    float max_velocity = 3500.f;     // sv_maxvelocity (each axis)
    float run_speed = 190.f;         // the player's max speed
    float sprint_speed = 320.f;      // with the sprint key (HL2's suit sprint; CS:GO: none = run_speed)
    float walk_speed = 150.f;        // with the walk key
    float duck_speed_scale = 0.33333333f; // ducked on the ground (HandleDuckingSpeedCrop)
    float forward_speed = 450.f;     // cl_forwardspeed / cl_backspeed (a key fully down)
    float side_speed = 450.f;        // cl_sidespeed
    float jump_impulse = 160.f;      // the jump's upward speed (HL2's g_bMovementOptimizations 160 at gravity 600)
    bool jump_boost = true;          // HL2 CheckJumpButton's forward speed boost (single player)
    float jump_boost_fraction = 0.5f;      // of forwardmove (not sprinting, not ducked)
    float jump_boost_fraction_slow = 0.1f; // sprinting or ducked
    float step_size = 18.f;          // sv_stepsize
    float hull_radius = 16.f;        // half the hull's width (VEC_HULL_MIN / MAX)
    float hull_height = 72.f;
    float duck_hull_height = 36.f;
    float eye_height = 64.f;         // VEC_VIEW
    float duck_eye_height = 28.f;    // VEC_DUCK_VIEW
    float duck_time = 0.4f;          // TIME_TO_DUCK (on the ground)
    float unduck_time = 0.2f;        // TIME_TO_UNDUCK
    float non_jump_velocity = 140.f; // NON_JUMP_VELOCITY: rising faster than this is never on the ground (ramp slides)
};

inline Style half_life_2_style() {
    Style s;
    s.name = "Half-Life 2";
    return s;
}
// Portal: Half-Life 2's movement code (the same jump boost and cap: ABH) for a player without the HEV suit: 150 u/s, no sprint (the
// speed caps SourceRuns lists for "without suit": walking 225, crouched 165), and much lower air acceleration. SourceRuns ("Accelerated
// Back Hopping"): "on games like Portal with lower air acceleration, you can simply hold S to do AFH's"; in Half-Life 2 holding S in the
// air brakes too hard. sv_airaccelerate 3 is INFERRED (Portal's own code is not public): tuned so that is true. Holding S costs about
// 230 u/s a hop, so after an ABH (from about 460 u/s) holding S keeps the forward hops accelerating; air strafing still gains (up to
// 6.75 u/s a tick at right angles, a quarter of CS:GO's 30).
inline Style portal_style() {
    Style s;
    s.name = "Portal";
    s.air_accelerate = 3.f;
    s.run_speed = 150.f;
    s.sprint_speed = 150.f;
    s.walk_speed = 150.f;
    return s;
}
inline Style csgo_style() {
    Style s;
    s.name = "CS:GO";
    s.tick_rate = 64.f;
    s.gravity = 800.f;
    s.friction = 5.2f;
    s.stop_speed = 80.f;
    s.accelerate = 5.5f;
    s.air_accelerate = 150.f; // bhop servers' sv_airaccelerate (matchmaking: 12); the gain a tick on the best line is the same
    s.run_speed = 250.f;    // the knife
    s.sprint_speed = 250.f; // (no sprint)
    s.walk_speed = 130.f;   // 0.52 x 250 (shift walk)
    s.duck_speed_scale = 0.34f;
    s.jump_impulse = 301.993377f; // sv_jump_impulse: 57 units high
    s.jump_boost = false;
    s.duck_hull_height = 54.f;
    s.duck_eye_height = 46.f;
    s.duck_time = 0.2f;
    s.unduck_time = 0.2f;
    return s;
}

// Sets one of a style's numbers by its cvar name ("sv_airaccelerate"). False: not a known name.
inline bool set_cvar(Style& s, const std::string& name, float value) {
    struct Field { const char* name; float Style::*field; };
    static const Field fields[] = {
        {"tickrate", &Style::tick_rate}, {"sv_gravity", &Style::gravity}, {"sv_friction", &Style::friction},
        {"sv_stopspeed", &Style::stop_speed}, {"sv_accelerate", &Style::accelerate}, {"sv_airaccelerate", &Style::air_accelerate},
        {"sv_air_max_wishspeed", &Style::air_speed_cap}, {"sv_maxvelocity", &Style::max_velocity}, {"run_speed", &Style::run_speed},
        {"sprint_speed", &Style::sprint_speed}, {"walk_speed", &Style::walk_speed}, {"duck_speed_scale", &Style::duck_speed_scale},
        {"cl_forwardspeed", &Style::forward_speed}, {"cl_sidespeed", &Style::side_speed}, {"sv_jump_impulse", &Style::jump_impulse},
        {"jump_boost_fraction", &Style::jump_boost_fraction}, {"jump_boost_fraction_slow", &Style::jump_boost_fraction_slow},
        {"sv_stepsize", &Style::step_size}, {"hull_radius", &Style::hull_radius}, {"hull_height", &Style::hull_height},
        {"duck_hull_height", &Style::duck_hull_height}, {"eye_height", &Style::eye_height}, {"duck_eye_height", &Style::duck_eye_height},
        {"duck_time", &Style::duck_time}, {"unduck_time", &Style::unduck_time}, {"non_jump_velocity", &Style::non_jump_velocity},
    };
    if (!std::isfinite(value)) return false;
    for (const auto& f : fields)
        if (name == f.name) { s.*f.field = value; return true; }
    if (name == "jump_boost") { s.jump_boost = value != 0.f; return true; }
    return false;
}
// Keeps a style workable after a config edit (a tick rate of 0 or a hull with no height would stop everything).
inline void sanitize(Style& s) {
    s.tick_rate = std::clamp(s.tick_rate, 10.f, 300.f);
    s.hull_radius = std::clamp(s.hull_radius, 4.f, 40.f);
    s.hull_height = std::clamp(s.hull_height, 2.f * s.hull_radius + 1.f, 200.f);
    s.duck_hull_height = std::clamp(s.duck_hull_height, 2.f * s.hull_radius + 1.f, s.hull_height);
    s.eye_height = std::clamp(s.eye_height, 1.f, s.hull_height);
    s.duck_eye_height = std::clamp(s.duck_eye_height, 1.f, s.duck_hull_height);
    s.max_velocity = std::max(s.max_velocity, 1.f);
    s.step_size = std::clamp(s.step_size, 0.f, s.hull_height * 0.5f);
    s.duck_time = std::max(s.duck_time, 0.f);
    s.unduck_time = std::max(s.unduck_time, 0.01f);
}

// A player's movement state (metres, metres a second).
struct State {
    V3 origin;            // the feet: the bottom of the hull, in its middle
    V3 velocity;
    bool on_ground = false;
    V3 ground_normal{0.f, 1.f, 0.f};
    bool ducked = false;  // the duck hull (FL_DUCKING)
    float duck_held = 0.f; // seconds the duck has been held on the ground while not yet ducked
    float eye = 0.f;      // the eye's height over the feet (metres; set by Mover::reset, eased while ducking on the ground)
    bool jump_held = false; // the jump key was down last tick (m_nOldButtons & IN_JUMP: no pogo)
    std::uint32_t jumps = 0;
};

// One tick's input (CUserCmd): forward / side moves in units a second (+ = forward / right), the view.
struct Command {
    float forward_move = 0.f, side_move = 0.f;
    float yaw = 0.f, pitch = 0.f; // radians; forward = (sin yaw cos pitch, sin pitch, cos yaw cos pitch) (render::FreeFlyCamera's)
    bool jump = false, duck = false, sprint = false, walk = false;
};

// The flat forward / right of a view yaw: right = forward x up (FreeFlyCamera::right: the screen's right).
inline V3 flat_forward(float yaw) { return {std::sin(yaw), 0.f, std::cos(yaw)}; }
inline V3 flat_right(float yaw) { return {-std::cos(yaw), 0.f, std::sin(yaw)}; }

struct Hit {
    float fraction = 1.f;
    V3 normal;
};
// The world: a sphere of `radius` swept from `a` to `b`; the first contact it moves INTO (one it moves away from or along does not
// count), nullopt when the way is free.
using Sweep = std::function<std::optional<Hit>(V3 a, V3 b, float radius)>;

class Mover {
public:
    Mover(Style style, Sweep sweep) : style_(std::move(style)), sweep_(std::move(sweep)) { sanitize(style_); }
    const Style& style() const { return style_; }
    void set_style(Style s) { sanitize(s); style_ = std::move(s); }
    float tick_seconds() const { return 1.f / style_.tick_rate; }
    float height(const State& s) const { return (s.ducked ? style_.duck_hull_height : style_.hull_height) * kUnit; }
    float radius() const { return style_.hull_radius * kUnit; }
    float max_speed(const Command& c) const { // units a second
        if (c.walk) return style_.walk_speed;
        if (c.sprint) return style_.sprint_speed;
        return style_.run_speed;
    }
    void reset(State& s, V3 feet) const {
        s = State{};
        s.origin = feet;
        s.eye = style_.eye_height * kUnit;
    }

    // One tick (CGameMovement::FullWalkMove without water and ladders).
    void tick(State& s, const Command& c, bool auto_hop) {
        const float dt = tick_seconds();
        duck(s, c, dt);
        start_gravity(s, dt);
        if (c.jump) check_jump(s, c, auto_hop, dt);
        else s.jump_held = false;
        if (s.on_ground) {
            s.velocity.y = 0.f;
            friction(s, dt);
        }
        check_velocity(s);
        if (s.on_ground) walk_move(s, c, dt);
        else air_move(s, c, dt);
        categorize_position(s);
        check_velocity(s);
        finish_gravity(s, dt);
        if (s.on_ground) s.velocity.y = 0.f;
    }

    // The hull (a capsule round the feet .. head line) moved by `delta` from `from`: how far it gets (0..1) and the surface it meets.
    // The spheres along the capsule each sweep; the first contact wins.
    Hit trace(const State& s, V3 from, V3 delta) const { return trace_height(height(s), from, delta); }
    Hit trace_height(float h, V3 from, V3 delta) const {
        Hit best;
        if (dot(delta, delta) < 1e-12f) return best;
        const float r = radius();
        const float span = std::max(0.f, h - 2.f * r);
        const int count = 1 + static_cast<int>(std::ceil(span / (r * 0.85f)));
        for (int i = 0; i < count; ++i) {
            const float y = r + (count > 1 ? span * static_cast<float>(i) / static_cast<float>(count - 1) : 0.f);
            const V3 a{from.x, from.y + y, from.z};
            if (const auto hit = sweep_(a, a + delta, r); hit && hit->fraction < best.fraction) best = *hit;
        }
        best.fraction = std::clamp(best.fraction, 0.f, 1.f);
        return best;
    }

private:
    Style style_;
    Sweep sweep_;
    static constexpr float kSkin = 0.01f; // kept between the hull and what it meets (a touching sweep would stop every move)
    static constexpr float kStopEpsilon = 0.1f * kUnit;

    float gravity() const { return style_.gravity * kUnit; }
    void start_gravity(State& s, float dt) const { s.velocity.y -= gravity() * 0.5f * dt; check_velocity(s); }
    void finish_gravity(State& s, float dt) const { s.velocity.y -= gravity() * 0.5f * dt; check_velocity(s); }
    void check_velocity(State& s) const {
        const float m = style_.max_velocity * kUnit;
        for (float* v : {&s.velocity.x, &s.velocity.y, &s.velocity.z}) {
            if (!std::isfinite(*v)) *v = 0.f;
            *v = std::clamp(*v, -m, m);
        }
    }

    // A move along `delta` from the hull's place: the fraction made good with the skin kept, and the contact.
    struct Moved { float fraction; bool hit; V3 normal; };
    Moved move_hull(State& s, V3 delta) const {
        const Hit h = trace(s, s.origin, delta);
        const bool hit = h.fraction < 1.f;
        const float len = length(delta);
        float travel = h.fraction * len;
        if (hit) travel = std::max(0.f, travel - kSkin);
        if (len > 0.f && travel > 0.f) s.origin += delta * (travel / len);
        return {h.fraction, hit, h.normal};
    }

    // ---- ducking (CGameMovement::Duck, simplified): on the ground the duck finishes after duck_time with the eye easing down; in the
    // air at once, the feet pulled up so that the eye stays where it is. Standing up needs room for the standing hull.
    void duck(State& s, const Command& c, float dt) {
        const float stand_eye = style_.eye_height * kUnit, duck_eye = style_.duck_eye_height * kUnit;
        const float lift = (style_.hull_height - style_.duck_hull_height) * kUnit;
        if (c.duck) {
            if (!s.ducked) {
                if (!s.on_ground) {
                    s.origin.y += lift;
                    s.ducked = true;
                    s.eye = duck_eye;
                    s.duck_held = 0.f;
                } else {
                    s.duck_held += dt;
                    const float t = style_.duck_time > 0.f ? std::min(1.f, s.duck_held / style_.duck_time) : 1.f;
                    s.eye = stand_eye + (duck_eye - stand_eye) * t;
                    if (t >= 1.f) { s.ducked = true; s.duck_held = 0.f; }
                }
            } else s.eye = duck_eye;
            return;
        }
        s.duck_held = 0.f;
        if (s.ducked) {
            if (!s.on_ground) { // the feet go back down: room below?
                const V3 down{0.f, -lift, 0.f};
                if (trace_height(style_.duck_hull_height * kUnit, s.origin, down).fraction < 1.f) return;
                s.origin.y -= lift;
                s.ducked = false;
                s.eye = stand_eye;
                return;
            }
            // on the ground: room above for the head?
            const float h = style_.duck_hull_height * kUnit - 2.f * radius();
            const V3 top{s.origin.x, s.origin.y + radius() + std::max(0.f, h), s.origin.z};
            if (sweep_(top, top + V3{0.f, lift, 0.f}, radius())) return;
            s.ducked = false;
        }
        if (s.eye < stand_eye) s.eye = std::min(stand_eye, s.eye + (stand_eye - duck_eye) * dt / style_.unduck_time);
        else s.eye = stand_eye; // (a smaller player: down to the new height at once)
    }

    // ---- CheckJumpButton
    bool check_jump(State& s, const Command& c, bool auto_hop, float dt) {
        if (!s.on_ground) { s.jump_held = true; return false; } // in the air: the key is held
        if (s.jump_held && !auto_hop) return false;            // don't pogo stick
        s.on_ground = false;
        const float mul = style_.jump_impulse * kUnit;
        if (s.ducked || s.duck_held > 0.f) s.velocity.y = mul; // a ducking player jumps from a standstill height
        else s.velocity.y += mul;
        if (style_.jump_boost) { // Half-Life 2: a share of the forward move as a bonus, clipped so it does not accumulate (forward)
            const V3 forward = flat_forward(c.yaw);
            const float boost = (!c.sprint && !s.ducked) ? style_.jump_boost_fraction : style_.jump_boost_fraction_slow;
            float addition = std::fabs(c.forward_move * boost) * kUnit;
            const float maxspeed = max_speed(c) * kUnit;
            const float limit = maxspeed + maxspeed * boost;
            const float new_speed = addition + length_2d(s.velocity);
            if (new_speed > limit) addition -= new_speed - limit; // only as much as gets to the limit ...
            if (c.forward_move < 0.f) addition *= -1.f;           // ... backwards: the sign flips (and with it, the quirk)
            s.velocity += forward * addition;
        }
        finish_gravity(s, dt);
        s.jump_held = true;
        ++s.jumps;
        return true;
    }

    // ---- Friction (on the ground)
    void friction(State& s, float dt) const {
        const float speed = length(s.velocity);
        if (speed < 0.1f * kUnit) return;
        const float control = std::max(speed, style_.stop_speed * kUnit);
        const float drop = control * style_.friction * dt;
        const float new_speed = std::max(0.f, speed - drop);
        if (new_speed != speed) s.velocity = s.velocity * (new_speed / speed);
    }

    // ---- Accelerate / AirAccelerate (wish speeds in metres a second)
    static void accelerate(State& s, V3 wishdir, float wishspeed, float accel, float dt) {
        const float current = dot(s.velocity, wishdir);
        const float add = wishspeed - current;
        if (add <= 0.f) return;
        const float accelspeed = std::min(accel * dt * wishspeed, add);
        s.velocity += wishdir * accelspeed;
    }
    void air_accelerate(State& s, V3 wishdir, float wishspeed, float accel, float dt) const {
        const float capped = std::min(wishspeed, style_.air_speed_cap * kUnit);
        const float current = dot(s.velocity, wishdir);
        const float add = capped - current;
        if (add <= 0.f) return;
        const float accelspeed = std::min(accel * wishspeed * dt, add); // (the uncapped wish speed: why strafing gains)
        s.velocity += wishdir * accelspeed;
    }

    // The wished direction and speed (metres a second) of a command, flattened.
    void wish(const State& s, const Command& c, V3& dir, float& speed) const {
        float fmove = c.forward_move, smove = c.side_move;
        if (s.ducked && s.on_ground) { fmove *= style_.duck_speed_scale; smove *= style_.duck_speed_scale; }
        V3 v = flat_forward(c.yaw) * fmove + flat_right(c.yaw) * smove;
        v.y = 0.f;
        speed = length(v);
        dir = speed > 0.f ? v * (1.f / speed) : V3{};
        const float maxspeed = max_speed(c);
        if (speed > maxspeed) speed = maxspeed;
        speed *= kUnit;
    }

    // ---- ClipVelocity
    static V3 clip_velocity(V3 in, V3 normal, float overbounce) {
        const float backoff = dot(in, normal) * overbounce;
        V3 out = in - normal * backoff;
        for (float* v : {&out.x, &out.y, &out.z}) if (*v > -kStopEpsilon && *v < kStopEpsilon) *v = 0.f;
        const float adjust = dot(out, normal);
        if (adjust < 0.f) out -= normal * adjust;
        return out;
    }

    // ---- TryPlayerMove: slide along what is hit, up to four bumps and five planes.
    int try_player_move(State& s, float dt) {
        constexpr int kMaxPlanes = 5;
        V3 planes[kMaxPlanes];
        int numplanes = 0, blocked = 0;
        V3 original = s.velocity, primal = s.velocity;
        float all_fraction = 0.f, time_left = dt;
        for (int bump = 0; bump < 4; ++bump) {
            if (dot(s.velocity, s.velocity) == 0.f) break;
            const V3 before = s.origin;
            const Moved m = move_hull(s, s.velocity * time_left);
            all_fraction += m.fraction;
            if (dot(s.origin - before, s.origin - before) > 0.f) { original = s.velocity; numplanes = 0; }
            if (!m.hit) break;
            if (m.normal.y > 0.7f) blocked |= 1;
            if (std::fabs(m.normal.y) < 1e-4f) blocked |= 2;
            time_left -= time_left * m.fraction;
            if (numplanes >= kMaxPlanes) { s.velocity = {}; break; }
            planes[numplanes++] = m.normal;
            if (numplanes == 1 && !s.on_ground) { // in the air, one plane: just clip (sv_bounce 0)
                s.velocity = clip_velocity(original, planes[0], 1.f);
                original = s.velocity;
            } else {
                int i = 0;
                for (; i < numplanes; ++i) {
                    s.velocity = clip_velocity(original, planes[i], 1.f);
                    int j = 0;
                    for (; j < numplanes; ++j)
                        if (j != i && dot(s.velocity, planes[j]) < 0.f) break;
                    if (j == numplanes) break;
                }
                if (i == numplanes) { // along the crease of two planes, or stop
                    if (numplanes != 2) { s.velocity = {}; break; }
                    const V3 dir = normalized(cross(planes[0], planes[1]));
                    s.velocity = dir * dot(dir, s.velocity);
                }
                if (dot(s.velocity, primal) <= 0.f) { s.velocity = {}; break; } // turned back on itself: stop dead (no corner jitter)
            }
        }
        if (all_fraction == 0.f) s.velocity = {};
        return blocked;
    }

    // ---- WalkMove / StepMove / StayOnGround
    void walk_move(State& s, const Command& c, float dt) {
        V3 wishdir;
        float wishspeed;
        wish(s, c, wishdir, wishspeed);
        s.velocity.y = 0.f;
        accelerate(s, wishdir, wishspeed, style_.accelerate, dt);
        s.velocity.y = 0.f;
        if (length(s.velocity) < 1.f * kUnit) { s.velocity = {}; return; }
        const V3 delta{s.velocity.x * dt, 0.f, s.velocity.z * dt};
        if (trace(s, s.origin, delta).fraction >= 1.f) {
            s.origin += delta;
            stay_on_ground(s);
            return;
        }
        step_move(s, dt);
        stay_on_ground(s);
    }
    void step_move(State& s, float dt) {
        const V3 start = s.origin, start_velocity = s.velocity;
        try_player_move(s, dt); // slide along the ground
        const V3 down_pos = s.origin, down_velocity = s.velocity;
        s.origin = start;
        s.velocity = start_velocity;
        const float step = style_.step_size * kUnit;
        move_hull(s, V3{0.f, step, 0.f}); // up a stair height
        try_player_move(s, dt);           // the slide up there
        const Hit h = trace(s, s.origin, V3{0.f, -step - kSkin, 0.f}); // and back down
        if (h.fraction >= 1.f || h.normal.y < 0.7f) { // not on the ground any more: the first try stands
            s.origin = down_pos;
            s.velocity = down_velocity;
            return;
        }
        s.origin.y += kSkin - (step + kSkin) * h.fraction; // down onto the step, the skin kept
        const V3 up_pos = s.origin;
        const float down_dist = (down_pos.x - start.x) * (down_pos.x - start.x) + (down_pos.z - start.z) * (down_pos.z - start.z);
        const float up_dist = (up_pos.x - start.x) * (up_pos.x - start.x) + (up_pos.z - start.z) * (up_pos.z - start.z);
        if (down_dist > up_dist) { s.origin = down_pos; s.velocity = down_velocity; }
        else s.velocity.y = down_velocity.y;
    }
    void stay_on_ground(State& s) {
        const float step = style_.step_size * kUnit;
        State probe = s;
        move_hull(probe, V3{0.f, 2.f * kUnit, 0.f}); // as far up as the hull fits
        const Hit h = trace(probe, probe.origin, V3{0.f, -(step + 2.f * kUnit), 0.f});
        if (h.fraction > 0.f && h.fraction < 1.f && h.normal.y >= 0.7f) {
            const float y = probe.origin.y - (step + 2.f * kUnit) * h.fraction + kSkin;
            if (std::fabs(y - s.origin.y) > 0.5f * kUnit / 32.f) s.origin.y = y;
        }
    }

    // ---- AirMove
    void air_move(State& s, const Command& c, float dt) {
        V3 wishdir;
        float wishspeed;
        wish(s, c, wishdir, wishspeed);
        air_accelerate(s, wishdir, wishspeed, style_.air_accelerate, dt);
        try_player_move(s, dt);
    }

    // ---- CategorizePosition: on the ground when a walkable surface (normal y >= 0.7) is just under the feet and the player is not
    // shooting up (ramp slides).
    void categorize_position(State& s) {
        if (s.velocity.y > style_.non_jump_velocity * kUnit) { s.on_ground = false; return; }
        const Hit h = trace(s, s.origin, V3{0.f, -(2.f * kUnit + 2.f * kSkin), 0.f});
        const bool was = s.on_ground;
        s.on_ground = h.fraction < 1.f && h.normal.y >= 0.7f;
        if (s.on_ground) {
            s.ground_normal = h.normal;
            if (!was) s.velocity.y = 0.f; // SetGroundEntity: landing takes the fall out
        }
    }
};

// ==== test aid ==== A bot for the hidden test runs and the unit test: "strafe" air strafes on every hop (A / D with the view turned so
// the wished direction is at the angle that gains most), "abh" back hops Half-Life 2 style (backwards, then jumps with nothing held
// facing backwards), "afh" back hops to 500 u/s then turns round and hops forward holding S, "hop" holds forward and jumps on every
// landing, "walk" walks forward.
struct Bot {
    std::string mode;
    float time = 0.f;
    float side = 1.f;
    float heading = 0.f;  // "strafe": the way it keeps to (the first yaw)
    bool started = false;
    float nudge = 0.f;    // "abh": the seconds of side strafe that take it over the limit
    bool turned = false;  // "afh": the ABH is over, facing forward now

    Command next(const State& s, const Mover& m, float yaw) {
        Command c;
        c.yaw = yaw;
        const float dt = m.tick_seconds();
        time += dt;
        const Style& st = m.style();
        const float speed = length_2d(s.velocity);
        const float vel_yaw = std::atan2(s.velocity.x, s.velocity.z);
        if (mode == "walk") { c.forward_move = st.forward_speed; return c; }
        if (mode == "hop") { c.forward_move = st.forward_speed; c.jump = time > 0.6f; return c; }
        if (mode == "afh") { // an ABH to 500 u/s, then turned round: forward hops holding S (AFH), nothing else
            if (time < 1.0f) { c.forward_move = -st.forward_speed; return c; }
            c.jump = true;
            if (!turned && s.jumps >= 3 && speed > 500.f * kUnit) { turned = true; heading = vel_yaw; }
            if (turned) { c.yaw = heading; c.forward_move = -st.forward_speed; return c; }
            if (s.jumps < 3) { c.forward_move = -st.forward_speed; return c; }
            if (!s.on_ground && nudge < 0.15f) { c.side_move = st.side_speed; nudge += dt; }
            return c;
        }
        if (mode == "abh") {
            if (time < 1.0f) { c.forward_move = -st.forward_speed; return c; } // run backwards
            c.jump = true;
            if (s.jumps < 3) { c.forward_move = -st.forward_speed; return c; } // backwards hops to the boost's limit
            // facing the way it faced (away from the way it goes): the boost goes along the view, so it pulls the way straight again
            if (!s.on_ground && s.jumps >= 3 && nudge < 0.15f) { c.side_move = st.side_speed; nudge += dt; } // a strafe: over the limit
            return c;                                                          // nothing held: every jump adds the excess
        }
        // "strafe": the side changes when the way it goes has swung 25 degrees off its heading (a player keeping to a street)
        if (!started) { heading = yaw; started = true; }
        if (time < 0.6f || speed < 1.f) { c.forward_move = st.forward_speed; c.jump = time >= 0.6f; return c; }
        c.jump = true;
        if (s.on_ground) { // the jump tick: forward; in Half-Life 2 / Portal over the jump cap S (AFH: the cap turned into a boost)
            const float cap = st.run_speed * (1.f + st.jump_boost_fraction) * kUnit;
            c.forward_move = st.jump_boost && speed > cap ? -st.forward_speed : st.forward_speed;
            return c;
        }
        const float off = std::remainder(vel_yaw - heading, 2.f * kPi);
        if (side > 0.f && off < -25.f * kPi / 180.f) side = -1.f; // (strafing right turns the way right: the yaw goes down)
        else if (side < 0.f && off > 25.f * kPi / 180.f) side = 1.f;
        const float wish = st.run_speed * kUnit;
        const float a = std::min(st.air_accelerate * wish * dt, st.air_speed_cap * kUnit);
        const float cosine = std::clamp((st.air_speed_cap * kUnit - a) / speed, -1.f, 1.f);
        const float theta = std::acos(cosine);
        c.side_move = side * st.side_speed;
        // right strafe: the wish direction right of the velocity (yaw - theta); the view a quarter turn left of it
        c.yaw = side > 0.f ? vel_yaw - theta + kPi * 0.5f : vel_yaw + theta - kPi * 0.5f;
        return c;
    }
};

} // namespace bhop
