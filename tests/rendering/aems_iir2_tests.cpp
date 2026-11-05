#include "../../viewer/src/aems_iir2.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>
using skate3::viewer::AemsIir2;
void check(bool value) { if (!value) throw std::runtime_error("AEMS IIR2 check failed"); }
double response(bool high, double frequency) {
    AemsIir2 filter(high); filter.prepare(1000.f);
    double sum=0;
    for (std::size_t i=0;i<8192;++i) {
        float x=static_cast<float>(std::sin(6.283185307179586*frequency*static_cast<double>(i)/48000.));
        float y=filter.process(x,i%256); check(std::isfinite(y));
        if(i>=4096) sum+=static_cast<double>(y)*y;
    }
    return std::sqrt(sum/2048.);
}
int main() {
    AemsIir2 lp, hp(true);
    lp.prepare(25000.f); hp.prepare(0.f);
    for(float x : {-1.f,-0.f,0.f,0.123f,1.f}) {
        check(std::bit_cast<unsigned>(lp.process(x,0))==std::bit_cast<unsigned>(x));
        check(std::bit_cast<unsigned>(hp.process(x,0))==std::bit_cast<unsigned>(x));
    }
    lp.prepare(std::numeric_limits<float>::quiet_NaN());
    check(lp.process(0.5f,0)==0.5f);
    lp.prepare(1000.f);
    for(std::size_t i=0;i<256;++i) lp.process(i==0?1.f:0.f,i);
    lp.prepare(25000.f); lp.process(0.f,0); lp.prepare(1000.f);
    AemsIir2 fresh; fresh.prepare(1000.f);
    for(std::size_t i=0;i<256;++i) {
        const float x=i==0?1.f:0.f;
        check(std::bit_cast<unsigned>(lp.process(x,i))==std::bit_cast<unsigned>(fresh.process(x,i)));
    }
    const double low= response(false,100.), low_reject=response(false,10000.);
    const double high=response(true,10000.), high_reject=response(true,100.);
    check(low>0.98 && low<1.03 && high>0.98 && high<1.03);
    check(low_reject<0.02 && high_reject<0.02);
    std::printf("IIR2 bypass/reset/response passed: LP %g / %g; HP %g / %g\n",low,low_reject,high,high_reject);
}
