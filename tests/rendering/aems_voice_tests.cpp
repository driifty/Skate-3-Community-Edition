#include "../../viewer/src/aems_flip_audio.hpp"
#include <cstdio>
#include <cstdlib>
using namespace skate3::viewer::audio;
void check(bool v) { if(!v) { std::fputs("AEMS voice lifecycle regression failed\n", stderr); std::exit(1); } }
int main() {
    std::vector<AemsTrickPcm> samples(1);
    samples[0].rate=48000; samples[0].mono={1.f,0.5f};
    AemsFlipVoiceMixer mixer(samples,1.f);
    std::array<float,kAemsFlipBlockSamples> block{};
    for(int i=0;i<100;++i) {
        auto id=mixer.open(0,{}); check(id!=0);
        block.fill(0.f); mixer.render(block);
        check(block[0]>0.f && block[2]>0.f);
        check(!mixer.query(id).alive);
    }
    samples[0].mono={1.f};
    auto id=mixer.open(0,{}); mixer.set(id,0,2048);
    block.fill(0.f); mixer.render(block);
    check(block[0]>0.7f && block[2]>0.35f && block[2]<0.36f && block[4]==0.f);
    check(!mixer.query(id).alive);
    samples[0].mono.assign(1024,1.f);
    id=mixer.open(0,{}); mixer.pause(id); mixer.release(id);
    mixer.resume(id); check(!mixer.query(id).alive);
    id=mixer.open(0,{}); mixer.release(id); block.fill(0.f); mixer.render(block);
    check(block[0]>0.f && block[30]>0.f && block[32]==0.f);
    block.fill(0.f); mixer.render(block);
    for(float x:block) check(x==0.f);
    // Flange return B: whole-sample impulse, inactive LFO advancement, bounds.
    AemsFlangeReturnB ret; ret.apply(); ret.set_levels(32767,0);
    std::array<float,kAemsFlangeFrames> mono{},env{};mono[0]=1.f;
    ret.render(mono,true,env);
    const auto tap=static_cast<std::size_t>(std::round(ret.delay_seconds()*48000.f));
    check(tap==24 && mono[tap]==1.f && ret.eq_frequency()==250.f);
    for(std::size_t i=0;i<mono.size();++i)check(i==tap||mono[i]==0.f);
    for(float x:env)check(x==0.f);
    const float before=ret.delay_phase();mono.fill(0.f);ret.render(mono,false,env);
    check(ret.delay_phase()!=before);
    float lo=1.f,hi=0.f;
    for(int b=0;b<1500;++b){ret.render(mono,false,env);lo=std::min(lo,ret.delay_seconds());hi=std::max(hi,ret.delay_seconds());}
    check(std::abs(lo-0.0002f)<1.e-7f&&std::abs(hi-0.0008f)<1.e-7f);
    // Distinguish routing and Send B11 from Send A5 and dry8; normal volume once.
    samples[0].mono.assign(512,0.f);samples[0].mono[0]=1.f;
    AemsFlipVoiceMixer wet(samples,0.5f);wet.enable_flange_b();wet.set_flange_b_levels(32767,0);
    id=wet.open(0,{},true);wet.set(id,2,16384);wet.set(id,8,0);wet.set(id,5,0);wet.set(id,11,32767);
    block.fill(0.f);wet.render(block);
    check(block[0]==0.f&&block[48]>0.176f&&block[48]<0.178f&&block[48]==block[49]);
    check(wet.flange_b_input_peak()>0.25f&&wet.flange_b_peak()>0.25f);
    AemsFlipVoiceMixer off(samples,1.f);
    id=off.open(0,{},true);off.set(id,8,0);off.set(id,11,32767);
    block.fill(0.f);off.render(block);for(float x:block)check(x==0.f);
    AemsFlipVoiceMixer no_route(samples,1.f);no_route.enable_flange_b();
    id=no_route.open(0,{},false);no_route.set(id,8,0);no_route.set(id,11,32767);
    block.fill(0.f);no_route.render(block);for(float x:block)check(x==0.f);
    std::puts("AEMS voice lifecycle and retail flange B impulse/routing/levels/LFO passed");
}

