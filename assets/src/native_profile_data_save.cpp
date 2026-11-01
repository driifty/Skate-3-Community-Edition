// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/native_profile_data_save.hpp"
#include <algorithm>
#include <cstddef>
#include <stdexcept>

namespace skate3::assets {
namespace {
constexpr std::size_t stored_size=137;
[[noreturn]] void malformed(){throw std::runtime_error("Native ProfileData: invalid v5 chunk");}
std::uint32_t word(std::span<const std::uint8_t> bytes,std::size_t at){
    if(at>bytes.size()||bytes.size()-at<4)malformed();
    return (std::uint32_t(bytes[at])<<24)|(std::uint32_t(bytes[at+1])<<16)|
           (std::uint32_t(bytes[at+2])<<8)|bytes[at+3];
}
void put(std::vector<std::uint8_t>& bytes,std::uint32_t value){
    for(int shift=24;shift>=0;shift-=8)bytes.push_back(static_cast<std::uint8_t>(value>>shift));
}
std::size_t tuple(std::span<const std::uint8_t> bytes,std::size_t& at,std::uint32_t width){
    if(word(bytes,at)!=width)malformed();
    at+=4;
    if(width>bytes.size()-at)malformed();
    const auto start=at;at+=width;return start;
}
void append_data(std::vector<std::uint8_t>& bytes,std::span<const std::uint8_t> data){
    put(bytes,static_cast<std::uint32_t>(data.size()));
    bytes.insert(bytes.end(),data.begin(),data.end());
}
void append_integer(std::vector<std::uint8_t>& bytes,std::uint32_t value){
    put(bytes,4);put(bytes,value);
}
}

NativeProfileDataChunk decode_native_profile_data_chunk(std::span<const std::uint8_t> bytes){
    if(bytes.size()<16||word(bytes,0)!=NativeProfileDataChunk::tag||
       word(bytes,4)!=NativeProfileDataChunk::version||word(bytes,8)!=stored_size||
       bytes.size()<stored_size)malformed();
    bytes=bytes.first(stored_size);
    NativeProfileDataChunk result;result.reserved_header=word(bytes,12);
    std::size_t at=16;
    const auto name=tuple(bytes,at,32);
    std::copy_n(bytes.begin()+static_cast<std::ptrdiff_t>(name),result.profile_name.size(),result.profile_name.begin());
    const auto opaque=tuple(bytes,at,32);
    std::copy_n(bytes.begin()+static_cast<std::ptrdiff_t>(opaque),result.opaque_48.size(),result.opaque_48.begin());
    for(auto& value:result.opaque_words_68_74)value=word(bytes,tuple(bytes,at,4));
    const auto trailing=tuple(bytes,at,8);
    std::copy_n(bytes.begin()+static_cast<std::ptrdiff_t>(trailing),result.opaque_bytes_78.size(),result.opaque_bytes_78.begin());
    if(bytes.size()-at!=5||word(bytes,at)!=0||bytes[at+4]!=0)malformed();
    return result;
}

std::vector<std::uint8_t> encode_native_profile_data_chunk(const NativeProfileDataChunk& chunk){
    std::vector<std::uint8_t> bytes;bytes.reserve(156);
    put(bytes,NativeProfileDataChunk::tag);put(bytes,NativeProfileDataChunk::version);
    put(bytes,0);put(bytes,chunk.reserved_header);
    append_data(bytes,chunk.profile_name);append_data(bytes,chunk.opaque_48);
    for(const auto value:chunk.opaque_words_68_74)append_integer(bytes,value);
    append_data(bytes,chunk.opaque_bytes_78);
    bytes.insert(bytes.end(),5,0);
    if(bytes.size()!=stored_size)malformed();
    for(unsigned i=0;i<4;++i)bytes[8+i]=static_cast<std::uint8_t>(stored_size>>(24-8*i));
    // Native chunk traversal advances past a 16-byte header and the stored
    // size rounded up to four bytes; the length field itself includes header.
    bytes.resize(16+((stored_size+3)&~std::size_t(3)),0);
    return bytes;
}
}
