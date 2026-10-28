#include "retail_world.hpp"
#include "skate3/viewer/scene_sun.hpp"
#include "skate3/assets/skater_model.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/world_frames.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>

namespace skate3::viewer {
namespace {
std::uint32_t program_id(std::string_view name){std::uint32_t h=2166136261u;for(unsigned char c:name)h=(h^c)*16777619u;return h;}
float be_float(std::span<const std::uint8_t> s,std::size_t i){
    if(i+4>s.size())throw std::runtime_error("world: short attribute");
    return std::bit_cast<float>(std::uint32_t(s[i])<<24|std::uint32_t(s[i+1])<<16|std::uint32_t(s[i+2])<<8|s[i+3]);
}
const assets::AttribValue& field(const assets::AttribDatabase& db,const assets::AttribCollection& c,std::string_view key){
    const auto f=db.resolve_field(c,key);if(!f||!f->value)throw std::runtime_error("world: missing attribute "+std::string(key));return *f->value;
}
}
// Volume addressing ported from Skate2 render_postfx_math::cube_texel_index.
assets::SkateTexture load_retail_colour_lut(const std::filesystem::path& big,std::string_view location,bool allow_shipped_candidate){
    const auto db=assets::load_attrib_database(big/"db.big");
    const auto* loc=db.find_collection("render_locations",location);if(!loc)throw std::runtime_error("grade: missing location");
    const auto ref=field(db,*loc,"colour_cube").refspec();const auto* cube=db.find_collection(ref.class_key,ref.key);
    if(!cube)throw std::runtime_error("grade: unresolved colour cube");const auto raw_name=db.resolve_field(*cube,0xBE88128A30BE926Eull);
    if(!raw_name||!raw_name->value)throw std::runtime_error("grade: missing cube filename");const auto name=raw_name->value->text();
    std::vector<std::uint8_t> bytes;
    for(const char* archive:{"miscboot.big","miscload.big","scene.big"}){assets::BigArchive a(big/archive);if(const auto* e=a.find("data/colourcubes/"+name)){bytes=a.read(*e);break;}}
    std::string selected=name;
    if(bytes.empty()&&allow_shipped_candidate){
        // The database retains a legacy financial cube that is not shipped here.
        // Expose the unique shipped S3 cube as an explicit candidate, not native selection proof.
        assets::BigArchive boot(big/"miscboot.big");std::vector<const assets::BigEntry*> candidates;
        for(const auto& e:boot.entries())if(e.path.starts_with("data/colourcubes/")&&e.path.ends_with(".rgb"))candidates.push_back(&e);
        if(candidates.size()==1){bytes=boot.read(*candidates[0]);selected=candidates[0]->path;std::cout<<"COLOUR_CUBE_CANDIDATE requested="<<name<<" absent; unique shipped="<<selected<<" [selection INFERRED]\n";}
    }
    if(bytes.size()!=32*32*32*3)throw std::runtime_error("grade: missing/unsupported original colour cube "+name);
    assets::SkateTexture out;out.name=selected;out.width=1024;out.height=32;out.rgba.resize(1024*32*4);
    std::vector<bool> seen(32*32*32);
    for(std::uint32_t z=0;z<32;++z)for(std::uint32_t y=0;y<32;++y)for(std::uint32_t x=0;x<32;++x){
        const auto micro=((x&7)+((4*y)&24))*4,macro=(y>>4)+2*(z>>2),bank=((y>>3)+(z>>2))&1;
        const auto offset=2*(2*((x>>5)+macro)*256+(micro&~15u))+(micro&15)+(z&3)*256+((16*y)&16);
        const auto swizzle=((2*((x>>3)+2*bank))&6)+bank;
        const auto index=(256*((8*swizzle)&8)+256*((offset>>6)&7)+32*(swizzle&~1u)+8*(offset&~511u)+(offset&63))/4;
        if(index>=seen.size()||seen[index])throw std::runtime_error("grade: invalid tiled volume permutation");seen[index]=true;
        auto* dest=out.rgba.data()+4*(y*1024+z*32+x);for(unsigned c=0;c<3;++c)dest[c]=bytes[index*3+c];dest[3]=255;
    }
    std::cout<<"RETAIL_COLOUR_LUT "<<selected<<" [original tiled RGB; flattening bridge]\n";return out;
}
RetailWorldLighting load_retail_world_materials(assets::SkateMap& map,const std::filesystem::path& big,std::string_view location){
    const auto frames=std::filesystem::path("private")/(map.name+".s3frames");
    if(std::filesystem::is_regular_file(frames))std::cout<<"NATIVE_WORLD_FRAMES vertices="<<assets::load_world_frames(map,frames)<<" [source RX2 frames; quantized B bridge]\n";
    const auto db=assets::load_attrib_database(big/"db.big");
    const auto* env=db.find_collection("material_envattributes","default");
    const auto* loc=db.find_collection("render_locations",location);
    if(!env||!loc)throw std::runtime_error("world: missing environment/location collection");
    RetailWorldLighting lighting;
    // Private data extracted from the verified TU3 mapped image; no guessed PCA coefficients.
    std::ifstream water_file("private/retail-water.s3water",std::ios::binary);
    if(water_file){
        std::array<char,8> magic{};water_file.read(magic.data(),8);
        if(std::string_view(magic.data(),8)!="S3WATER1")throw std::runtime_error("water: invalid table header");
        std::array<std::uint8_t,3240> data{};water_file.read(reinterpret_cast<char*>(data.data()),data.size());
        if(!water_file||water_file.peek()!=std::char_traits<char>::eof())throw std::runtime_error("water: invalid table length");
        for(unsigned frame=0;frame<30;++frame){
            for(unsigned c=0;c<3;++c)lighting.water_frames[frame][0][c]=be_float(data,frame*12+c*4)*(1.f/255.f);
            for(unsigned row=0;row<6;++row)for(unsigned c=0;c<4;++c)
                lighting.water_frames[frame][row+1][c]=be_float(data,360+frame*96+row*16+c*4)*(1.f/255.f);
            lighting.water_frames[frame][0][3]=1;
        }lighting.has_water=true;std::cout<<"NATIVE_WATER TU3 PCA tables:30 frames; reference scheduling [INFERRED]\n";
    }
    const auto* rendering=db.find_collection("rendering","default");if(!rendering)throw std::runtime_error("tree light: missing rendering/default");
    const auto raw=[&](std::uint64_t key){const auto f=db.resolve_field(*rendering,key);if(!f||!f->value)throw std::runtime_error("tree light: missing source field");return f->value->raw;};
    for(unsigned i=0;i<4;++i){lighting.direction[i]=be_float(raw(0xD900AEF7EA4D75A2ull),i*4);lighting.response[i]=be_float(raw(0x222CBA2D46EA6839ull),i*4);}
    lighting.minimum=be_float(raw(0x0279CCE002B46BC4ull),0);lighting.backlit=be_float(raw(0x9CDB53D164E5DA30ull),0);
    const auto globals=field(db,*env,"g_envattributes").vector4_array();
    const auto sky_path=std::filesystem::path("private/retail-sky")/(map.name+".s3skater");
    if(std::filesystem::is_regular_file(sky_path)){
        const auto sky=assets::load_skater_model(sky_path);
        const auto vertex_base=static_cast<std::uint32_t>(map.geometry.vertices.size());
        const auto material_id=static_cast<std::uint32_t>(map.materials.size()+1);
        const auto texture_base=static_cast<std::uint32_t>(map.textures.size());
        assets::SkateMaterial m;m.name="__retail_sky";auto& r=m.retail.emplace();r.shader="sky.default";r.family=40;
        r.bindings={{"diffuse",texture_base+1,0,false,false},{"specular",texture_base+2,0,true,true}};
        const auto a=db.resolve_field(*loc,0x2E9AAECD1C29F81Full);
        if(!a||!a->value)throw std::runtime_error("sky: missing authored anchor");
        r.parameters.push_back({"skyAnchor",{std::to_string(a->value->as_float())}});
        map.materials.push_back(std::move(m));map.textures.insert(map.textures.end(),sky.textures.begin(),sky.textures.end());
        for(auto v:sky.vertices){v.material=material_id;map.geometry.vertices.push_back(v);}
        for(auto i:sky.indices)map.geometry.indices.push_back(vertex_base+i);
        std::cout<<"RETAIL_SKY vertices="<<sky.vertices.size()<<" triangles="<<sky.indices.size()/3<<'\n';
    }
    if(globals.size()<3)throw std::runtime_error("world: short g_envattributes");
    const auto& s=field(db,*loc,"sun_position").raw;
    std::array<float,4> sun{be_float(s,0),be_float(s,4),be_float(s,8),0};
    if(viewer::scene_sun_yaw_degrees!=0.f){const float yaw=viewer::scene_sun_yaw_degrees*3.14159265358979f/180.f,c=std::cos(yaw),si=std::sin(yaw);const float x=sun[0],z=sun[2];sun[0]=x*c+z*si;sun[2]=-x*si+z*c;} // see scene_sun.hpp
    const auto len=std::sqrt(sun[0]*sun[0]+sun[1]*sun[1]+sun[2]*sun[2]);
    if(!(len>0))throw std::runtime_error("world: invalid authored sun");for(unsigned i=0;i<3;++i)sun[i]/=len;
    const std::set<std::string> supported{"defaultenvironment_defaultPS","baseenvironment_defaultPS",
      "decalenvironment_defaultPS","decalenvironment_tileable_defaultPS","decalenvironment_simple_defaultPS",
      "decalenvironment_simple_tileable_defaultPS","alphatestdefaultenvironment_defaultPS","baseenvironmentreflective_defaultPS","baseenvironmentreflective_simple_defaultPS","sky_defaultPS","tree_defaultPS","treeanimate_defaultPS","water_defaultPS","flowingwater_defaultPS","environmentdiffuse_defaultPS"};
    std::map<std::string,std::optional<assets::AttribMaterial>> resolved;
    const auto bank_id=static_cast<std::uint32_t>(map.textures.size()+1);
    constexpr std::uint32_t width=256,words_per_material=64;
    const auto total=map.materials.size()*words_per_material;
    assets::SkateTexture bank;bank.name="__native_world_inputs";bank.width=width;
    bank.height=static_cast<std::uint32_t>((total+width-1)/width);bank.rgba.resize(std::size_t(width)*bank.height*4);
    auto word=[&](std::size_t row,unsigned index,std::uint32_t value){
        auto* p=bank.rgba.data()+(row*words_per_material+index)*4;
        for(unsigned j=0;j<4;++j)p[j]=static_cast<std::uint8_t>(value>>(8*j));
    };
    auto number=[&](std::size_t row,unsigned index,float value){if(!std::isfinite(value))throw std::runtime_error("world: nonfinite input");word(row,index,std::bit_cast<std::uint32_t>(value));};
    auto four=[&](std::size_t row,unsigned index,const auto& values){for(unsigned i=0;i<4;++i)number(row,index+i,values[i]);};
    std::vector<std::size_t> selected;
    constexpr const char* roles[]{"diffuse","lightmap","normal","specular","decal","detail","macrooverlay","noise","normal2"};
    for(std::size_t i=0;i<map.materials.size();++i){
        auto& m=map.materials[i];if(!m.retail)continue;const auto& r=*m.retail;
        if(!resolved.contains(r.shader))resolved[r.shader]=assets::resolve_material(db,r.shader);
        const auto& material=resolved.at(r.shader);if(!material||!material->effect)continue;
        const auto program=*material->effect+"_defaultPS";if(!supported.contains(program))continue;
        if(material->m_params.empty()||(material->m_params.size()!=1&&program!="sky_defaultPS"&&program!="treeanimate_defaultPS"&&program!="water_defaultPS"&&program!="flowingwater_defaultPS"))throw std::runtime_error("world: unsupported m_params count for "+r.shader);
        const bool simple=program=="alphatestdefaultenvironment_defaultPS"||program=="environmentdiffuse_defaultPS";
        const bool water=program=="water_defaultPS"||program=="flowingwater_defaultPS";
        if(program=="water_defaultPS"&&!lighting.has_water)continue;
        const bool sky=program=="sky_defaultPS";const bool tree=program=="tree_defaultPS"||program=="treeanimate_defaultPS";
        bool complete=true;for(unsigned k=0;k<(sky?0u:(tree||simple)?2u:4u);++k)if(!r.binding(roles[k])||!r.binding(roles[k])->texture)complete=false;
        if(program=="treeanimate_defaultPS"&&(!r.binding("noise")||!r.binding("noise")->texture))complete=false;
        if(water||program.find("reflective")!=std::string::npos){
            const auto* b=r.binding("environment");
            if(!b||!b->texture||b->texture>map.textures.size())complete=false;
            else {const auto& t=map.textures[b->texture-1];if(!t.width||t.height!=6*t.width)complete=false;}
        }
        if(!complete)continue; // explicit unsupported input set; retains the diagnostic path
        if(water&&material->m_params.size()!=4)throw std::runtime_error("world: water needs four original parameter rows");
        if(program=="water_defaultPS"&&(!r.binding("normal2")||!r.binding("normal2")->texture))continue;
        if(water)for(unsigned row=1;row<4;++row)four(i,44+row*4,material->m_params[row]);
        four(i,0,material->m_params[0]);four(i,4,globals[2]);four(i,8,sun);
        // Fog is disabled explicitly until the original world frame producer is wired.
        four(i,12,std::array<float,4>{0,0,1,0});four(i,16,std::array<float,4>{0,0,0,0});
        for(unsigned k=0;k<9;++k){const auto* b=r.binding(roles[k]);word(i,32+k,b?b->texture:0);}
        for(const auto [name,index]:{std::pair{"macroOverlayUVScale",20u},{"detailNormalUVScale",21u},{"macroOverlayOpacity",22u}}){
            const auto* p=r.parameter(name);if(p&&!p->values.empty())number(i,index,std::stof(p->values.front()));
            else if((index==21&&r.binding("detail"))||(index!=21&&r.binding("macrooverlay")))complete=false;
        }
        number(i,23,r.parameter("embeddedDecal")?1.f:0.f);
        if(sky){number(i,20,std::stof(r.parameter("skyAnchor")->values.front()));}
        if(!complete)continue;
        word(i,25,(simple||program=="water_defaultPS")?1u:0u);
        word(i,24,program_id(program));word(i,31,0x53335732u);selected.push_back(i);
    }
    if(selected.empty())throw std::runtime_error("world: no supported original pixel programs");
    map.textures.push_back(std::move(bank));for(auto i:selected)map.materials[i].native_world_params=bank_id;
    std::cout<<"NATIVE_WORLD materials="<<selected.size()<<" input_bank="<<bank_id<<" exposure="<<globals[2][0]<<" [authored inputs; runtime exposure/probes unverified]\n";
    return lighting;
}
}
