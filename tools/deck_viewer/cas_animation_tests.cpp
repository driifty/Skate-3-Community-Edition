#include "cas_animation.hpp"
#include <iostream>
#include <limits>

using skate3::viewer::host::CasAnimation;
void require(bool yes, const char* why) { if(!yes)throw std::runtime_error(why); }
int main(int argc,char** argv) {
    const auto path=std::filesystem::temp_directory_path()/"skate3-cas-animation-test.clip";
    try {
        auto write=[&](float fps,std::uint32_t frame_count=3) {
            std::ofstream out(path,std::ios::binary|std::ios::trunc);
            auto put=[&](auto v){out.write(reinterpret_cast<const char*>(&v),sizeof v);};
            out.write("CASC",4);put(std::uint32_t(2));put(std::uint32_t(1));put(frame_count);put(fps);
            put(std::int32_t(-1));put(std::uint16_t(4));out.write("HAND",4);
            auto sqt=[&](float x,float sign=1.f) {for(float v:{x,0.f,0.f,0.f,0.f,0.f,sign,1.f,1.f,1.f})put(v);};
            sqt(1.f);sqt(0.f);sqt(10.f,-1.f);sqt(0.f);
        };
        write(1.f);
        const auto clip=CasAnimation::read(path);
        require(clip.names[0]=="HAND"&&clip.parents[0]==-1,"Lost hierarchy");
        require(std::abs(clip.evaluate(1.5)[0].translation[0]-6.f)<1e-5f,"Endpoint interpolation");
        require(std::abs(clip.evaluate(2.)[0].translation[0]-1.f)<1e-5f,"Loop endpoint");
        require(std::abs(clip.evaluate(2.5)[0].translation[0]-6.f)<1e-5f,"Extra held endpoint frame");
        require(std::abs(std::abs(clip.evaluate(.5)[0].rotation[3])-1.f)<1e-5f,"Quaternion hemisphere");
        auto rejects=[&]{try{(void)CasAnimation::read(path);return false;}catch(const std::runtime_error&){return true;}};
        write(std::numeric_limits<float>::quiet_NaN());require(rejects(),"Accepted NaN fps");
        write(1.f,0xffffffffu);require(rejects(),"Accepted unbounded counts");
        write(1.f);std::filesystem::resize_file(path,45);require(rejects(),"Accepted truncated samples");
        std::filesystem::remove(path);
        if(argc>1){
            const auto retail=CasAnimation::read(argv[1]);
            require(retail.bones==66&&retail.frames==501&&retail.fps==30.f,"Unexpected retail CAS dimensions");
            require(retail.parents.size()==66&&retail.names[49]=="RIGHTHANDTHUMB1","Retail finger mapping");
            for(std::size_t b=0;b<retail.bones;++b){
                const auto& first=retail.samples[b];const auto& last=retail.samples[(retail.frames-1)*retail.bones+b];
                for(unsigned k=0;k<3;++k)require(std::abs(first.translation[k]-last.translation[k])<1e-5f,"Nonclosing retail translation");
                float dot=0;for(unsigned k=0;k<4;++k)dot+=first.rotation[k]*last.rotation[k];
                require(std::abs(dot)>0.9999f,"Nonclosing retail rotation");
            }
        }
        std::cout<<"CAS playback, hierarchy, endpoint and malformed-cache checks PASS\n";return 0;
    }catch(const std::exception& e){std::filesystem::remove(path);std::cerr<<e.what()<<'\n';return 1;}
}
