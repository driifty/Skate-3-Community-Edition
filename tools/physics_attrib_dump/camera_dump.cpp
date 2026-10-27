// Research dump: every collection of one attribute class with inheritance resolved, fields in layout-offset order,
// RefSpec targets named. Usage: DB.big CLASS [COLLECTION|all] [names.txt]  (names.txt = extra candidate names to hash)
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string>
using namespace skate3::assets;
int main(int argc,char** argv){
  if(argc<3){std::puts("usage: DB.big CLASS [COLLECTION|all] [names.txt]");return 2;}
  auto db=load_attrib_database(argv[1]);
  if(argc>4){std::ifstream in(argv[4]);std::string l;while(std::getline(in,l)){while(!l.empty()&&(l.back()=='\r'||l.back()==' '))l.pop_back();if(!l.empty())db.names().add(l);}}
  const std::string cls=argv[2];const std::string which=argc>3?argv[3]:"all";
  const auto* c=db.find_class(attrib_hash64(cls));
  if(!c){std::puts("class not found");return 1;}
  for(const auto& col:db.collections()){
    if(col.class_key!=c->key)continue;
    const std::string n=db.name(col.key);
    if(which!="all"&&which!=n)continue;
    std::printf("== %s parent=%s\n",n.c_str(),col.parent?db.name(col.parent).c_str():"-");
    auto fields=db.resolve_all(col);
    std::sort(fields.begin(),fields.end(),[](const auto&a,const auto&b){return (a.value->def?a.value->def->offset:0)<(b.value->def?b.value->def->offset:0);});
    for(const auto& r:fields){
      const auto& v=*r.value;const auto off=v.def?v.def->offset:0;
      std::string t=db.name(v.type);
      if(t=="Attrib::RefSpec"){const auto rs=v.refspec();std::printf("  0x%03x %-22s ref %s/%s\n",off,db.name(v.field).c_str(),db.name(rs.class_key).c_str(),db.name(rs.key).c_str());}
      else if(v.is_text()){std::printf("  0x%03x %-22s text \"%s\"\n",off,db.name(v.field).c_str(),v.text().c_str());}
      else if(v.raw.size()>=4){std::printf("  0x%03x %-22s %-26s u32=%08x f=%g\n",off,db.name(v.field).c_str(),t.c_str(),v.as_u32(),v.as_float());}
      else if(!v.raw.empty()){std::printf("  0x%03x %-22s %-26s u8=%u\n",off,db.name(v.field).c_str(),t.c_str(),unsigned(v.raw[0]));}
    }
  }
}
