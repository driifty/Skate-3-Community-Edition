// SPDX-License-Identifier: GPL-3.0-only
// Independent native-reader audit of a named owned mission vault. Output is private.
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/big_archive.hpp"
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace skate3::assets;
static std::string hex64(std::uint64_t n) { const char* h="0123456789ABCDEF"; std::string s(16,'0'); for(int i=15;i>=0;--i){s[i]=h[n&15];n>>=4;}return s; }
static std::string bytes(std::span<const std::uint8_t> data) { const char* h="0123456789ABCDEF";std::string s;for(auto b:data){s+=h[b>>4];s+=h[b&15];}return s; }
int main(int argc,char** argv) { try {
 if(argc!=4)throw std::runtime_error("Usage: mission_audit DB.big data/db/VAULT OUTPUT.tsv");
 BigArchive big(argv[1]);
 auto read=[&](std::string p){auto* e=big.find(p);if(!e)throw std::runtime_error("Missing "+p);return big.read(*e);};
 auto sv=read("data/db/skaterschema.vlt"),sb=read("data/db/skaterschema.bin"),cv=read(std::string(argv[2])+".vlt"),cb=read(std::string(argv[2])+".bin");
 auto db=AttribDatabase::load(sv,sb,cv,cb);std::ofstream out(argv[3]);if(!out)throw std::runtime_error("Cannot write audit output");std::size_t fields=0;
 for(const auto& c:db.collections()) {
  out<<"R\t"<<hex64(c.class_key)<<'\t'<<hex64(c.key)<<'\t'<<hex64(c.parent)<<'\n';
  std::map<std::uint64_t,const AttribValue*> own;for(const auto& v:c.values)own[v.field]=&v;
  for(const auto& [key,v]:own) { out<<"F\t"<<hex64(c.class_key)<<'\t'<<hex64(c.key)<<'\t'<<hex64(key)<<'\t'<<hex64(v->type)<<'\t';
   if(v->array){out<<"A\t";bool first=true;for(auto item:v->array->items){if(!first)out<<',';first=false;out<<bytes(item);}}
   else out<<"S\t"<<bytes(v->raw);out<<'\n';++fields;
  }
 }
 if(!out)throw std::runtime_error("Audit write failed");std::cout<<db.collections().size()<<" collections; "<<fields<<" own fields\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
