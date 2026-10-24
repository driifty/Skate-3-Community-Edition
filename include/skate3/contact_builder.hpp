#pragma once
#include "skate3/contact_solver.hpp"

namespace skate3::research {
using TripleWords=std::array<std::uint32_t,3>;
// Deliberately distinct from compiled ContactWords despite identical byte size.
struct UncompiledContact {std::array<std::uint32_t,64> words{};};
struct ContactPreparation {
    std::array<VectorWords,2> arms{},point_acceleration{};
    std::array<VectorWords,3> axes{},angular_a{},angular_b{};
    std::array<bool,2> active{};
    std::array<std::uint32_t,2> inverse_mass{},body_ids{},reaction_ids{};
    TripleWords effective_mass{},separation{},restitution{},predicted{};
    std::uint32_t static_friction{},dynamic_friction{},contact_tag{},combined_state_bit_8{};
};
struct ContactMassResponse {
    void* context{};
    bool (*evaluate)(const TripleWords&,TripleWords&,void*){};
};
struct ContactBuildOps {ContactOps vector;ContactMassResponse mass_response;};
ContactBuildOps reference_contact_build_candidate();
struct ContactBuildTrace {ContactPreparation prepared;TripleWords inverse_response{};};
// 82AE11BC..82AE1588: no input writes, no reciprocal approximation hidden here.
ContactPreparation prepare_contact_candidate(const UncompiledContact&,std::uint32_t timestep,ContactOps);
// 82AE1590..82AE15F4: publish with explicitly supplied native VREFP results.
ContactWords publish_contact_candidate(const ContactPreparation&,const TripleWords&,ContactOps);
// Returns false if the reciprocal provider is unavailable/rejects the input.
// Output and optional trace are published atomically only after success.
bool build_contact_candidate(const UncompiledContact&,std::uint32_t timestep,
                             ContactWords& output,ContactBuildOps,ContactBuildTrace* trace=nullptr);

struct ContactBuildOutput {ContactWords compiled{};TripleWords effective_mass{},inverse_response{};};
struct ContactBuildSnapshot {
    Origin origin{};
    std::array<std::uint8_t,32> image_sha256{};
    UncompiledContact input{};
    std::uint32_t timestep{};
    ContactBuildOutput expected{};
};
ContactBuildSnapshot read_contact_build_snapshot(const std::filesystem::path&);
ContactBuildOutput replay_contact_build(const ContactBuildSnapshot&,ContactBuildOps);
std::vector<WordDifference> compare(const ContactBuildOutput&,const ContactBuildOutput&);
}
