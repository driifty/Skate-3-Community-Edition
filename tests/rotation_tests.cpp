#include "skate3/rotation_probe.hpp"
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace skate3::research;
unsigned checks=0;
void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
std::uint32_t u(float value){return std::bit_cast<std::uint32_t>(value);}
float f(std::uint32_t value){return std::bit_cast<float>(value);}
template<class F>void rejects(F action,const char* why){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}require(rejected,why);}
BodyWords identity(){BodyWords b;b.fill(0xDEADBEEF);b[0]=b[1]=b[2]=0;b[3]=u(1.f);return b;}
bool written(std::size_t word){return word<4 || (word>=16 && word<=34 && word%4!=3);}
InertiaWords tensor(){InertiaWords t{};t[0]=u(2);t[1]=u(3);t[2]=u(5);return t;}
unsigned estimate_calls=0;
std::uint32_t seeded_estimate(std::uint32_t value){++estimate_calls;require(value==u(1.f),"Seeded norm supplied to estimate");return u(.75f);}
}
int main(){
    try{
        using namespace skate3::research;
        const auto ops=reference_rotation_candidate();
        // These are the CURRENT upstream table outputs, not its stale fixture
        // expecting exact powers-of-two reciprocals. No hardware claim.
        require(rex_reference_rsqrt(0x3F800000)==0x3F7FF400,"Table estimate of 1, not host exact sqrt");
        require(rex_reference_rsqrt(0x40800000)==0x3EFFF400,"Table estimate of 4");
        require(rex_reference_rsqrt(0x3E800000)==0x3FFFF400,"Table estimate of quarter");
        require(rex_reference_rsqrt(0x41800000)==0x3E7FF400,"Table estimate of 16");
        require(rex_reference_rsqrt(0)==0x7F800000 && rex_reference_rsqrt(0x80000000)==0xFF800000,"Signed zero estimate");
        require(rex_reference_rsqrt(1)==0x7F800000 && rex_reference_rsqrt(0x807FFFFF)==0xFF800000,"Subnormal estimate follows reference flushing");
        require(rex_reference_rsqrt(0x7F800000)==0 && rex_reference_rsqrt(0xFF800000)==0x7FC00000,"Infinity estimate policy");
        require(rex_reference_rsqrt(0x7FA12345)==0x7FE12345 && rex_reference_rsqrt(0xFFA12345)==0xFFE12345,"Quiet NaN preserving sign and payload");
        require(rex_reference_rsqrt(u(-1.f))==0x7FC00000,"Negative finite estimate");
        // Exercise every interpolation segment, exponent parity and exponent
        // extremes. The accuracy bound is a sanity check, not a word oracle.
        for(unsigned exponent: {1u,2u,63u,126u,127u,128u,190u,253u,254u})
            for(unsigned mantissa=0;mantissa<0x800000;mantissa+=512){
                const auto bits=(exponent<<23)|mantissa;
                const double target=1.0/std::sqrt(static_cast<double>(f(bits)));
                const double value=f(rex_reference_rsqrt(bits));
                require(std::isfinite(value) && value>0,"Table stays positive/finite for positive normal input");
                require(std::abs(value/target-1)<.001,"Lookup interpolation sanity bound");
            }
        require(u(ops.negative_multiply_subtract(1,1,1))==0x80000000,"VNMSUB negate-after-fused-subtract zero sign");
        require(u(ops.scalar.multiply(f(1),1))==0,"Software VMX candidate input flushing");
        require(ops.equal(f(1),0.f) && !ops.equal(f(0x7FC00000),0.f),"Vector equality uses candidate FTZ and ordered NaN rules");
        require(u(ops.scalar.multiply(f(0x00800000),.5f))==0,"Software VMX candidate output flushing");
        const VectorWords a={0x3f800000,0x3fc00000,0x3f8ccccd,0x3ff33333};
        const VectorWords b={0x40000000,0x40700000,0x4013d70a,0x40b051eb};
        require(ops.dot3(a,b)==0x4122A7F0,"Existing ReXGlue dot3 instruction fixture");
        require(ops.dot4(a,b)==0x41A5147B,"Existing ReXGlue dot4 instruction fixture");
        auto nan_w=a;nan_w[3]=0x7FC00000;require(ops.dot3(nan_w,b)==ops.dot3(a,b),"Dot3 excludes W even when it is NaN");
        const VectorWords overflow={0x7F7FFFFF,0x7F7FFFFF,0,0};
        require(ops.dot3(overflow,overflow)==0x7FC00000,"Dot overflow reference canonical NaN");
        const VectorWords cancellation={u(0x1p25f),u(1),u(-0x1p25f),u(1)};
        const VectorWords ones={u(1),u(1),u(1),u(1)};
        require(ops.dot4(cancellation,ones)==0,"Dot4 uses paired sums rather than left-to-right sum");
        auto body=identity();const auto before=body;
        const auto trace=rotation_inertia(body,tensor(),{},ops);
        require(trace.candidate==VectorWords{0,0,0,u(1)},"Identity candidate quaternion");
        require(trace.norm_squared==u(1) && trace.initial_estimate==0x3F7FF400,"Trace records native estimate checkpoint");
        require(trace.normalized==VectorWords{0,0,0,u(1)},"Two refinements normalize identity");
        require(body[16]==u(1) && body[17]==0 && body[18]==0,"Identity right basis");
        require(body[20]==0 && body[21]==u(1) && body[22]==0,"Identity up basis");
        require(body[24]==0 && body[25]==0 && body[26]==u(1),"Identity forward basis");
        require(body[28]==u(2) && body[29]==0 && body[30]==0,"Inverse tensor full packed words");
        require(body[32]==u(5) && body[33]==u(3) && body[34]==0,"Inverse tensor split is ZZ YY YZ");
        for(std::size_t i=0;i<body.size();++i)if(!written(i))require(body[i]==before[i],"Preserve every non-kernel word including all W metadata");
        // Explicit injected estimate proves exactly two native refinement steps,
        // rather than replacing normalization with exact host sqrt/divide.
        auto seeded_ops=ops;seeded_ops.reciprocal_sqrt_estimate=seeded_estimate;
        auto seeded_body=identity();const auto seeded=rotation_inertia(seeded_body,tensor(),{},seeded_ops);
        require(estimate_calls==1 && seeded.initial_estimate==u(.75f),"Single injected estimate");
        require(seeded.refined_estimates[0]==u(.9140625f),"First native Newton refinement");
        require(seeded.refined_estimates[1]!=u(1.f) && seeded.normalized[3]==seeded.refined_estimates[1],"Second refinement retained, not replaced by exact normalization");
        auto spinning=identity();const auto spin=rotation_inertia(spinning,tensor(),{u(2),0,0,0},ops);
        require(spin.candidate==VectorWords{u(1),0,0,u(1)},"Rotation displacement, no extra timestep and no Euler conversion");
        require(std::abs(f(spin.normalized[0])-std::sqrt(.5f))<1e-6f && spin.normalized[0]==spin.normalized[3],"Nonzero rotation normalizes coupled real and imaginary parts");
        auto negative=identity();negative[3]=u(-1);const auto neg=rotation_inertia(negative,tensor(),{},ops);
        require(neg.normalized[3]==u(-1),"Quaternion sign is not canonicalized");
        // Independent double-precision geometric oracle: broad sign/layout
        // coverage, not an assertion of word parity or a replacement kernel.
        for(int i=1;i<=257;++i){
            const double x=std::sin(i*.13),y=std::cos(i*.27),z=std::sin(i*.43),w=std::cos(i*.59);
            const double length=std::sqrt(x*x+y*y+z*z+w*w);
            auto sample=identity();sample[0]=u(static_cast<float>(x/length));sample[1]=u(static_cast<float>(y/length));
            sample[2]=u(static_cast<float>(z/length));sample[3]=u(static_cast<float>(w/length));
            const auto saved=sample;
            const auto rotation=rotation_inertia(sample,tensor(),{},ops);
            const double qx=f(rotation.normalized[0]),qy=f(rotation.normalized[1]),qz=f(rotation.normalized[2]),qw=f(rotation.normalized[3]);
            const std::array<std::array<double,3>,3> expected={{{1-2*(qy*qy+qz*qz),2*(qx*qy+qz*qw),2*(qx*qz-qy*qw)},
                {2*(qx*qy-qz*qw),1-2*(qx*qx+qz*qz),2*(qy*qz+qx*qw)},
                {2*(qx*qz+qy*qw),2*(qy*qz-qx*qw),1-2*(qx*qx+qy*qy)}}};
            for(unsigned row=0;row<3;++row)for(unsigned col=0;col<3;++col)
                require(std::abs(f(sample[16+4*row+col])-expected[row][col])<2e-6,"Basis signs and transpose against independent geometric oracle");
            const auto component=[&](unsigned r,unsigned c){return static_cast<double>(f(sample[16+4*r+c]));};
            const auto inverse=[&](unsigned r,unsigned c){return 2*component(0,r)*component(0,c)+3*component(1,r)*component(1,c)+5*component(2,r)*component(2,c);};
            require(std::abs(f(sample[28])-inverse(0,0))<2e-6 && std::abs(f(sample[29])-inverse(0,1))<2e-6 && std::abs(f(sample[30])-inverse(0,2))<2e-6,"Full inverse tensor layout against independent oracle");
            require(std::abs(f(sample[32])-inverse(2,2))<2e-6 && std::abs(f(sample[33])-inverse(1,1))<2e-6 && std::abs(f(sample[34])-inverse(1,2))<2e-6,"Split inverse tensor layout against independent oracle");
            for(std::size_t j=0;j<sample.size();++j)if(!written(j))require(sample[j]==saved[j],"Metadata preserved across nontrivial rotations");
        }
        auto zero=identity();zero[3]=0;const auto invalid=rotation_inertia(zero,tensor(),{},ops);
        for(auto value:invalid.normalized)require(std::isnan(f(value)),"Zero quaternion does not silently become identity");
        auto missing=ops;missing.reciprocal_sqrt_estimate=nullptr;auto unchanged=identity();
        rejects([&]{rotation_inertia(unchanged,tensor(),{},missing);},"Missing estimate backend rejected");
        require(unchanged==identity(),"Reject incomplete backend before writes");
        std::cout<<"PASS "<<checks<<" rotation/inertia checks (reference arithmetic candidate, no Xbox parity claim)\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
