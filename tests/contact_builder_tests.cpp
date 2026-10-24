#include "skate3/contact_builder.hpp"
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
std::uint32_t u(float x){return std::bit_cast<std::uint32_t>(x);}
float f(std::uint32_t x){return std::bit_cast<float>(x);}
template<class F>void rejects(F action,const char* why){bool caught=false;try{action();}catch(const std::exception&){caught=true;}require(caught,why);}
void row(auto& words,std::size_t index,std::array<float,4> value){for(unsigned i=0;i<4;++i)words[index*4+i]=u(value[i]);}
ContactBuildSnapshot fixture(){
    ContactBuildSnapshot s;s.timestep=u(.5f);auto& w=s.input.words;
    w[3]=0xAABBCCDD;row(w,1,{1,0,0,0});w[7]=0xDDCCBBAA;
    row(w,2,{1,0,0,.25f});row(w,3,{0,1,0,.5f});row(w,4,{0,0,1,.25f});w[23]=0x33333333;
    w[27]=0x11111111;row(w,7,{1,0,0,0});w[31]=0x22222222;
    row(w,8,{2,0,0,1});row(w,9,{2,0,0,1});row(w,10,{5,3,0,0});row(w,11,{5,3,0,0});w[43]=4;w[47]=12;
    auto& c=s.expected.compiled;c[3]=w[27];c[7]=w[31];row(c,2,{.5f,0,0,0});c[11]=8;
    row(c,3,{0,.5f,0,.5f});row(c,4,{0,0,.5f,.25f});row(c,6,{.5f,0,0,.5f});
    row(c,7,{1,0,0,0});c[31]=w[3];c[35]=c[39]=u(1);
    row(c,10,{0,1,0,0});c[43]=w[7];row(c,13,{0,0,1,0});c[55]=w[23];
    s.expected.effective_mass={u(2),u(2),u(2)};s.expected.inverse_response={u(.5f),u(.5f),u(.5f)};return s;
}
struct Provider {TripleWords expected{},inverse{};bool available=true;unsigned calls=0;};
bool captured(const TripleWords& mass,TripleWords& inverse,void* context){
    auto& state=*static_cast<Provider*>(context);++state.calls;
    require(mass==state.expected,"Reciprocal provider observes the recovered effective mass");
    inverse=state.inverse;return state.available;
}
void word(std::vector<std::uint8_t>& bytes,std::uint32_t value,bool little=false){for(unsigned i=0;i<4;++i)bytes.push_back(static_cast<std::uint8_t>(value>>((little?i:3-i)*8)));}
void output(std::vector<std::uint8_t>& bytes,const ContactBuildOutput& result){
    for(auto v:result.compiled)word(bytes,v);for(auto v:result.effective_mass)word(bytes,v);for(auto v:result.inverse_response)word(bytes,v);
}
std::vector<std::uint8_t> encode(const ContactBuildSnapshot& s){
    std::vector<std::uint8_t> bytes={'S','K','3','C','B','0','0','1'};
    word(bytes,1,true);word(bytes,1,true);word(bytes,static_cast<std::uint32_t>(s.origin),true);word(bytes,0,true);
    bytes.insert(bytes.end(),s.image_sha256.begin(),s.image_sha256.end());for(auto v:s.input.words)word(bytes,v);word(bytes,s.timestep);output(bytes,s.expected);return bytes;
}
void write(const std::filesystem::path& path,const std::vector<std::uint8_t>& bytes,bool fresh=false){
    if(fresh && std::filesystem::exists(path))throw std::runtime_error("Refusing existing output file");
    std::ofstream file(path,std::ios::binary|std::ios::trunc);
    if(!file.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))throw std::runtime_error("Cannot write test artifact");
}
struct Temporary {
    std::filesystem::path directory=std::filesystem::temp_directory_path()/("skate3-contact-build-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temporary(){if(!std::filesystem::create_directory(directory))throw std::runtime_error("Temporary directory collision");}
    ~Temporary(){std::error_code ec;std::filesystem::remove(directory/"build.s3build",ec);std::filesystem::remove(directory,ec);}
};
struct Input {UncompiledContact contact;std::uint32_t timestep;};
std::vector<Input> corpus(){
    std::uint32_t seed=0xB017D;
    const auto next=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;};
    std::vector<Input> cases;
    for(unsigned i=0;i<128;++i){
        auto s=fixture();auto& w=s.input.words;
        const auto value=[&](){if(i<64)return u(static_cast<float>(static_cast<int>(next()%65)-32)/16.f);const auto bits=next();return (bits&0x807FFFFF)|((121+next()%7)<<23);};
        // Rotated orthonormal frames and SPD tensors, not just identity axes
        // and diagonal responses. These deterministic constants avoid trig.
        for(auto index:{0u,1u,5u,6u,7u,12u,13u,14u,15u})for(unsigned lane=0;lane<3;++lane)w[index*4+lane]=value();
        w[43]=i%7==0?8:4;w[47]=i%5==0?8:12;
        if((w[43]&4)==0 && (w[47]&4)==0)w[47]|=4;
        w[32]=u(.5f+static_cast<float>(i%5));w[40]=u(1.5f+static_cast<float>(i%3));w[41]=u(2.5f);
        w[36]=u(1.25f);w[44]=u(3.25f);w[45]=u(.75f);w[35]=u(1);w[39]=u(.5f);
        const std::array<std::array<std::array<float,3>,3>,4> frames={{{{{1,0,0},{0,1,0},{0,0,1}}},
            {{{.6f,.8f,0},{-.8f,.6f,0},{0,0,1}}},{{{.8f,0,-.6f},{0,1,0},{.6f,0,.8f}}},
            {{{.48f,.64f,-.6f},{-.8f,.6f,0},{.36f,.48f,.8f}}}}};
        for(unsigned axis=0;axis<3;++axis)for(unsigned lane=0;lane<3;++lane)w[(2+axis)*4+lane]=u(frames[i%4][axis][lane]);
        if(i%4){w[33]=u(.125f);w[34]=u(-.0625f);w[42]=u(.09375f);w[37]=u(-.03125f);w[38]=u(.125f);w[46]=u(-.0625f);}
        cases.push_back({s.input,u(i%3==0?.5f:i%3==1?.25f:1.f/60.f)});
    }return cases;
}
std::vector<std::uint8_t> corpus_header(std::size_t count){std::vector<std::uint8_t> bytes={'S','K','3','C','B','R','0','1'};word(bytes,static_cast<std::uint32_t>(count),true);return bytes;}
std::vector<Input> read_corpus(const std::filesystem::path& path){
    std::ifstream file(path,std::ios::binary);std::array<std::uint8_t,12> head{};
    if(!file.read(reinterpret_cast<char*>(head.data()),12) || !std::equal(head.begin(),head.begin()+8,"SK3CBR01"))throw std::runtime_error("Invalid build corpus header");
    const auto count=std::uint32_t(head[8])|(std::uint32_t(head[9])<<8)|(std::uint32_t(head[10])<<16)|(std::uint32_t(head[11])<<24);
    if(count>4096)throw std::runtime_error("Build corpus too large");
    const auto read=[&](){std::array<std::uint8_t,4> b{};if(!file.read(reinterpret_cast<char*>(b.data()),4))throw std::runtime_error("Truncated build corpus");return (std::uint32_t(b[0])<<24)|(std::uint32_t(b[1])<<16)|(std::uint32_t(b[2])<<8)|b[3];};
    std::vector<Input> cases(count);for(auto& item:cases){for(auto& v:item.contact.words)v=read();item.timestep=read();}
    if(file.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing build corpus data");return cases;
}
}
int main(int argc,char** argv){
    try{
        const bool export_snapshot=argc==3 && std::string(argv[1])=="--export-synthetic";
        const bool export_corpus=argc==3 && std::string(argv[1])=="--export-corpus";
        const bool rust_policy=argc==4 && std::string(argv[1])=="--evaluate-corpus-rust-policy";
        const bool evaluate=argc==4 && (rust_policy || std::string(argv[1])=="--evaluate-corpus");
        if(argc!=1 && !export_snapshot && !export_corpus && !evaluate)throw std::runtime_error("Usage: skate3_contact_build_tests [--export-synthetic NEW | --export-corpus NEW | --evaluate-corpus INPUT NEW | --evaluate-corpus-rust-policy INPUT NEW]");
        const auto ops=reference_contact_build_candidate();const auto s=fixture();
        const auto actual=replay_contact_build(s,ops);const auto differences=compare(s.expected,actual);
        if(!differences.empty())std::cerr<<"golden mismatch word="<<differences[0].output_word<<" expected="<<std::hex<<differences[0].expected<<" actual="<<differences[0].actual<<std::dec<<'\n';
        require(differences.empty(),"Independent exact compiled-row/effective-mass/reciprocal fixture");
        const auto p=prepare_contact_candidate(s.input,s.timestep,ops.vector);
        require(p.active==std::array<bool,2>{true,true} && p.inverse_mass==std::array<std::uint32_t,2>{u(1),u(1)},"Native state bit 4 activation and inverse masses");
        require(p.combined_state_bit_8==8 && actual.compiled[11]==8,"Combined state bit 8 carried without floating conversion");
        require(actual.compiled[3]==s.input.words[27] && actual.compiled[7]==s.input.words[31],"Reaction pointer words preserved, never relocated");
        require(actual.compiled[31]==s.input.words[3] && actual.compiled[43]==s.input.words[7] && actual.compiled[55]==s.input.words[23],"Body/tag metadata survive the layout change");
        for(unsigned i=20;i<24;++i)require(actual.compiled[i]==0,"All accumulated impulse words start cleared");
        auto offset=s;row(offset.input.words,0,{0,1,0,0});offset.input.words[3]=s.input.words[3];
        row(offset.input.words,1,{1,1,0,0});offset.input.words[7]=s.input.words[7];
        row(offset.input.words,7,{1,1,0,0});offset.input.words[31]=s.input.words[31];
        const auto arms=prepare_contact_candidate(offset.input,s.timestep,ops.vector);
        require(arms.effective_mass==TripleWords{u(7),u(2),u(4)},"Off-center angular inertia enters effective mass with native reduction grouping");
        require(f(arms.angular_a[0][2])==-5 && f(arms.angular_a[2][0])==2 && f(arms.angular_a[2][3])==1,"Angular response and non-normal W carry");
        auto coupled=offset;coupled.input.words[33]=u(.125f);coupled.input.words[34]=u(-.0625f);coupled.input.words[42]=u(.09375f);
        const auto coupled_prepared=prepare_contact_candidate(coupled.input,s.timestep,ops.vector);
        require(coupled_prepared.angular_a[0][0]==u(.0625f) && coupled_prepared.angular_a[0][1]==u(-.09375f) && coupled_prepared.angular_a[0][2]==u(-5),"Packed XY/XZ/YZ components produce coupled angular response");
        auto inactive=offset;inactive.input.words[43]=8;row(inactive.input.words,12,{7,8,9,0});row(inactive.input.words,14,{4,5,6,0});
        const auto stopped=prepare_contact_candidate(inactive.input,s.timestep,ops.vector);
        require(!stopped.active[0] && stopped.inverse_mass[0]==0 && stopped.point_acceleration[0]==VectorWords{},"Inactive body contributes no mass/inertia/force response");
        require(stopped.effective_mass==TripleWords{u(1),u(1),u(1)},"Inactive body's offset inertia is not accidentally retained");
        auto accelerated=s;row(accelerated.input.words,0,{1,2,3,0});row(accelerated.input.words,12,{7,8,9,0});row(accelerated.input.words,14,{4,5,6,0});
        const auto acceleration=prepare_contact_candidate(accelerated.input,s.timestep,ops.vector);
        require(acceleration.point_acceleration[0]==VectorWords{u(10),u(2),u(12),0},"Fused torque cross arm plus force sign/order");
        auto moving=s;row(moving.input.words,5,{4,0,0,0});moving.input.words[23]=s.input.words[23];
        const auto prediction=prepare_contact_candidate(moving.input,s.timestep,ops.vector);
        require(prediction.predicted[0]==u(3) && prediction.restitution[0]==u(-.5f),"Timestep scales velocity, not a hidden 60Hz constant");
        auto dense=p;
        for(const auto values: {std::array<float,4>{1,-.5f,2,2.5f},std::array<float,4>{-1,-.5f,2,3.5f},std::array<float,4>{-1,.5f,2,2},std::array<float,4>{1,-.5f,-1,-1}}){
            dense.separation[0]=u(values[0]);dense.restitution[0]=u(values[1]);dense.predicted[0]=u(values[2]);
            const auto target=publish_contact_candidate(dense,{u(1),u(1),u(1)},ops.vector);
            require(target[24]==u(values[3]) && target[27]==u(values[0]),"Restitution selectors and positional separation remain distinct");
        }
        Provider provider{p.effective_mass,{u(.25f),u(.25f),u(.25f)}};
        auto captured_ops=ops;captured_ops.mass_response={&provider,captured};ContactWords compiled{};ContactBuildTrace trace;
        require(build_contact_candidate(s.input,s.timestep,compiled,captured_ops,&trace) && provider.calls==1,"Injected reciprocal provider used exactly once");
        require(compiled[8]==u(.25f) && compiled[24]==u(.25f) && trace.inverse_response==provider.inverse,"Captured inverse response is not recomputed with host division");
        compiled.fill(0xDEADBEEF);const auto before=compiled;trace.inverse_response.fill(0x12345678);provider.available=false;
        require(!build_contact_candidate(s.input,s.timestep,compiled,captured_ops,&trace),"Unavailable reciprocal response is explicit");
        require(compiled==before && trace.inverse_response==TripleWords{0x12345678,0x12345678,0x12345678},"No partial publication on provider failure");
        captured_ops.mass_response.evaluate=nullptr;require(!build_contact_candidate(s.input,s.timestep,compiled,captured_ops),"Absent reciprocal provider fails without invented response");
        auto bad=ops;bad.vector.greater_equal=nullptr;rejects([&]{build_contact_candidate(s.input,s.timestep,compiled,bad);},"Missing numerical backend rejected");require(compiled==before,"Missing-backend failure leaves output unchanged");
        auto singular=s;singular.input.words[43]=singular.input.words[47]=0;const auto degenerate=replay_contact_build(singular,ops);
        require(degenerate.effective_mass==TripleWords{} && degenerate.inverse_response==TripleWords{0x7F800000,0x7F800000,0x7F800000},"Singular response is not silently epsilon-clamped or zeroed");
        // Full kernel linkage on a synthetic contact, not original game geometry.
        ReactionWords reaction_a{},reaction_b{};auto contact=actual.compiled;
        contact_iteration_candidate(contact,reaction_a,reaction_b,reference_contact_candidate());
        require(f(reaction_a[0])==.5f && f(reaction_b[0])==-.5f && f(reaction_a[4])==.5f,"Compiled effective mass drives recovered contact solver");
        BodyWords body{};body[3]=u(1);body[31]=u(1);SimulationWords sim{};sim[40]=u(.5f);sim[41]=u(2);InertiaWords inertia{};inertia[6]=inertia[7]=u(100);
        dynamic_update_candidate(body,reaction_a,sim,inertia,reference_body_candidate());
        require(body[4]==u(1) && body[8]==u(1) && reaction_a==ReactionWords{},"Builder to contact solver to body update chain");
        const auto bytes=encode(s);require(bytes.size()==596,"Builder snapshot includes compiled words plus both mass checkpoints");
        Temporary temp;const auto file=temp.directory/"build.s3build";write(file,bytes);const auto loaded=read_contact_build_snapshot(file);
        require(compare(loaded.expected,replay_contact_build(loaded,ops)).empty(),"Mixed-endian builder snapshot exact replay");
        for(const auto length:{std::size_t(0),std::size_t(8),std::size_t(595)}){write(file,{bytes.begin(),bytes.begin()+length});rejects([&]{read_contact_build_snapshot(file);},"Truncated builder snapshot rejected");}
        for(const auto at:{std::size_t(0),std::size_t(8),std::size_t(12),std::size_t(16),std::size_t(20)}){auto corrupt=bytes;corrupt[at]=255;write(file,corrupt);rejects([&]{read_contact_build_snapshot(file);},"Invalid builder snapshot header rejected");}
        auto trailing=bytes;trailing.push_back(0);write(file,trailing);rejects([&]{read_contact_build_snapshot(file);},"Trailing builder snapshot bytes rejected");
        auto external=s;external.origin=Origin::external_unverified;write(file,encode(external));rejects([&]{read_contact_build_snapshot(file);},"External builder snapshot needs image hash");external.image_sha256[0]=0x74;write(file,encode(external));require(read_contact_build_snapshot(file).origin==Origin::external_unverified,"External builder snapshots retain their unverified origin");
        auto modified=actual;modified.compiled[3]^=1;modified.effective_mass[2]^=1;modified.inverse_response[2]^=1;const auto diff=compare(actual,modified);
        require(diff.size()==3 && diff[0].output_word==3 && diff[1].output_word==66 && diff[2].output_word==69,"Comparator covers compiled metadata and both reciprocal checkpoints");
        if(export_snapshot){write(argv[2],bytes,true);std::cout<<"Wrote SYNTHETIC builder snapshot (not Xbox capture)\n";}
        if(export_corpus){const auto cases=corpus();auto bytes_out=corpus_header(cases.size());for(const auto& c:cases){for(auto v:c.contact.words)word(bytes_out,v);word(bytes_out,c.timestep);}write(argv[2],bytes_out,true);std::cout<<"Wrote 128 SYNTHETIC contact-builder inputs\n";}
        if(evaluate){auto evaluator=ops;if(rust_policy)evaluator.vector.negative_multiply_subtract=[](float a,float b,float c){return std::fma(-a,b,c);};const auto cases=read_corpus(argv[2]);auto bytes_out=corpus_header(cases.size());for(const auto& c:cases){ContactBuildSnapshot item;item.input=c.contact;item.timestep=c.timestep;output(bytes_out,replay_contact_build(item,evaluator));}write(argv[3],bytes_out,true);std::cout<<"Evaluated "<<cases.size()<<" synthetic builder cases with "<<(rust_policy?"explicit Rust policy":"default reference candidate")<<'\n';}
        std::cout<<"PASS "<<checks<<" contact-builder checks (reference candidate, no Xbox parity claim)\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
