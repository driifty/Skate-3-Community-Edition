#pragma once
#include "skate3/world_contacts.hpp"
#include "skate3/collision.hpp"
#include "skate3/board_records.hpp"
#include "skate3/ground_jump.hpp"
#include "skate3/hook_drive.hpp"
#if defined(SKATE3_HAS_SKATER_DRIVES)
#include "skate3/skater_assembly.hpp"
#endif
namespace skate3::research {
struct DeckChildInput { bool enabled{}; GpInstance local; };
// S3DECK03: raw retail Attribulator layouts for the ollie pop (82D93618).
// physics_jump/default (460 B, placed into the toolkit cache by 82D94C10) and
// physics_mode easy/normal/hardcore/motorized/test (112 B each).
struct BoardJumpData {
    PhysicsJumpLayout physics_jump{};
    std::array<std::array<std::uint32_t, 28>, 5> modes{};
    // S3DECK04: raw anim_motion/"jumping" layout (slot-292 settings, INFERRED).
    std::optional<std::array<std::uint32_t, 490>> anim_motion_jumping;
};
inline constexpr const char* physics_mode_keys[5] = {"easy", "normal", "hardcore", "motorized", "test"};
struct DeckProfile {
    InertiaWords inertia{};
    SimulationWords simulation{};
    ContactMaterialWords material;
    std::vector<DeckChildInput> children;
    std::uint32_t padding{},maximum_separation{},normal_threshold{},bend{},epsilon{},face_tolerance{},edgeless_tolerance{};
    ContactMaterialWords world_material;
    std::uint32_t iterations{};
    std::optional<BoardSettings> board;
    std::optional<BoardJumpData> jump;
};
DeckProfile read_deck_profile(const std::filesystem::path&);
// AddWorldForce 82C03F98 arithmetic on one body's words (skate-core
// point_force.rs accumulate_point_force, identity basis): force acceleration
// 36..38, torque acceleration 40..42, cool-down 43; position 4..6 and the packed
// world inverse inertia 28..34 are read. `inverse_mass_word` is the inertia word 4.
void accumulate_world_force(BodyWords& body,std::uint32_t inverse_mass_word,Vec3 force,Vec3 point);
// V1 profiles simulate a free deck; V2 profiles simulate all seven board bodies.
// Host scheduling and conservative broadphase are diagnostic;
// all contacts, compilation, iterations and integration use explicit candidates.
class DeckLab {
public:
    explicit DeckLab(DeckProfile);
    void reset(Vec3 position,Vec3 velocity={},Vec3 angular_velocity={});
    void tick(const CollisionWorld&);
#if defined(SKATE3_HAS_SKATER_DRIVES)
    void attach_skater(SkaterAssembly);
    SkaterAssembly* skater(){return skater_?&*skater_:nullptr;}
    const SkaterAssembly* skater()const{return skater_?&*skater_:nullptr;}
#endif
    struct SolveDebug{std::size_t contacts{},joints{},drives{},reactions{};};
    SolveDebug last_solve()const{return last_solve_;}
    const BodyWords& body()const{return bodies_[deck_index_];}
    std::span<const BodyWords> bodies()const{return std::span(bodies_).first(body_count_);}
    bool full_board()const{return body_count_==7;}
    void set_truck_targets(std::array<std::uint32_t,2> targets){truck_targets_=targets;}
    std::vector<GpInstance> volumes()const;
    std::vector<std::size_t> volume_bodies()const; // host debug bindings, same order as volumes()
    std::uint64_t ticks()const{return ticks_;}
    std::uint64_t contacts()const{return contacts_;}
    // Diagnostics only: the uncompiled rows produced on the last tick
    // (row 0 point A, row 1 point B, row 2 normal), in publication order.
    struct ContactDebug{Vec3 a,b,normal;std::size_t body_a{},body_b{};};
    const std::vector<ContactDebug>& last_contacts()const{return last_contacts_;}
    // Explicit HOST TEST INPUT (not recovered pushing/steering): adds to the
    // body's linear velocity words before the next tick.
    void add_velocity(Vec3 delta);
    // 82C04270 (board_animation.rs target_velocity caller): KnownAir writes the same
    // XYZ linear velocity into every board body, leaving W and angular rates alone.
    void set_linear_velocity(Vec3 velocity);
    float timestep()const;
    float update_frequency()const; // simulation frequency word (A4), the integrator's drag base
    // force_queue.rs total_body_mass over the board bodies' inverse masses
    // (BoardToolkit total mass, Processed2660).
    float total_body_mass()const;
    // AddWorldForce 82C03F98 (grind forces, skate-game grind/board.rs): the
    // immediate deck accumulator, no queue/tag/force-point offset. The force
    // acceleration (force x inverse mass) and the torque acceleration (world
    // inverse inertia x (point - deck position) x force, native fused order)
    // are added to body words 36..38 / 40..42 and the cool-down word 43 is
    // cleared; the next tick() integrates and resets them.
    void add_deck_world_force(Vec3 force,Vec3 point);
    // Inertia angular drag word of one board body (already scaled by 822F860C):
    // grind Enter/Exit deck drag (82D3F318 / 82D3F430) and wheel spin
    // (82D3F710 / 82D3F7D0).
    void set_angular_drag(std::size_t body,float drag);
    float angular_drag(std::size_t body)const;
    // Grind materials (82D89DC0 / 82C090C0, skate-game grind_materials.rs):
    // while set, the wheel, truck and deck contact materials are the zero
    // grind triplet; otherwise the profile's standard materials.
    void set_grind_materials(bool grind){grind_materials_=grind;}
    bool grind_materials()const{return grind_materials_;}

    // --- Hook drive (82C0D330) and ollie pop (82D93618/82C04168) ---
    // Present on full boards when the private hook/jump transcriptions exist.
    // The hook is a static target body (not integrated), drive body A, with
    // the deck as body B; it is appended after the two truck drives.
    bool has_hook()const{return hook_.has_value();}
    const HookDrive& hook()const{return hook_->drive;}
    const BodyWords& hook_body()const{return hook_->body;}
    // Explicit target pose for the hook body: the animated board target.
    // HOST INPUT until the animation system is recovered.
    // Pose = basis columns 0..2 and position (word 3 of each ignored).
    void set_hook_target(const VectorWords& orientation_xyzw,const BoardPose& pose);
    void hook_enable_animation_soft();  // 82C04708
    void enter_air();                   // air enter: 82C05658 hook angular-only
    void enter_ground();                // ground enter: inline 82D375D0 disable
    // 82D33E30 jump branch: 82D93618; if active, 82C04168 on all seven parts
    // and linear drag 0 (82D9CD60). Returns the JumpInfo words.
    GroundJumpWords launch_jump(const GroundJumpInputs&);
    // HOST: restores the linear drag saved by the last launch. The ground
    // state's own drag owner is not recovered.
    void restore_linear_drag();
    // Toolkit-cache settings and a physics_mode layout from an S3DECK03 profile.
    GroundJumpInputs jump_inputs(std::size_t mode_index)const;
private:
#if defined(SKATE3_HAS_SKATER_DRIVES)
    std::optional<SkaterAssembly> skater_;
#endif
    SolveDebug last_solve_;
    struct HookState{HookDrive drive;BodyWords body{};};
    std::optional<HookState> hook_;
    std::array<std::uint32_t,7> saved_drag_{};
    bool drag_saved_{};
    bool grind_materials_{};
    DeckProfile profile_;
    std::array<BodyWords,7> bodies_{};
    std::array<InertiaWords,7> inertias_{};
    std::optional<BoardRecords> board_;
    std::size_t deck_index_{},body_count_{1};
    std::array<std::uint32_t,2> truck_targets_{};
    std::uint64_t ticks_{},contacts_{};
    std::vector<ContactDebug> last_contacts_;
};
}
