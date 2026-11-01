// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/native_profile_settings_save.hpp"
#include <bit>
#include <cstddef>
#include <stdexcept>
namespace skate3::assets {
namespace {
constexpr std::size_t stored_size=205;
[[noreturn]] void malformed(){throw std::runtime_error("Native Settings: invalid v13 chunk");}
std::uint32_t word(std::span<const std::uint8_t> b,std::size_t at){
    if(at>b.size()||b.size()-at<4)malformed();
    return (std::uint32_t(b[at])<<24)|(std::uint32_t(b[at+1])<<16)|(std::uint32_t(b[at+2])<<8)|b[at+3];
}
void put(std::vector<std::uint8_t>& b,std::uint32_t v){for(int s=24;s>=0;s-=8)b.push_back(static_cast<std::uint8_t>(v>>s));}
std::size_t tuple(std::span<const std::uint8_t> b,std::size_t& at,std::uint32_t width){
    if(word(b,at)!=width)malformed();
    at+=4;if(width>b.size()-at)malformed();const auto start=at;at+=width;return start;
}
void append_data(std::vector<std::uint8_t>& b,std::span<const std::uint8_t> d){
    put(b,static_cast<std::uint32_t>(d.size()));b.insert(b.end(),d.begin(),d.end());
}
void append_integer(std::vector<std::uint8_t>& b,std::uint32_t v){put(b,4);put(b,v);}
void append_u64(std::vector<std::uint8_t>& b,std::uint64_t v){put(b,8);put(b,static_cast<std::uint32_t>(v>>32));put(b,static_cast<std::uint32_t>(v));}
std::uint64_t read_u64(std::span<const std::uint8_t> b,std::size_t at){return (std::uint64_t(word(b,at))<<32)|word(b,at+4);}
void append_byte(std::vector<std::uint8_t>& b,std::uint8_t v){const std::array<std::uint8_t,1> d{v};append_data(b,d);}
}
NativeProfileSettingsChunk decode_native_profile_settings_chunk(std::span<const std::uint8_t> b){
    if(b.size()<16||word(b,0)!=NativeProfileSettingsChunk::tag||word(b,4)!=NativeProfileSettingsChunk::version||word(b,8)!=stored_size||b.size()<stored_size)malformed();
    b=b.first(stored_size);NativeProfileSettingsChunk r;r.reserved_header=word(b,12);std::size_t at=16;
    for(auto& v:r.float_words_80_88)v=word(b,tuple(b,at,4));
    r.opaque_word_90=read_u64(b,tuple(b,at,8));r.float_word_98=word(b,tuple(b,at,4));
    for(auto& v:r.bool_bytes_9d_a3)v=b[tuple(b,at,1)];
    r.opaque_word_a8=word(b,tuple(b,at,4));r.bool_byte_ac=b[tuple(b,at,1)];
    r.opaque_word_b0=word(b,tuple(b,at,4));r.difficulty=std::bit_cast<std::int32_t>(word(b,tuple(b,at,4)));
    r.opaque_word_b8=word(b,tuple(b,at,4));r.camera_height=std::bit_cast<std::int32_t>(word(b,tuple(b,at,4)));
    for(auto& v:r.bool_bytes_c0_c8)v=b[tuple(b,at,1)];
    if(b.size()-at!=5||word(b,at)!=0||b[at+4]!=0)malformed();return r;
}
std::vector<std::uint8_t> encode_native_profile_settings_chunk(const NativeProfileSettingsChunk& c){
    std::vector<std::uint8_t> b;b.reserve(224);
    put(b,NativeProfileSettingsChunk::tag);put(b,NativeProfileSettingsChunk::version);put(b,0);put(b,c.reserved_header);
    for(auto v:c.float_words_80_88)append_integer(b,v);
    append_u64(b,c.opaque_word_90);append_integer(b,c.float_word_98);
    for(auto v:c.bool_bytes_9d_a3)append_byte(b,v);
    append_integer(b,c.opaque_word_a8);append_byte(b,c.bool_byte_ac);append_integer(b,c.opaque_word_b0);
    append_integer(b,std::bit_cast<std::uint32_t>(c.difficulty));append_integer(b,c.opaque_word_b8);
    append_integer(b,std::bit_cast<std::uint32_t>(c.camera_height));
    for(auto v:c.bool_bytes_c0_c8)append_byte(b,v);
    b.insert(b.end(),5,0);if(b.size()!=stored_size)malformed();
    for(unsigned i=0;i<4;++i)b[8+i]=static_cast<std::uint8_t>(stored_size>>(24-8*i));
    // Native traversal advances past a 16-byte header and aligned stored size.
    b.resize(16+((stored_size+3)&~std::size_t(3)),0);return b;
}
}
