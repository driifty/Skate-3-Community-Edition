#include "skate3/physics_probe.hpp"
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
using namespace skate3::research;
unsigned checks=0;
void require(bool value,const char* message) {++checks;if(!value)throw std::runtime_error(message);}
std::uint32_t bits(float value) {return std::bit_cast<std::uint32_t>(value);}
template<class F> void rejects(F action,const char* message) {
    bool rejected=false;try{action();}catch(const std::exception&){rejected=true;} require(rejected,message);
}
void vector_at(auto& words,std::size_t at,std::array<float,4> values) {
    for(std::size_t i=0;i<4;++i)words[at+i]=bits(values[i]);
}
Snapshot synthetic_prefix() {
    Snapshot capture; capture.kernel=Kernel::displacement_prefix;
    // Deliberately non-retail timestep: the kernel must not hardcode 60 Hz.
    capture.simulation[40]=bits(0.5f);
    vector_at(capture.body,4,{10,20,30,0}); capture.body[7]=0xDEADBEEF;
    vector_at(capture.body,8,{3,5,-2,0});
    vector_at(capture.body,12,{2,-1,4,0});
    vector_at(capture.body,36,{2,-4,0,0});
    vector_at(capture.body,40,{0,8,-2,0});
    vector_at(capture.reactions,0,{0.25f,-0.5f,1,0});
    vector_at(capture.reactions,4,{0.5f,-1,2,0});
    vector_at(capture.reactions,8,{1,0,-0.25f,0});
    vector_at(capture.reactions,12,{-0.5f,0.5f,1,0});
    capture.expected.body=capture.body;
    vector_at(capture.expected.body,4,{12.75f,20,32,0});capture.expected.body[7]=0xDEADBEEF;
    vector_at(capture.expected.prefix.linear_displacement,0,{2.25f,1,0,0});
    vector_at(capture.expected.prefix.angular_displacement,0,{2,1.5f,1.25f,0});
    vector_at(capture.expected.prefix.orientation_displacement,0,{1.5f,2,2.25f,0});
    return capture;
}
std::vector<std::uint8_t> encode(const Snapshot& capture) {
    std::vector<std::uint8_t> bytes={'S','K','3','P','H','Y','0','1'};
    const auto word=[&](std::uint32_t value,bool little) {
        for(unsigned i=0;i<4;++i)bytes.push_back(static_cast<std::uint8_t>(value>>((little?i:3-i)*8)));
    };
    word(1,true);word(static_cast<std::uint32_t>(capture.kernel),true);
    word(static_cast<std::uint32_t>(capture.origin),true);word(0,true);
    bytes.insert(bytes.end(),capture.image_sha256.begin(),capture.image_sha256.end());
    const auto section=[&](const auto& values){for(auto value:values)word(value,false);};
    section(capture.body);section(capture.reactions);section(capture.simulation);section(capture.inertia);
    word(capture.angular_squared,false);word(capture.linear_squared,false);
    section(capture.expected.body);section(capture.expected.prefix.linear_displacement);
    section(capture.expected.prefix.angular_displacement);section(capture.expected.prefix.orientation_displacement);
    return bytes;
}
void write(const std::filesystem::path& path,const std::vector<std::uint8_t>& bytes) {
    std::ofstream file(path,std::ios::binary|std::ios::trunc);
    if(!file.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Cannot write synthetic fixture");
}
struct Temporary {
    std::filesystem::path directory=std::filesystem::temp_directory_path()/
        ("skate3-probe-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temporary(){if(!std::filesystem::create_directory(directory))throw std::runtime_error("Temporary directory collision");}
    ~Temporary(){std::error_code ec;std::filesystem::remove(directory/"probe.s3physics",ec);std::filesystem::remove(directory,ec);}
};
}
int main(int argc,char** argv) {
    try {
        if(argc!=1 && !(argc==3 && std::string(argv[1])=="--export-synthetic"))
            throw std::runtime_error("Usage: skate3_physics_tests [--export-synthetic NEW_FILE]");
        using namespace skate3::research;
        const auto ops=host_ieee_candidate();
        const auto capture=synthetic_prefix();
        require(compare(capture.expected,replay(capture,ops)).empty(),"Prefix exact synthetic words");
        const auto before=capture.body;
        auto body=before;
        displacement_prefix(body,capture.reactions,capture.simulation,ops);
        for(std::size_t i=0;i<body.size();++i)
            if(i<4 || i>6)require(body[i]==before[i],"Prefix preserves every non-position word");
        require(body[7]==0xDEADBEEF,"Position metadata W preserved bit-for-bit");
        // Cancellation distinguishes fused vs separately rounded multiply/add.
        require(bits(ops.fused_multiply_add(0x1.000002p0f,0x1.fffffcp-1f,-1.f))==bits(-0x1p-46f),"Real fused binary32 multiply-add");
        auto fused_case=capture;fused_case.simulation[40]=bits(0x1.fffffcp-1f);
        fused_case.body[36]=bits(0x1.000002p0f);fused_case.body[8]=bits(-1.f);fused_case.reactions[0]=0;
        const auto fused_out=replay(fused_case,ops);
        require(fused_out.prefix.linear_displacement[0]==bits(-0x1.fffffcp-47f),"Prefix retains first FMA residual");
        auto order_case=capture;order_case.simulation[40]=bits(1.f);
        order_case.body[4]=bits(0x1p25f);order_case.body[36]=0;order_case.body[8]=bits(1.f);
        order_case.reactions[0]=0;order_case.reactions[4]=bits(-0x1p25f);
        require(replay(order_case,ops).body[4]==bits(1.f),"Position adds base plus reaction before displacement");
        // Scalar FMULS rounds the factor BEFORE FMADDS, unlike one long FMA.
        BodyWords scalar_body{};scalar_body[31]=bits(0x1.fffffcp-1f);
        InertiaWords scalar_inertia{};scalar_inertia[5]=bits(0x1.000002p0f);
        SimulationWords scalar_sim{};scalar_sim[43]=bits(1.f);
        sleep_tail(scalar_body,scalar_inertia,scalar_sim,bits(1.f),bits(-1.f),ops);
        require(scalar_body[39]==0,"Sleep factor multiply rounds before the fused energy sum");
        auto changed=capture.expected;changed.body[7]^=1;changed.prefix.angular_displacement[2]^=0x80000000;
        const auto differences=compare(capture.expected,changed);
        require(differences.size()==2 && differences[0].output_word==7 && differences[1].output_word==50,"Word differences include metadata and vector lane offsets");
        require(differences[0].expected==0xDEADBEEF && differences[0].actual==0xDEADBEEE,"Difference preserves raw words");
        rejects([&]{auto b=before;displacement_prefix(b,capture.reactions,capture.simulation,{});},"Missing numerical backend rejected");
        const auto tail=[&](float previous,float minimum,std::uint32_t counter,std::uint32_t limit,
                            float angular,float linear,std::uint32_t expected_counter,float expected_energy) {
            BodyWords b; b.fill(0x12345678);b[31]=bits(0.5f);b[39]=bits(previous);b[43]=counter;
            const auto saved=b;InertiaWords inertia{};inertia[5]=bits(2.f);
            SimulationWords sim{};sim[42]=limit;sim[43]=bits(minimum);
            sleep_tail(b,inertia,sim,bits(angular),bits(linear),ops);
            require(b[43]==expected_counter,"Cooldown branch result");
            if(std::isnan(expected_energy)) require(std::isnan(std::bit_cast<float>(b[39])),"NaN energy stored without finite sanitization");
            else require(b[39]==bits(expected_energy),"Energy uses supplied cap-selected squares");
            for(std::size_t i=0;i<b.size();++i)if(i!=39 && i!=43)require(b[i]==saved[i],"Sleep tail preserves unrelated body words");
        };
        const float nan=std::numeric_limits<float>::quiet_NaN();
        tail(.5f,.5f,4,10,.125f,.125f,5,.25f);
        tail(.25f,.5f,4,10,.125f,.125f,5,.25f);
        tail(.125f,.5f,4,10,.125f,.125f,4,.25f);
        tail(.5f,.25f,4,10,.125f,.125f,0,.25f);
        tail(.5f,.125f,4,10,.125f,.125f,0,.25f);
        tail(nan,.5f,4,10,.125f,.125f,5,.25f);
        tail(.5f,nan,4,10,.125f,.125f,0,.25f);
        tail(.5f,.5f,4,10,nan,.125f,0,nan);
        tail(.5f,.5f,0xFFFFFFFF,10,.125f,.125f,0,.25f);
        tail(.5f,.5f,4,0,.125f,.125f,0,.25f);
        tail(.5f,.5f,10,10,.125f,.125f,10,.25f);
        tail(.125f,.5f,20,10,.125f,.125f,10,.25f);
        auto invalid=capture;invalid.kernel=static_cast<Kernel>(99);
        rejects([&]{replay(invalid,ops);},"Unknown replay kernel rejected");
        Temporary temp;const auto file=temp.directory/"probe.s3physics";
        const auto good=encode(capture);require(good.size()==744,"Snapshot fixed length");write(file,good);
        const auto loaded=read_snapshot(file);
        require(loaded.body==capture.body && loaded.reactions==capture.reactions && loaded.simulation==capture.simulation && loaded.inertia==capture.inertia,"Big-endian input words round trip");
        require(compare(loaded.expected,replay(loaded,ops)).empty(),"Snapshot replay exact synthetic result");
        for(const auto length:{std::size_t(0),std::size_t(8),std::size_t(743)}) {
            write(file,{good.begin(),good.begin()+length});rejects([&]{read_snapshot(file);},"Truncated snapshot rejected");
        }
        for(const auto offset:{std::size_t(0),std::size_t(8),std::size_t(12),std::size_t(16),std::size_t(20)}) {
            auto bad=good;bad[offset]=0xFF;write(file,bad);rejects([&]{read_snapshot(file);},"Invalid snapshot header rejected");
        }
        auto trailing=good;trailing.push_back(0);write(file,trailing);rejects([&]{read_snapshot(file);},"Trailing snapshot bytes rejected");
        auto external=capture;external.origin=Origin::external_unverified;write(file,encode(external));
        rejects([&]{read_snapshot(file);},"External evidence without image identity rejected");
        external.image_sha256[0]=0x74;write(file,encode(external));
        require(read_snapshot(file).origin==Origin::external_unverified,"External stays unverified, never promoted by parser");
        auto sleep_snapshot=capture;sleep_snapshot.kernel=Kernel::sleep_tail;
        write(file,encode(sleep_snapshot));rejects([&]{read_snapshot(file);},"Sleep-tail unused vector outputs must be zero");
        sleep_snapshot.expected.prefix={};sleep_snapshot.angular_squared=0x11223344;sleep_snapshot.linear_squared=0x55667788;
        write(file,encode(sleep_snapshot));const auto sleep_loaded=read_snapshot(file);
        require(sleep_loaded.angular_squared==0x11223344 && sleep_loaded.linear_squared==0x55667788,"Cap-selected squares are big-endian raw words");
        Snapshot tail_capture;tail_capture.kernel=Kernel::sleep_tail;tail_capture.body[31]=bits(.5f);
        tail_capture.body[39]=bits(.5f);tail_capture.body[43]=4;tail_capture.inertia[5]=bits(2.f);
        tail_capture.simulation[42]=10;tail_capture.simulation[43]=bits(.5f);
        tail_capture.angular_squared=bits(.125f);tail_capture.linear_squared=bits(.125f);
        tail_capture.expected.body=tail_capture.body;tail_capture.expected.body[39]=bits(.25f);tail_capture.expected.body[43]=5;
        write(file,encode(tail_capture));const auto tail_loaded=read_snapshot(file);
        require(compare(tail_loaded.expected,replay(tail_loaded,ops)).empty(),"Sleep-tail snapshot replays independent synthetic expected words");
        if(argc==3) {
            if(std::filesystem::exists(argv[2]))throw std::runtime_error("Refusing to overwrite existing synthetic fixture");
            write(argv[2],good);
            std::cout<<"Wrote SYNTHETIC fixture (not Xbox capture): "<<argv[2]<<'\n';
        }
        std::cout<<"PASS "<<checks<<" native-body probe checks (host numerical candidate, no Xbox parity claim)\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
