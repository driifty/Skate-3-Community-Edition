// Research dump: a class schema plus one collection's resolved values (default
// "default") from the retail db.big. Usage: DB.big [class] [collection]
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include <cstdio>
#include <cstring>
using namespace skate3::assets;
int main(int argc,char** argv){
  auto db=load_attrib_database(argv[1]);
  const char* cls=argc>2?argv[2]:"physics";
  const auto* c=db.find_class(attrib_hash64(cls));
  if(!c){std::puts("class not found");return 1;}
  std::printf("class %s key=%016llx static_size=%u layout=%u fields=%zu\n",cls,(unsigned long long)c->key,c->static_size,c->layout,c->fields.size());
  const char* name=argc>3?argv[3]:"default";
  const auto* col=db.find_collection(cls,name);
  std::printf("collection %s: %s\n",name,col?"found":"not found");
  for(const auto& f:c->fields){
    std::string val="-";
    if(col){auto r=db.resolve_field(*col,f.key); if(r&&r->value){const auto& v=*r->value;
      if(v.raw.size()>=4){char b[96];std::snprintf(b,sizeof b,"u32=%08x f32=%g",v.as_u32(),v.as_float());val=b;}
      else if(!v.raw.empty()){char b[32];std::snprintf(b,sizeof b,"u8=%02x",unsigned(v.raw[0]));val=b;}}}
    std::printf("  off=0x%03x size=%3u arr=%d layout=%d %-40s type=%s  %s\n",f.offset,f.size,f.is_array(),f.in_layout(),db.name(f.key).c_str(),db.name(f.type).c_str(),val.c_str());
  }
}
