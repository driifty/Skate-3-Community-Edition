#include "../../viewer/src/world_ambience_engine.hpp"
#include <cstdio>
#include <cstdlib>
#include <sstream>
using namespace skate3::viewer::audio;
void check(bool v){if(!v) throw std::runtime_error("ambience PCM regression");}
int main(int argc,char** argv) {
try {
    AmbiencePcm pcm;pcm.looped=true;pcm.loop_start=1;
    pcm.data={1000,2000,3000,4000,5000, 6000,7000,8000,9000,10000};
    AmbiencePcmVoice voice(std::move(pcm));
    std::array<float,kAmbienceSamples> out{};voice.render(out,1.f,1.f,25000.f,1.f);
    check(out[0]==1000.f/32768.f && out[1]==3000.f/32768.f && out[2]==2000.f/32768.f);
    check(out[3]==0.f && out[4]==4000.f/32768.f && out[5]==5000.f/32768.f);
    check(out[6]==6000.f/32768.f && out[12]==out[6]); // Intro once, tail loops.
    if(argc==5) {
        const auto root=std::filesystem::path(argv[1]);
        unsigned loaded=0;
        for(const auto& entry:std::filesystem::directory_iterator(root)) if(entry.path().extension()==".wav") {
            auto bed=AmbiencePcm::load(entry.path());
            if(entry.path().stem()=="19_reclaimed_b_fix") check(bed.loop_start==321);
            AmbiencePcmVoice v(std::move(bed));std::array<float,kAmbienceSamples> block{};
            v.render(block,1.f,.25f,25000.f,1.f);
            for(float x:block) check(std::isfinite(x));
            ++loaded;
        }
        check(loaded==24);
        WorldAmbienceEngine engine(argv[2],argv[3],argv[4],root,1.f);
        std::ifstream vectors(std::filesystem::path(argv[4])/"University.lookup.tsv");
        std::map<std::uint64_t,std::array<float,2>> points;
        float x,z;std::string key;
        while(vectors>>x>>z>>key) if(key!="-") points.try_emplace(std::stoull(key,nullptr,16),std::array<float,2>{x,z});
        check(points.size()==4);
        for(const auto& [zone,position]:points) {
            double energy=0;
            for(unsigned frame=0;frame<500;++frame) {
                engine.update("University",position[0],position[1],1.f/60.f);
                for(unsigned b=0;b<3;++b) {
                    std::array<float,kAmbienceSamples> block{};engine.render(block);
                    for(std::size_t i=0;i<block.size();++i) {check(std::isfinite(block[i]));if(i%6==3)check(block[i]==0.f);energy+=std::abs(block[i]);}
                }
            }
            check(engine.current_zone()==zone && engine.phase()==AmbiencePhase::steady && energy>0.);
            std::printf("zone=%016llX rendered energy=%g\n",static_cast<unsigned long long>(zone),energy);
        }
        std::printf("owned ambience WAVs=%u; four University zone transitions passed\n",loaded);
    }
    std::puts("ambience native channel routing/intro/loop checks passed");
    return 0;
} catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
