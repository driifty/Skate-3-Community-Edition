// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/missions/career_progress_save.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace skate3::missions;
namespace {
void req(bool b,const char*m){if(!b)throw std::runtime_error(m);}
std::vector<std::uint8_t> read_bytes(const std::filesystem::path&p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};}
}
int main(){try{
auto root=std::filesystem::temp_directory_path()/("s3-career-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));auto path=root/"career.s3host",bad=root/"bad.s3host";
CareerProgression::Snapshot s;s.available={"m.a","m.b"};s.completed={"m.a"};s.actions={"a.unlock"};s.fired={"a.unlock"};
auto bytes=encode_career_progress_sidecar(s);req(bytes.size()>8&&bytes[0]=='S'&&bytes[1]=='3'&&bytes[2]=='C'&&bytes[3]=='P'&&bytes[7]==career_progress_sidecar_version,"header/version missing");
auto r=decode_career_progress_sidecar(bytes);
req(r.available==s.available&&r.completed==s.completed&&r.actions==s.actions&&r.fired==s.fired,"snapshot round-trip");
req(!load_career_progress_sidecar(path),"missing sidecar did not preserve clean startup defaults");save_career_progress_sidecar(path,s);auto loaded=load_career_progress_sidecar(path);
req(loaded&&loaded->available==s.available&&loaded->completed==s.completed&&loaded->actions==s.actions&&loaded->fired==s.fired,"file round-trip");
const auto valid_before=read_bytes(path);
auto corrupt=bytes;corrupt.back()^=0x80;bool threw=false;try{(void)decode_career_progress_sidecar(corrupt);}catch(...){threw=true;}req(threw,"bad CRC accepted");
auto version=bytes;version[7]=2;threw=false;try{(void)decode_career_progress_sidecar(version);}catch(...){threw=true;}req(threw,"unsupported version accepted");
auto trunc=bytes;trunc.resize(10);threw=false;try{(void)decode_career_progress_sidecar(trunc);}catch(...){threw=true;}req(threw,"truncation accepted");
{std::ofstream f(bad,std::ios::binary);f.write(reinterpret_cast<const char*>(trunc.data()),static_cast<std::streamsize>(trunc.size()));}
threw=false;try{(void)load_career_progress_sidecar(bad);}catch(...){threw=true;}req(threw,"malformed file load accepted");
req(read_bytes(bad)==trunc,"malformed load rewrote its input");
CareerProgression::Snapshot invalid=s;invalid.available.insert("");
threw=false;try{save_career_progress_sidecar(path,invalid);}catch(...){threw=true;}req(threw,"invalid snapshot save accepted");
req(read_bytes(path)==valid_before,"failed save replaced prior valid file");
req(load_career_progress_sidecar(path)->available==s.available,"prior valid save was not preserved");
save_career_progress_sidecar(path,{});req(load_career_progress_sidecar(path)->available.empty(),"atomic replacement failed");
std::error_code ec;std::filesystem::remove_all(root,ec);
std::cout<<"PASS: versioned four-set round-trip, missing default, malformed/truncated rejection, prior-file preservation, atomic replacement.\n";return 0;
}catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}