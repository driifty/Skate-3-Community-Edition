// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/missions/runtime.hpp"
#include <functional>
namespace skate3::missions {
// HOST entry lifecycle. Authored bbox extents/locations are recovered; native
// skater-volume overlap, prereq admission and signup priority remain unported.
class EntryController {
public:
    enum class State { roaming, confirmation, active };
    explicit EntryController(const Catalog& catalog,std::string district={}):catalog_(catalog),district_(district.empty()?catalog.district:std::move(district)){}
    void update(Point point);
    bool open();
    bool open(std::string_view id);
    bool accept();
    void decline();
    void leave();
    void set_admission(std::function<bool(std::string_view)> check){admission_=std::move(check);}
    State state()const{return state_;}
    const Mission* selected()const{return selected_;}
    const std::vector<const Mission*>& nearby()const{return nearby_;}
private:
    const Catalog& catalog_;
    std::string district_;
    State state_=State::roaming;
    const Mission* selected_{};
    std::vector<const Mission*> nearby_;
    std::function<bool(std::string_view)> admission_;
};
}
