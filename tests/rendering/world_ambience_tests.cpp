#include "../../viewer/src/world_ambience_state.hpp"
#include <cstdio>
#include <cstdlib>
using namespace skate3::viewer::audio;
void check(bool v) {if(!v){std::fputs("ambience phase regression\n",stderr);std::exit(1);}}
int main() {
    WorldAmbienceState s;
    check(s.input(2.5f,2.5f)==32767);
    auto c=s.process(1,0.1f,2.5f,2.5f,false);
    check(c.start_bed && s.current==1 && s.in_time==0.f);
    s.process(1,2.5f,2.5f,2.5f,false);
    check(s.phase==AmbiencePhase::fade_in && s.input(2.5f,2.5f)==0);
    s.process(1,.01f,2.5f,2.5f,false); check(s.phase==AmbiencePhase::steady);
    c=s.process(2,.1f,2.5f,2.5f,true);
    check(c.start_crossfade && !c.stop_bed && s.out_time==0.f && s.current==1);
    s.process(2,.5f,2.5f,2.5f,true);
    const auto out=s.out_time;
    s.process(1,.123f,2.5f,2.5f,true);
    check(s.phase==AmbiencePhase::fade_in && s.in_time==2.f && s.out_time==out);
    s.process(1,.5f,2.5f,2.5f,true);
    c=s.process(1,.01f,2.5f,2.5f,true);
    check(c.stop_crossfade && s.phase==AmbiencePhase::steady);
    s.process(2,.1f,2.5f,2.5f,false);
    c=s.process(2,2.5f,2.5f,2.5f,false);check(!c.stop_bed);
    c=s.process(2,.01f,2.5f,2.5f,false);
    check(c.stop_bed && s.phase==AmbiencePhase::silent && s.current==1);
    c=s.process(2,.1f,2.5f,2.5f,false);
    check(c.start_bed && s.current==2 && s.in_time==0.f);
    // A different desired zone during fade-in waits until that fade completes.
    c=s.process(3,3.f,2.5f,2.5f,false);
    check(!c.start_bed && s.current==2 && s.phase==AmbiencePhase::steady);
    s.phase=AmbiencePhase::fade_in; s.in_time=0.f;
    check(s.input(0.f,0.f)==0); // NaN integer + wrapping complement, no invented epsilon.
    std::puts("ambience boundaries/reversal/switch/crossfade/zero-duration passed");
}
