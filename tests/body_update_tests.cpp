#include "skate3/body_update.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace skate3::research;
unsigned checks=0;
void require(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
std::uint32_t u(float value){return std::bit_cast<std::uint32_t>(value);}
Snapshot fixture(){
    Snapshot s;s.kernel=Kernel::body_update;s.body[3]=u(1);s.body[8]=u(4);
    for(auto index:{7,11,15,19,23,27,35})s.body[index]=0xAABBCCDDu+static_cast<unsigned>(index);
    s.body[31]=u(1);s.body[39]=u(100);s.body[43]=4;
    s.inertia[0]=u(2);s.inertia[1]=u(3);s.inertia[2]=u(5);s.inertia[5]=u(2);
    s.inertia[6]=s.inertia[7]=u(100);s.simulation[40]=u(.5f);s.simulation[41]=u(2);
    s.simulation[42]=10;s.simulation[43]=u(100);s.simulation[37]=u(-2);
    s.expected.body=s.body;
    s.expected.body[4]=u(2);
    s.expected.body[16]=u(1);s.expected.body[21]=u(1);s.expected.body[26]=u(1);
    s.expected.body[28]=u(2);s.expected.body[32]=u(5);s.expected.body[33]=u(3);
    s.expected.body[37]=u(-2);s.expected.body[39]=u(16);s.expected.body[43]=5;
    return s;
}
std::vector<std::uint8_t> encode(const Snapshot& s){
    std::vector<std::uint8_t> bytes={'S','K','3','P','H','Y','0','1'};
    const auto word=[&](std::uint32_t value,bool little){for(unsigned i=0;i<4;++i)bytes.push_back(static_cast<std::uint8_t>(value>>((little?i:3-i)*8)));};
    word(2,true);word(3,true);word(0,true);word(0,true);
    bytes.insert(bytes.end(),s.image_sha256.begin(),s.image_sha256.end());
    const auto section=[&](const auto& values){for(auto value:values)word(value,false);};
    section(s.body);section(s.reactions);section(s.simulation);section(s.inertia);
    word(s.angular_squared,false);word(s.linear_squared,false);section(s.expected.body);
    for(unsigned i=0;i<12;++i)word(0,false);section(s.expected.reactions);return bytes;
}
void write_new(const std::filesystem::path& file,const std::vector<std::uint8_t>& bytes){
    if(std::filesystem::exists(file))throw std::runtime_error("Refusing to overwrite body snapshot");
    std::ofstream output(file,std::ios::binary);
    if(!output.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Cannot write synthetic body snapshot");
}
}
int main(int argc,char** argv){
    try{
        if(argc!=1 && !(argc==3 && std::string(argv[1])=="--export-synthetic"))
            throw std::runtime_error("Usage: skate3_body_tests [--export-synthetic NEW_FILE]");
        const auto ops=reference_body_candidate();const auto s=fixture();auto body=s.body;auto reactions=s.reactions;
        const auto trace=dynamic_update_candidate(body,reactions,s.simulation,s.inertia,ops);
        require(compare(s.expected,replay_body(s,ops)).empty(),"Independent complete-body synthetic expected words");
        for(std::size_t i=0;i<body.size();++i)require(body[i]==s.expected.body[i],"Every body output word matches analytical fixture");
        require(std::all_of(reactions.begin(),reactions.end(),[](auto w){return w==0;}),"All 64 reaction bytes cleared");
        require(!trace.linear.capped && !trace.angular.capped && trace.linear.selected_squared==u(16),"Uncapped branch publishes native selected squared speed");
        require(trace.prefix.linear_displacement[0]==u(2),"Trace preserves pre-drag displacement");
        // Input buffers are not rewritten and pointer words are not followed.
        for(auto index:{7,11,15,19,23,27,31,35})require(body[index]==s.body[index],"Opaque W metadata retained by complete update");
        auto one=s;one.reactions[0]=u(1);one.reactions[4]=u(.25f);one.reactions[8]=u(.5f);one.reactions[12]=u(-.5f);
        auto one_body=one.body;auto one_reactions=one.reactions;
        const auto reacted=dynamic_update_candidate(one_body,one_reactions,one.simulation,one.inertia,ops);
        require(one_body[4]==u(3.25f) && one_body[8]==u(6),"Separate reaction velocity and positional displacement");
        require(one_body[12]==u(1) && reacted.prefix.orientation_displacement[0]==0,"Angular reaction and orientation reaction are distinct");
        require(one_body[0]==0 && one_body[3]==u(1) && one_body[39]==u(38),"Cancelled orientation reaction leaves quaternion, not energy, unchanged");
        for(float maximum:{2.f,-2.f,0.f}){
            auto limited=s;limited.inertia[6]=u(maximum);auto b=limited.body;auto r=limited.reactions;
            const auto result=dynamic_update_candidate(b,r,limited.simulation,limited.inertia,ops);
            require(result.linear.capped && result.linear.selected_squared==u(maximum*maximum),"Cap-selected energy uses squared maximum");
            require(b[4]==u(2),"Cap occurs after position integration");
            require(b[8]==u(maximum==0?0.f:2.f),"Native cap ratio and two refinements scale velocity");
            require(b[39]==u(maximum*maximum),"Energy uses selected squared cap, not rounded scaled dot");
            if(maximum==0)require(result.linear.ratio==0 && result.linear.scale==0,"Zero ratio select defeats NaN from zero rsqrt refinement");
        }
        auto spin=s;spin.body[12]=u(4);spin.inertia[7]=0;auto spin_body=spin.body;auto spin_reactions=spin.reactions;
        auto tiny=s;tiny.inertia[6]=u(1e-19f);auto tiny_body=tiny.body;auto tiny_reactions=tiny.reactions;
        const auto tiny_trace=dynamic_update_candidate(tiny_body,tiny_reactions,tiny.simulation,tiny.inertia,ops);
        require(tiny_trace.linear.ratio!=0 && (tiny_trace.linear.ratio&0x7F800000)==0 && tiny_body[8]==0,"Subnormal cap ratio zero-select follows VMX comparison policy, not host gradual comparison");
        const auto spun=dynamic_update_candidate(spin_body,spin_reactions,spin.simulation,spin.inertia,ops);
        require(spun.angular.capped && spin_body[12]==0,"Angular cap applied");
        require(spin_body[0]!=0 && spin_body[3]!=u(1),"Angular cap does not retroactively undo orientation integration");
        for(float drag:{1.f,2.f,3.f,-1.f,std::bit_cast<float>(0x7FC00000u)}){
            auto d=s;d.inertia[8]=u(drag);auto b=d.body;auto r=d.reactions;
            dynamic_update_candidate(b,r,d.simulation,d.inertia,ops);
            const float expected=drag<2?(2-drag)*2:0;
            require(b[8]==u(expected),"Frequency-minus-drag clamp follows ordered positive comparison");
        }
        auto cadence=s;cadence.simulation[40]=u(.25f);cadence.simulation[41]=u(4);
        auto cadence_body=cadence.body;auto cadence_reactions=cadence.reactions;
        dynamic_update_candidate(cadence_body,cadence_reactions,cadence.simulation,cadence.inertia,ops);
        require(cadence_body[4]==u(1) && cadence_body[8]==u(4),"Caller owns cadence; no hidden 60Hz constant");
        // Force reset uses simulation +90, not hardcoded gravity, and preserves
        // force W's freshly updated sleep energy and torque W's cooldown counter.
        require(body[36]==s.simulation[36] && body[37]==s.simulation[37] && body[38]==s.simulation[38],"Original simulation force reset");
        require(body[40]==0 && body[41]==0 && body[42]==0 && body[43]==5,"Torque reset preserves cooldown metadata");
        auto repeated=s.body;auto repeated_reactions=s.reactions;
        dynamic_update_candidate(repeated,repeated_reactions,s.simulation,s.inertia,ops);
        require(repeated==body,"Replay determinism from identical raw buffers");
        dynamic_update_candidate(repeated,repeated_reactions,s.simulation,s.inertia,ops);
        require(repeated[4]==u(4) && repeated[5]==u(-.5f) && repeated[9]==u(-1),"Next update consumes stored simulation gravity");
        auto bad=ops;bad.divide=nullptr;auto unchanged=s.body;auto unchanged_reactions=s.reactions;bool rejected=false;
        try{dynamic_update_candidate(unchanged,unchanged_reactions,s.simulation,s.inertia,bad);}catch(const std::invalid_argument&){rejected=true;}
        require(rejected && unchanged==s.body && unchanged_reactions==s.reactions,"Missing backend rejected before any mutation");
        require(ops.vector.scalar.multiply(1,1)==1,"Numerical backend remains usable after cap paths");
        auto wrong_reaction=s.expected;wrong_reaction.reactions[0]=0x01020304;
        const auto reaction_diff=compare(wrong_reaction,replay_body(s,ops));
        require(reaction_diff.size()==1 && reaction_diff[0].output_word==56,"Snapshot comparison checks all reaction output words, not just body fields");
        const auto bytes=encode(s);require(bytes.size()==808,"Body snapshot v2 includes all reaction output bytes");
        const auto folder=std::filesystem::temp_directory_path()/("skate3-body-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if(!std::filesystem::create_directory(folder))throw std::runtime_error("Temporary directory collision");
        const auto file=folder/"body.s3physics";
        try{
            write_new(file,bytes);const auto loaded=read_snapshot(file);
            require(loaded.kernel==Kernel::body_update && compare(loaded.expected,replay_body(loaded,ops)).empty(),"Complete-body snapshot roundtrip and exact replay");
            bool wrong_api=false;try{replay(loaded,host_ieee_candidate());}catch(const std::invalid_argument&){wrong_api=true;}
            require(wrong_api,"Scalar-only replay cannot silently supply rotation math");
        }catch(...){std::error_code ec;std::filesystem::remove(file,ec);std::filesystem::remove(folder,ec);throw;}
        std::filesystem::remove(file);std::filesystem::remove(folder);
        if(argc==3){write_new(argv[2],bytes);std::cout<<"Wrote SYNTHETIC full-body fixture (not Xbox capture): "<<argv[2]<<'\n';}
        std::cout<<"PASS "<<checks<<" complete-body candidate checks (no contact solver or Xbox parity claim)\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
