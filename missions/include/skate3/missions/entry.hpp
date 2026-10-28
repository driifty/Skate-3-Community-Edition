// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/missions/runtime.hpp"
namespace skate3::missions {
// HOST entry lifecycle. Authored bbox extents/locations are recovered; native
// skater-volume overlap, prereq admission and signup priority remain unported.
class EntryController {
public:
    enum class State { roaming, confirmation, active };
    explicit EntryController(const Catalog& catalog):catalog_(catalog){}
    void update(Point point);
    bool open();
    bool accept();
    void decline();
    void leave();
    State state()const{return state_;}
    const Mission* selected()const{return selected_;}
    const std::vector<const Mission*>& nearby()const{return nearby_;}
private:
    const Catalog& catalog_;
    State state_=State::roaming;
    const Mission* selected_{};
    std::vector<const Mission*> nearby_;
};
}
