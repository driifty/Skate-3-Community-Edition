// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/native_challenge_status_save.hpp"
#include <algorithm>
#include <stdexcept>
namespace skate3::assets {
namespace {
constexpr std::size_t stored_size=69717;
[[noreturn]] void malformed(){throw std::runtime_error("Native challenge status: invalid v3 chunk");}
std::uint32_t word(std::span<const std::uint8_t> b,std::size_t at){
    if(at>b.size()||b.size()-at<4)malformed();
    return (std::uint32_t(b[at])<<24)|(std::uint32_t(b[at+1])<<16)|(std::uint32_t(b[at+2])<<8)|b[at+3];
}
void put(std::vector<std::uint8_t>& b,std::uint32_t v){for(int shift=24;shift>=0;shift-=8)b.push_back(static_cast<std::uint8_t>(v>>shift));}
}
unsigned NativeChallengeStatusChunk::prior_status(std::uint64_t id) const {
    if(id)for(unsigned i=0;i<status_ids.size();++i)if(std::find(status_ids[i].begin(),status_ids[i].end(),id)!=status_ids[i].end())return i;
    return 2; // Serialized zero padding is discarded by native LoadData.
}
bool NativeChallengeStatusChunk::record_result(std::uint64_t id,unsigned tier,bool auxiliary){
    if(!id||tier>=2)throw std::invalid_argument("Native challenge status: invalid result identifier/tier");
    const auto previous=prior_status(id);
    const auto contains=[&](const auto& list){return std::find(list.begin(),list.end(),id)!=list.end();};
    const bool add_auxiliary=auxiliary&&!contains(auxiliary_ids);
    const bool add_status=previous==2||previous<tier;
    const auto room=[](const auto& list){return std::find(list.begin(),list.end(),0)!=list.end();};
    if((add_auxiliary&&!room(auxiliary_ids))||(add_status&&!room(status_ids[tier])))
        throw std::runtime_error("Native challenge status: fixed save capacity exhausted");
    const auto erase=[&](auto& list){auto at=std::find(list.begin(),list.end(),id);if(at==list.end())return false;std::move(at+1,list.end(),at);list.back()=0;return true;};
    const auto prepend=[&](auto& list){
        // Native linked-list insertion is before the current head. Compact the
        // serialized padding as native LoadData does before the next save.
        auto end=std::remove(list.begin(),list.end(),std::uint64_t(0));
        std::move_backward(list.begin(),end,end+1);list.front()=id;std::fill(end+1,list.end(),0);
    };
    if(add_auxiliary)prepend(auxiliary_ids);
    if(add_status){if(previous!=2)erase(status_ids[previous]);prepend(status_ids[tier]);}
    const bool removed=erase(initial_ids); // Both native result branches remove this ID.
    return add_auxiliary||add_status||removed;
}
NativeChallengeStatusChunk decode_native_challenge_status_chunk(std::span<const std::uint8_t> b){
    if(word(b,0)!=NativeChallengeStatusChunk::tag||word(b,4)!=3||word(b,8)!=stored_size||b.size()<stored_size)malformed();
    b=b.first(stored_size);std::size_t at=16;
    const auto tuple=[&](unsigned n){if(word(b,at)!=n)malformed();at+=4;if(n>b.size()-at)malformed();auto start=at;at+=n;return start;};
    const auto scalar=[&](){return word(b,tuple(4));};
    const auto id=[&](){auto start=tuple(8);return (std::uint64_t(word(b,start))<<32)|word(b,start+4);};
    const auto ids=[&](auto& values){if(scalar()!=values.size())malformed();for(auto& value:values)value=id();};
    NativeChallengeStatusChunk result;result.reserved_header=word(b,12);
    ids(result.initial_ids);if(scalar()!=2)malformed();for(auto& list:result.status_ids)ids(list);
    ids(result.auxiliary_ids);if(scalar()!=4||scalar()!=result.scores.size())malformed();
    for(auto& score:result.scores){score.challenge_id=id();score.value_bits=word(b,tuple(4));}
    ids(result.trailing_ids);
    if(b.size()-at!=5||word(b,at)||b[at+4])malformed();
    return result;
}
std::vector<std::uint8_t> encode_native_challenge_status_chunk(const NativeChallengeStatusChunk& c){
    std::vector<std::uint8_t> b;b.reserve(69736);put(b,c.tag);put(b,c.version);put(b,stored_size);put(b,c.reserved_header);
    const auto scalar=[&](std::uint32_t v){put(b,4);put(b,v);};
    const auto id=[&](std::uint64_t v){put(b,8);put(b,static_cast<std::uint32_t>(v>>32));put(b,static_cast<std::uint32_t>(v));};
    const auto ids=[&](const auto& values){scalar(static_cast<std::uint32_t>(values.size()));for(auto v:values)id(v);};
    ids(c.initial_ids);scalar(2);for(const auto& list:c.status_ids)ids(list);ids(c.auxiliary_ids);
    scalar(4);scalar(static_cast<std::uint32_t>(c.scores.size()));for(auto s:c.scores){id(s.challenge_id);scalar(s.value_bits);}
    ids(c.trailing_ids);b.insert(b.end(),5,0);
    if(b.size()!=stored_size)malformed();b.resize(16+((b.size()+3)&~std::size_t(3)),0);return b;
}
}
