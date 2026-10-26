#pragma once
#include "skate3/joint_builder.hpp"
#include "skate3/world_contacts.hpp"
namespace skate3::research {
// Resolved Attribulator inputs, never implicit stock constants. The offline
// physics_attrib_dump tool reads these from the owned retail database.
struct BoardSettings {
    float deck_mid_length{},wheel_x_distance{},truck_z_front{},truck_z_back{},truck_y{},truck_axis_degrees{};
    float truck_twist_velocity_degrees{},truck_twist_angle_degrees{},wheel_swing_velocity_degrees{};
    float wheel_radius{},wheel_mass{},mass_factor{},truck_mass{},truck_radius_scalar{},truck_half_height_scalar{};
    bool truck_collisions{},linear_truck_drives{},hard_linear_drives{};
    float angular_displacement{},angular_damping{},angular_strength{};
    ContactMaterialWords wheel_material{},truck_material{};
};
// 82AE7228 forward moments for sphere (type 1) and capsule (type 2): native
// radius floors; moments are per unit mass (x, y, z = axis), volume for the
// 82AE7770 mass fallback.
struct PrimitiveMoments { std::array<std::uint32_t,3> moments{}; std::uint32_t volume{}; };
PrimitiveMoments sphere_capsule_moments(std::uint32_t radius,std::uint32_t half_length,bool capsule,QueryOps);
struct BoardRecordOps {
    QueryOps query;
    std::uint32_t (*dot4)(const VectorWords&,const VectorWords&);
};
BoardRecordOps reference_board_record_candidate();
BoardRecordOps rust_policy_board_record_candidate();
using BoardSettingsWords=std::array<std::uint32_t,27>;
BoardSettingsWords pack_board_settings(const BoardSettings&);
BoardSettings unpack_board_settings(const BoardSettingsWords&);
using BoardPose=std::array<VectorWords,4>;
struct BoardPartRecord {
    BoardPose pose{};
    VectorWords orientation{};
    InertiaWords inertia{};
    GpInstance local_volume;
    ContactMaterialWords material;
    bool enabled{};
};
struct BoardJointRecord {
    std::uint32_t definition_body_0{},definition_body_1{};
    std::array<std::uint32_t,16> parameters{};
    std::array<std::uint32_t,20> frames{};
    std::size_t live_body_a()const{return definition_body_1;}
    std::size_t live_body_b()const{return definition_body_0;}
};
struct BoardDriveRecord {
    std::size_t body_a{},body_b{};
    std::array<std::uint32_t,8> parameters{};
    std::array<std::uint32_t,16> frames{};
};
struct BoardRecords {
    std::array<BoardPartRecord,7> parts{}; // wheels 0..3, trucks 4..5, deck 6
    std::array<BoardJointRecord,6> joints{};
    std::array<BoardDriveRecord,2> drives{};
    std::array<BoardPose,2> truck_bases{}; // native +7712 / +7776
};
// TU3 82C0C268, 82C0B770, 82C0BC90, 82C0ADF0 and wheel/truck constructors.
// Deck aggregate/inertia are supplied separately by the existing DeckProfile.
BoardRecords build_board_records(const BoardSettings&,BoardRecordOps);
// 82C0B9C0 and 82763BD0..3C44: targets are explicit radians, not controller input.
void prepare_truck_drives(BoardRecords&,const std::array<std::uint32_t,2>& targets,BoardRecordOps);
void set_truck_drive_frames(BoardRecords&,const std::array<std::uint32_t,2>& targets,BoardRecordOps);
}
