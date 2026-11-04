// Recover omitted static-world vertex frames from owned RX2 data into an ignored sidecar.
#include "skate3/assets/skate_map.hpp"
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/world_frames.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
using namespace skate3::assets;
using Key=std::array<long long,7>;
struct Frame{std::array<float,3> n,b;float hand;};
static std::uint32_t be32(std::span<const std::uint8_t> b,std::size_t p){return std::uint32_t(b[p])<<24|std::uint32_t(b[p+1])<<16|std::uint32_t(b[p+2])<<8|b[p+3];}
static int si16(std::span<const std::uint8_t> b,std::size_t p){return static_cast<std::int16_t>(std::uint16_t(b[p])<<8|b[p+1]);}
static float half(std::span<const std::uint8_t> b,std::size_t p){unsigned h=std::uint16_t(b[p])<<8|b[p+1];unsigned e=(h>>10)&31,f=h&1023;float v=e?std::ldexp(1.f+float(f)/1024,int(e)-15):std::ldexp(float(f),-24);return h&32768?-v:v;}
static Key key(const float* p,const float* uv,const float* lm){return {std::llround(p[0]*1000),std::llround(p[1]*1000),std::llround(p[2]*1000),std::llround(uv[0]*10000),std::llround(uv[1]*10000),std::llround(std::abs(lm[0])*10000),std::llround(std::abs(lm[1])*10000)};}
static void put(std::ostream& out,std::uint32_t v){for(unsigned i=0;i<4;++i)out.put(static_cast<char>(v>>(8*i)));}
int main(int argc,char** argv){try{
 // Base worlds: OWNED_DATA/content/worldDIST_<map name>.big. DLC worlds: --archive names the DLC .big and
 // --stream its world stream directory (data/content/world/stream/<Stream>, or just <Stream>).
 std::vector<std::string> args;std::string archive,stream;
 for(int i=1;i<argc;++i){const std::string a=argv[i];
  if(a=="--archive"&&i+1<argc)archive=argv[++i];else if(a=="--stream"&&i+1<argc)stream=argv[++i];else args.push_back(a);}
 if(archive.empty()!=stream.empty()||args.size()!=(archive.empty()?3u:2u))
  throw std::runtime_error("Usage: skate3_world_frames OWNED_DATA MAP.skate private/University.s3frames\n"
                           "       skate3_world_frames --archive DLC.big --stream DIST_AGPark MAP.skate private/AGPark.s3frames");
 const std::string map_path=args[args.size()-2];
 const std::filesystem::path output=args.back();bool priv=false;for(const auto& p:output)if(p=="private")priv=true;
 if(!priv||std::filesystem::exists(output))throw std::runtime_error("New output must be under private/");
 SkateLoadOptions options;options.decode_textures=false;auto map=load_skate_map(map_path,options);
 // The viewer reads private/<map name>.s3frames (viewer/src/retail_world.cpp).
 if(output.stem().string()!=map.name)std::cerr<<"warning: map name is "<<map.name<<"; the viewer will look for private/"<<map.name<<".s3frames\n";
 std::map<std::uint64_t,std::map<unsigned,unsigned>> targets;
 for(unsigned i=0;i<map.materials.size();++i){const auto& m=map.materials[i];if(!m.retail)continue;
 if(!m.retail->shader.starts_with("environmentsimple.")&&m.retail->shader!="water.flowing")continue;
 if(m.name.size()<20||m.name.substr(0,2)!="0x")continue;
 targets[std::stoull(m.name.substr(2,16),nullptr,16)][static_cast<unsigned>(std::stoul(m.name.substr(19)))]=i+1;
 }
 std::map<unsigned,std::vector<unsigned>> vertex_ids;for(unsigned i=0;i<map.geometry.vertices.size();++i)vertex_ids[map.geometry.vertices[i].material].push_back(i);
 struct Patch{unsigned id;Frame frame;};std::vector<Patch> patches;std::size_t matched_meshes=0,unmatched=0,ambiguous=0,found_sources=0,target_count=0;
 for(const auto& [asset,meshes]:targets)target_count+=meshes.size();
 std::unique_ptr<WorldArchive> world_ptr=archive.empty()?std::make_unique<WorldArchive>(args[0],map.name):std::make_unique<WorldArchive>(WorldStreamLocation{archive,stream});
 WorldArchive& world=*world_ptr;
 if(!archive.empty()){std::cout<<"WORLD_FRAMES source="<<world.big_path().string()<<" stream="<<world.stream_directory()<<" cells="<<world.cells("Pres").size()<<'\n';
  std::string bare=world.district();for(const char* p:{"DIST_","Dist_"})if(bare.starts_with(p)){bare=bare.substr(5);break;}
  if(bare!=map.name)std::cerr<<"warning: stream "<<world.district()<<" does not name map "<<map.name<<"\n";}
 world.for_each_asset("Pres",4,[&](const StreamAsset& source){auto target=targets.find(source.asset_id);if(target==targets.end())return;
  const auto arena=parse_rx2(source.data);const auto data=std::span<const std::uint8_t>(source.data);
  found_sources+=target->second.size();
  for(const auto& [mi,material]:target->second){if(mi>=arena.meshes.size())throw std::runtime_error("Source mesh index mismatch");const auto& mesh=arena.meshes[mi];
   const auto& decl=arena.declarations.at(mesh.declaration_index);const XenosVertexElement *pos=nullptr,*uv=nullptr,*lm=nullptr,*tan=nullptr;
   for(const auto& e:decl.elements){if(e.usage==0&&e.gpu_format()==57)pos=&e;if(e.usage==5&&e.usage_index==0&&(e.gpu_format()==31||e.gpu_format()==32))uv=&e;if(e.usage==5&&e.gpu_format()==26)lm=&e;if(e.usage==6&&e.gpu_format()==16)tan=&e;}
   if(!pos||!uv||!lm||!tan){std::cout<<"unsupported material="<<material<<" declaration="<<decl.key()<<'\n';continue;}
   std::map<Key,Frame> frames;std::set<Key> conflicts;const auto stride=decl.stride();
   for(unsigned j=0;j<mesh.vertices.size_bytes/stride;++j){const auto at=static_cast<std::size_t>(mesh.vertices.data_offset)+std::size_t(j)*stride;
    float pp[3],uuv[2],llm[2];for(unsigned c=0;c<3;++c)pp[c]=std::bit_cast<float>(be32(data,at+pos->offset+c*4));
    uuv[0]=half(data,at+uv->offset);uuv[1]=1-half(data,at+uv->offset+2);
    llm[0]=std::abs(float(si16(data,at+lm->offset))/32767.f);llm[1]=1-std::abs(float(si16(data,at+lm->offset+2))/32767.f);
    Frame f;f.n[0]=float(si16(data,at+lm->offset+4))/32767.f;f.n[1]=float(si16(data,at+lm->offset+6))/32767.f;
    f.n[2]=std::sqrt(std::max(0.f,1-f.n[0]*f.n[0]-f.n[1]*f.n[1]))*(si16(data,at+lm->offset+2)>0?1.f:-1.f);f.hand=si16(data,at+lm->offset)>0?1.f:-1.f;
    const auto bits=be32(data,at+tan->offset);auto sign=[](unsigned v,unsigned count){return int(v&((1u<<count)-1))-(int((v>>(count-1))&1u)<<count);};
    const std::array<float,3> t{float(sign(bits,11))/1023.f,float(sign(bits>>11,11))/1023.f,float(sign(bits>>22,10))/511.f};
    f.b={(f.n[1]*t[2]-f.n[2]*t[1])*f.hand,(f.n[2]*t[0]-f.n[0]*t[2])*f.hand,(f.n[0]*t[1]-f.n[1]*t[0])*f.hand};
    const auto k=key(pp,uuv,llm);auto [it,inserted]=frames.emplace(k,f);if(!inserted&&(it->second.n!=f.n||it->second.b!=f.b||it->second.hand!=f.hand))conflicts.insert(k);
   }
   for(auto id:vertex_ids[material]){const auto& v=map.geometry.vertices[id];const auto k=key(v.position,v.uv,v.lightmap_uv);if(conflicts.contains(k)){++ambiguous;continue;}auto it=frames.find(k);if(it==frames.end()){++unmatched;continue;}patches.push_back({id,it->second});}
   ++matched_meshes;
  }
 });
 if(!archive.empty())std::cout<<"WORLD_FRAMES target_materials="<<target_count<<" with_source_mesh="<<found_sources<<'\n';
 if(found_sources!=target_count)std::cerr<<"warning: "<<target_count-found_sources<<" target materials have no source model asset in the stream\n";
 std::ofstream out(output,std::ios::binary);out.write("S3FRAME2",8);put(out,static_cast<std::uint32_t>(map.geometry.vertices.size()));put(out,static_cast<std::uint32_t>(patches.size()));const auto fingerprint=world_frame_fingerprint(map);put(out,static_cast<std::uint32_t>(fingerprint));put(out,static_cast<std::uint32_t>(fingerprint>>32));
 for(const auto& p:patches){put(out,p.id);for(float x:p.frame.n)put(out,std::bit_cast<std::uint32_t>(x));for(float x:p.frame.b)out.put(static_cast<char>(static_cast<std::int8_t>(std::lround(std::clamp(x,-1.f,1.f)*127.f))));out.put(static_cast<char>(p.frame.hand>0?127:-127));}
 if(!out)throw std::runtime_error("Output write failed");std::cout<<"WORLD_FRAMES patched="<<patches.size()<<" source_meshes="<<matched_meshes<<" unmatched="<<unmatched<<" ambiguous="<<ambiguous<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}

