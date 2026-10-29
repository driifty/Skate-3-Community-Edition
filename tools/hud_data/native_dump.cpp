// SPDX-License-Identifier: GPL-3.0-only
// Native HUD asset audit and texture extraction, using the existing runtime readers.
#include "skate3/assets/apt.hpp"
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/rx2_ui_textures.hpp"
#include "skate3/render/png_writer.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <set>
#include <sstream>
using namespace skate3::assets;
namespace fs=std::filesystem;
static std::vector<std::uint8_t> read(const fs::path& p){std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("Cannot read "+p.string());return {(std::istreambuf_iterator<char>(f)),{}};}
static std::string q(std::string_view text){std::ostringstream o;o<<'"';for(unsigned char c:text){if(c=='"'||c=='\\')o<<'\\'<<c;else if(c<32)o<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<unsigned(c)<<std::dec;else o<<c;}o<<'"';return o.str();}
static std::string h(std::uint64_t n){std::ostringstream s;s<<std::hex<<std::setw(16)<<std::setfill('0')<<n;return s.str();}
int main(int argc,char** argv){try{
 if(argc!=3)throw std::runtime_error("Usage: hud_native_dump RAW_ROOT OUTPUT_ROOT");
 const fs::path raw=fs::absolute(argv[1]),output=fs::absolute(argv[2]);fs::create_directories(output);std::ofstream index(output/"native-assets.jsonl");if(!index)throw std::runtime_error("Cannot write native index");
 std::vector<fs::path> files;for(const auto& e:fs::recursive_directory_iterator(raw))if(e.is_regular_file())files.push_back(e.path());std::sort(files.begin(),files.end());
 unsigned count=0,errors=0,textures=0;
 for(auto path:files){auto ext=path.extension().string();std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return char(std::tolower(c));});if(ext!=".apt"&&ext!=".geo"&&ext!=".rx2"&&ext!=".bmpfont")continue;
  const auto rel=fs::relative(path,raw).generic_string();std::ostringstream o;o<<std::setprecision(9)<<"{\"file\":"<<q(rel)<<",\"kind\":"<<q(ext.substr(1));
  try{const auto bytes=read(path);
   if(ext==".apt"){
    auto cp=path;cp.replace_extension(".const");const auto a=parse_apt(bytes,read(cp),rel);std::size_t chars=0,frames=0,controls=0;std::set<std::uint32_t> actions;
    for(const auto& c:a.characters)if(c){++chars;frames+=c->frames.size();for(const auto& f:c->frames)for(const auto& x:f.controls){++controls;if(x.kind==AptControl::Kind::action||x.kind==AptControl::Kind::init_action)actions.insert(x.action_offset);for(const auto& event:x.placement.events)actions.insert(event.action_offset);}}
    o<<",\"width\":"<<a.width<<",\"height\":"<<a.height<<",\"frame_ms\":"<<a.milliseconds_per_frame<<",\"character_slots\":"<<a.characters.size()<<",\"characters\":"<<chars<<",\"frames\":"<<frames<<",\"controls\":"<<controls<<",\"constants\":"<<a.constants.size()<<",\"imports\":"<<a.imports.size()<<",\"exports\":"<<a.exports.size()<<",\"actions\":[";bool first=true;for(auto offset:actions){if(!first)o<<',';first=false;o<<offset;}o<<"],\"text_fields\":[";first=true;
    for(std::size_t id=0;id<a.characters.size();++id)if(a.characters[id]&&a.characters[id]->kind==AptCharacter::Kind::text){if(!first)o<<',';first=false;const auto& t=a.characters[id]->text;o<<"{\"character\":"<<id<<",\"font_id\":"<<t.font_id<<",\"height\":"<<t.height<<",\"alignment\":"<<t.alignment<<",\"colour\":"<<t.colour<<",\"bounds\":["<<t.bounds.left<<','<<t.bounds.top<<','<<t.bounds.right<<','<<t.bounds.bottom<<"],\"initial_text\":"<<q(t.initial_text)<<",\"variable\":"<<q(t.variable)<<'}';}o<<']';
   }else if(ext==".geo"){
    const auto geo=parse_apt_geo(bytes);o<<",\"shapes\":[";bool first=true;for(const auto& shape:geo.shapes){if(!first)o<<',';first=false;std::size_t vertices=0;for(const auto& e:shape.elements)vertices+=e.positions.size();o<<"{\"id\":"<<shape.id<<",\"units\":"<<shape.elements.size()<<",\"vertices\":"<<vertices<<'}';}o<<']';
   }else if(ext==".bmpfont"){
    const auto font=parse_apt_bitmap_font(bytes);o<<",\"glyphs\":"<<font.glyphs.size()<<",\"characters\":"<<font.character_map.size()<<",\"size\":"<<font.size<<",\"weight\":"<<font.weight<<",\"ascent\":"<<font.ascent<<",\"line_height\":"<<font.line_height;
   }else{
    const auto arena=parse_rx2(bytes,rel);std::vector<SkateTexture> decoded;std::string decode_error;
    try{decoded=decode_rx2_ui_textures(bytes,rel);}catch(const std::exception& e){decode_error=e.what();}
    o<<",\"textures\":[";for(std::size_t i=0;i<arena.textures.size();++i){if(i)o<<',';const auto& t=arena.textures[i];o<<"{\"index\":"<<i<<",\"name\":"<<q(t.name)<<",\"width\":"<<t.width<<",\"height\":"<<t.height<<",\"format\":"<<t.format<<",\"endian\":"<<t.endian<<",\"dimension\":"<<t.dimension<<",\"tiled\":"<<(t.tiled?"true":"false")<<",\"data_offset\":"<<t.data_offset<<",\"data_size\":"<<t.data_size<<",\"fetch\":[";for(unsigned k=0;k<6;++k){if(k)o<<',';o<<t.fetch[k];}o<<']';
     if(i<decoded.size()){const auto& texture=decoded[i];auto image=fs::path("textures")/fs::path(rel);image.replace_extension();image/=std::to_string(i)+".png";fs::create_directories((output/image).parent_path());skate3::render::write_png_rgba(output/image,texture.rgba,texture.width,texture.height);std::uint64_t fnv=14695981039346656037ull;for(auto b:texture.rgba){fnv^=b;fnv*=1099511628211ull;}o<<",\"png\":"<<q(image.generic_string())<<",\"rgba_fnv64\":"<<q(h(fnv));++textures;}o<<'}';}o<<']';if(!decode_error.empty())o<<",\"decode_warning\":"<<q(decode_error);
   }
   ++count;
  }catch(const std::exception& e){o<<",\"error\":"<<q(e.what());++errors;}
  o<<'}';index<<o.str()<<'\n';
 }
 std::cout<<"Native asset records="<<count<<" textures="<<textures<<" errors="<<errors<<'\n';return errors?1:0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
