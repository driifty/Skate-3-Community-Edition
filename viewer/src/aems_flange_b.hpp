// Adapted from Skate 3 Rust skate-audio bus/flange.rs, dsp/delay.rs,
// dsp/gain.rs and bus/env.rs (GPL-3.0-only; license retained in docs/licenses/).
// TU3 82490270 / 8248FE68 / 8248FFF8 / 82490B60. This is return B only.
#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
namespace skate3::viewer::audio {
inline constexpr std::size_t kAemsFlangeFrames=256;
// Sen0 Level arithmetic is intentionally1/65, including its flat remainder.
struct AemsFlangeLevel {
    float target{1.f},current{1.f}; bool started{};
    float at(std::size_t i)const {
        const float step=(target-current)*0.015384615f;
        return current==target?target:current+float(std::min(i,std::size_t{64}))*step;
    }
    void begin(){if(!started){current=target;started=true;}}
    void finish(){current=target;}
};
class AemsFlangeReturnB {
    std::array<float,721> line_{}; // round(15ms*48000)+1, mono, feedback class default0.
    std::size_t write_{},taps_{};bool running_{},enabled_{},gain_started_{};
    float delay_phase_{},eq_phase_{},delay_period_{4.f},eq_period_{1.f/0.3f};
    float delay_centre_{0.0005f},delay_amount_{0.6f},eq_centre_{250.f},eq_amount_{};
    float gain_{1.f},applied_gain_{1.f};AemsFlangeLevel env_;
    float last_delay_{},last_eq_{};
    static float lfo(float& phase,float period,float centre,float amount) {
        const float p=phase+float(kAemsFlangeFrames)/48000.f;
        phase=period>0.f?p-std::trunc(p/period)*period:0.f;
        const float x=period>0.f?6.2831855f*phase/period:0.f;
        return centre+(centre*amount)*static_cast<float>(std::sin(double(x)));
    }
    static void gain_ramp(std::array<float,kAemsFlangeFrames>& x,float start,float step) {
        std::array<float,4> lanes{start,start+step,std::fma(step,2.f,start),std::fma(step,3.f,start)};
        const float stride=step*4.f,flat=std::fma(step,64.f,start);
        for(std::size_t group=0;group<2;++group){
            for(std::size_t chunk=0;chunk<8;++chunk)for(std::size_t lane=0;lane<4;++lane){
                const float g=chunk==0?lanes[lane]:std::fma(float(chunk),stride,lanes[lane]);
                x[group*32+chunk*4+lane]*=g;
            }
            if(group==0)for(auto& lane:lanes)lane=std::fma(8.f,stride,lane);
        }
        for(std::size_t i=64;i<x.size();++i)x[i]*=flat;
    }
public:
    // Nine shipped fields by offset0..32. Fields0/12/32 are stored only;
    // PI20 gain/Q stay1/3(bypass), delay feedback stays0, not preset[8].
    void apply(const std::array<float,9>& preset={1.7f,0.3f,0.f,1.f,250.f,0.0005f,0.25f,0.6f,0.11f}) {
        delay_period_=1.f/preset[6];eq_period_=1.f/preset[1];
        delay_centre_=preset[5];delay_amount_=preset[7];eq_centre_=preset[4];eq_amount_=preset[2];
        delay_phase_=eq_phase_=0.f;enabled_=true;
    }
    bool enabled()const{return enabled_;}
    void set_levels(int gain,int env){
        constexpr float inv=std::bit_cast<float>(0x38000100u);
        gain_=float(gain)*inv;env_.target=float(env)*inv;
    }
    float delay_seconds()const{return last_delay_;}
    float eq_frequency()const{return last_eq_;}
    float delay_phase()const{return delay_phase_;}
    // input is post-Gain Send B mono sum. Caller folds native centre to stereo.
    // env is an explicit tap retained for the future shared environment network.
    void render(std::array<float,kAemsFlangeFrames>& input,bool active,
                std::array<float,kAemsFlangeFrames>& env) {
        if(!enabled_)return;
        last_delay_=lfo(delay_phase_,delay_period_,delay_centre_,delay_amount_);
        last_eq_=lfo(eq_phase_,eq_period_,eq_centre_,eq_amount_);
        if(!active)return;
        const auto d=std::size_t(std::round(last_delay_*48000.f));
        if(d==0){running_=false;}
        else {
            // Shipped B spans9.6..38.4samples, within native15ms line.
            if(!running_){line_.fill(0.f);write_=0;taps_=d;running_=true;}
            const bool fade=taps_!=d;
            for(std::size_t i=0;i<input.size();++i){
                const float current=line_[(write_+line_.size()-d)%line_.size()];
                float y=current;
                if(fade&&i<128){const float r=float(127-i)*(1.f/128.f);const float old=line_[(write_+line_.size()-taps_)%line_.size()];y=(1.f-r)*current+r*old;}
                line_[write_]=input[i];input[i]=y;write_=(write_+1)%line_.size();
            }
            taps_=d;
        }
        // PI20 stays bypassed; its250Hz parameter still advances/is retained.
        env_.begin();for(std::size_t i=0;i<input.size();++i)env[i]+=env_.at(i)*input[i];env_.finish();
        if(!gain_started_){applied_gain_=gain_;gain_started_=true;}
        const float step=(gain_-applied_gain_)*(1.f/64.f);
        if(step==0.f){if(applied_gain_!=1.f)for(auto& x:input)x*=applied_gain_;}
        else gain_ramp(input,applied_gain_,step);
        applied_gain_=gain_;
    }
};
} // namespace skate3::viewer::audio
