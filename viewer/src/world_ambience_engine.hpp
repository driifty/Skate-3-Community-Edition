#pragma once
#include "ambience_pcm.hpp"
#include "skate3/io/long_path.hpp"
#include "world_ambience_assets.hpp"
#include "world_ambience_state.hpp"
#include "mixmap_runtime.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
namespace skate3::viewer::audio {
// Bed path only. Optional authored AEMS transition layer/shared buses are still open.
class WorldAmbienceEngine {
    skate3::assets::AttribDatabase db_;
    std::filesystem::path region_root_, decoded_;
    std::string map_;
    AudioRegions regions_;
    std::unordered_map<std::uint64_t,WorldAmbienceZone> zones_;
    WorldAmbienceState state_;
    MixMapRuntime mixmap_;
    std::unique_ptr<AmbiencePcmVoice> voice_;
    float base_gain_,user_gain_{1.f};
    static MixMapRuntime load_mixmap(const std::filesystem::path& path) {
        skate3::io::ifstream f(path,std::ios::binary);
        if(!f) throw std::runtime_error("Missing ambience MixMap");
        std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(f)),{});
        return MixMapRuntime::from_bytes(bytes);
    }
public:
    WorldAmbienceEngine(const std::filesystem::path& db,const std::filesystem::path& mixmap,
                        std::filesystem::path regions,std::filesystem::path decoded,float gain)
        :db_(skate3::assets::load_attrib_database(db)),region_root_(std::move(regions)),
         decoded_(std::move(decoded)),mixmap_(load_mixmap(mixmap)),base_gain_(std::clamp(std::isfinite(gain)?gain:0.f,0.f,1.f)) {
        for(std::size_t i=1;i<=4;++i) mixmap_.set_input(mixmap_keys::master,i,32767);
        for(const auto id:{1u,2u,5u}) mixmap_.set_input(mixmap_keys::obj(0,1,0),id,32767);
        mixmap_.set_input(mixmap_keys::obj(0,5,0),5,32767);
    }
    void update(const std::string& map,float x,float z,float dt) {
        if(map!=map_) {
            auto regions=AudioRegions::load(region_root_/(map+".s3argn"));
            auto zones=load_world_ambience_zones(db_,regions);
            voice_.reset();state_={};regions_=std::move(regions);zones_=std::move(zones);map_=map;
        }
        const auto desired=regions_.key(x,z).value_or(0);
        const auto old=zones_.find(state_.current);
        const float fade_in=old==zones_.end()?1.f:old->second.fade_in;
        const float fade_out=old==zones_.end()?1.f:old->second.fade_out;
        const auto change=state_.process(desired,dt,fade_in,fade_out,false);
        if(change.stop_bed) voice_.reset();
        const auto zone=zones_.find(state_.current);
        if(change.start_bed && zone!=zones_.end())
            voice_=std::make_unique<AmbiencePcmVoice>(AmbiencePcm::load(decoded_/(zone->second.stem+".wav")));
        mixmap_.set_input(mixmap_keys::ambience,0,state_.input(
            zone==zones_.end()?1.f:zone->second.fade_in,zone==zones_.end()?1.f:zone->second.fade_out));
        mixmap_.tick(dt);
    }
    void render(std::array<float,kAmbienceSamples>& out) {
        const auto zone=zones_.find(state_.current);
        if(!voice_ || zone==zones_.end()) return;
        constexpr auto key=mixmap_keys::ambience;
        const float gain=static_cast<float>(mixmap_.level(key,0))*(1.f/32767.f)*zone->second.volume;
        voice_->render(out,static_cast<float>(mixmap_.pitch_4096(key,2))*(1.f/4096.f),
                       gain,static_cast<float>(mixmap_.filter_hz(key,3)),base_gain_*user_gain_);
    }
    void set_user_gain(float gain) { user_gain_ = std::clamp(std::isfinite(gain) ? gain : 0.f, 0.f, 1.f); }
    std::uint64_t current_zone() const {return state_.current;}
    AmbiencePhase phase() const {return state_.phase;}
};
}
