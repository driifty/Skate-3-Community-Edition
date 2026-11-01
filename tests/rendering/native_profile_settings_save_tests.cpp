// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/native_profile_settings_save.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>
using namespace skate3::assets;
namespace {
void w(std::vector<std::uint8_t>& b,std::uint32_t v){for(int s=24;s>=0;s-=8)b.push_back(static_cast<std::uint8_t>(v>>s));}
void tuple(std::vector<std::uint8_t>& b,std::span<const std::uint8_t> d){w(b,static_cast<std::uint32_t>(d.size()));b.insert(b.end(),d.begin(),d.end());}
void integer(std::vector<std::uint8_t>& b,std::uint32_t v){w(b,4);w(b,v);}
void byte(std::vector<std::uint8_t>& b,std::uint8_t v){const std::array<std::uint8_t,1>d{v};tuple(b,d);}
}
unsigned run_native_profile_settings_save_tests(){
    unsigned checks=0;const auto check=[&](bool ok){++checks;if(!ok)throw std::runtime_error("Native Settings fixture mismatch");};
    NativeProfileSettingsChunk e;e.reserved_header=0xc0dec0deu;e.float_words_80_88={0,0x80000000u,0x7fc12345u};
    e.opaque_word_90=0x0123456789abcdefull;e.float_word_98=0xff800000u;e.bool_bytes_9d_a3={0,1,2,0x7f,0x80,0xfe,0xff,3};
    e.opaque_word_a8=0xdeadbeefu;e.bool_byte_ac=0xa5;e.opaque_word_b0=0x80000001u;e.difficulty=2;
    e.opaque_word_b8=0xffffffffu;e.camera_height=1;e.bool_bytes_c0_c8={1,0,2,3,4,5,6,7,0x80,0xff,0xa5};
    // Independent fixture follows retail SaveSettings tuple order.
    std::vector<std::uint8_t> f;w(f,0xB769659Du);w(f,13);w(f,205);w(f,e.reserved_header);
    for(auto v:e.float_words_80_88)integer(f,v);
    w(f,8);w(f,0x01234567u);w(f,0x89abcdefu);integer(f,e.float_word_98);
    for(auto v:e.bool_bytes_9d_a3)byte(f,v);
    integer(f,e.opaque_word_a8);byte(f,e.bool_byte_ac);integer(f,e.opaque_word_b0);
    integer(f,static_cast<std::uint32_t>(e.difficulty));integer(f,e.opaque_word_b8);
    integer(f,static_cast<std::uint32_t>(e.camera_height));for(auto v:e.bool_bytes_c0_c8)byte(f,v);
    f.insert(f.end(),5,0);check(f.size()==205);f.insert(f.end(),19,0);check(f.size()==224);
    check(encode_native_profile_settings_chunk(e)==f);check(decode_native_profile_settings_chunk(f)==e);
    check(decode_native_profile_settings_chunk(std::span<const std::uint8_t>(f).first(205))==e);
    const auto rejects=[&](const std::vector<std::uint8_t>& b){try{(void)decode_native_profile_settings_chunk(b);}catch(const std::runtime_error&){return true;}return false;};
    auto bad=f;bad[0]^=1;check(rejects(bad));bad=f;bad[7]^=1;check(rejects(bad));bad=f;bad[11]^=1;check(rejects(bad));
    bad=f;bad.resize(204);check(rejects(bad));
    for(const auto at:std::array<std::size_t,30>{16,24,32,40,52,60,65,70,75,80,85,90,95,100,108,113,121,129,137,145,150,155,160,165,170,175,180,185,190,195}){
        bad=f;bad[at+3]^=1;check(rejects(bad));
    }
    bad=f;bad[200]=1;check(rejects(bad));bad=f;bad[204]=1;check(rejects(bad));return checks;
}
