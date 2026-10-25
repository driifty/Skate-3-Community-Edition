#pragma once
#include "skate3/world_contacts.hpp"
#include "skate3/collision.hpp"
namespace skate3::research {
struct DeckChildInput { bool enabled{}; GpInstance local; };
struct DeckProfile {
    InertiaWords inertia{};
    SimulationWords simulation{};
    ContactMaterialWords material;
    std::vector<DeckChildInput> children;
    std::uint32_t padding{},maximum_separation{},normal_threshold{},bend{},epsilon{},face_tolerance{},edgeless_tolerance{};
    ContactMaterialWords world_material;
    std::uint32_t iterations{};
};
DeckProfile read_deck_profile(const std::filesystem::path&);
// Free deck only. Host scheduling and conservative broadphase are diagnostic;
// all contacts, compilation, iterations and integration use explicit candidates.
class DeckLab {
public:
    explicit DeckLab(DeckProfile);
    void reset(Vec3 position,Vec3 velocity={},Vec3 angular_velocity={});
    void tick(const CollisionWorld&);
    const BodyWords& body()const{return body_;}
    std::vector<GpInstance> volumes()const;
    std::uint64_t ticks()const{return ticks_;}
    std::uint64_t contacts()const{return contacts_;}
    // Diagnostics only: the uncompiled rows produced on the last tick
    // (row 0 point A, row 1 point B, row 2 normal), in publication order.
    struct ContactDebug{Vec3 a,b,normal;};
    const std::vector<ContactDebug>& last_contacts()const{return last_contacts_;}
    // Explicit HOST TEST INPUT (not recovered pushing/steering): adds to the
    // body's linear velocity words before the next tick.
    void add_velocity(Vec3 delta);
    float timestep()const;
private:
    DeckProfile profile_;
    BodyWords body_{};
    std::uint64_t ticks_{},contacts_{};
    std::vector<ContactDebug> last_contacts_;
};
}
