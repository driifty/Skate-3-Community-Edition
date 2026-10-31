// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/native_unlock_save.hpp"
#include "skate3/assets/native_challenge_status_save.hpp"
#include <stdexcept>
#include <algorithm>
#include <fstream>
using namespace skate3::assets;
unsigned run_native_unlock_save_tests(){
    unsigned checks=0;
    const auto check=[&](bool ok){++checks;if(!ok)throw std::runtime_error("Native unlock save fixture mismatch");};
    // Independent wire oracle for the challenge component: fixed capacities,
    // explicit tuple widths and v3 markers. Unknown fields survive unchanged.
    std::vector<std::uint8_t> status{0xcf,0x5e,0xa7,0x54,0,0,0,3,0,1,0x10,0x55,0,0,0,0};
    const auto append=[&](std::uint32_t v){for(int shift=24;shift>=0;shift-=8)status.push_back(static_cast<std::uint8_t>(v>>shift));};
    const auto number=[&](std::uint32_t v){append(4);append(v);};
    const auto ids=[&](unsigned n,std::uint32_t first){number(n);for(unsigned i=0;i<n;++i){append(8);append(i?0:0x12345678);append(i?0:first);}};
    ids(512,1);number(2);ids(1024,2);ids(1024,3);ids(1024,4);
    number(4);number(1024);for(unsigned i=0;i<1024;++i){append(8);append(i?0:0x12345678);append(i?0:5);number(i?0:0x7fc01234);}
    ids(512,6);status.insert(status.end(),24,0);
    check(status.size()==69736);
    const auto history=decode_native_challenge_status_chunk(status);
    check(history.prior_status(0x1234567800000002ull)==0);
    check(history.prior_status(0x1234567800000003ull)==1);
    check(history.prior_status(0)==2&&history.prior_status(0x1234567800000004ull)==2);
    check(history.initial_ids[0]==0x1234567800000001ull&&history.trailing_ids[0]==0x1234567800000006ull);
    check(history.scores[0].value_bits==0x7fc01234u); // Opaque bits, no float canonicalization.
    check(encode_native_challenge_status_chunk(history)==status);
    auto result_history=history;
    check(result_history.record_result(0x1234567800000001ull,0));
    check(result_history.initial_ids[0]==0&&result_history.prior_status(0x1234567800000001ull)==0);
    check(result_history.record_result(0x1234567800000001ull,1,true));
    check(result_history.prior_status(0x1234567800000001ull)==1&&result_history.auxiliary_ids[0]==0x1234567800000001ull);
    check(!result_history.record_result(0x1234567800000001ull,0)); // Never downgrade.
    const auto completed_path=std::filesystem::temp_directory_path()/"skate3-native-challenge-regression.chunk";
    write_native_challenge_status_chunk(completed_path,result_history);
    check(read_native_challenge_status_chunk(completed_path)==result_history);
    write_native_challenge_status_chunk(completed_path,history);
    check(read_native_challenge_status_chunk(completed_path)==history);std::filesystem::remove(completed_path);
    auto saturated=history;saturated.status_ids[1].fill(77);const auto before_saturated=saturated;
    bool full=false;try{(void)saturated.record_result(0x1234567800000002ull,1,true);}catch(const std::runtime_error&){full=true;}
    check(full&&saturated==before_saturated); // No partial auxiliary insertion or lost old result.
    for(unsigned tier:{0u,2u}){bool invalid=false;try{(void)saturated.record_result(tier?1:0,tier);}catch(const std::invalid_argument&){invalid=true;}check(invalid);}
    for(auto offset:{std::size_t(7),std::size_t(19),std::size_t(23),status.size()-24}){
        auto bad=status;bad[offset]^=1;bool rejected=false;
        try{(void)decode_native_challenge_status_chunk(bad);}catch(const std::runtime_error&){rejected=true;}check(rejected);
    }
    bool truncated=false;try{(void)decode_native_challenge_status_chunk(std::span<const std::uint8_t>(status).first(69716));}catch(const std::runtime_error&){truncated=true;}check(truncated);
    // Independently assembled wire fixture: BE chunk header, length-prefixed
    // scalar tuples and500 native slots. Explicit bytes check byte order/width.
    std::vector<std::uint8_t> golden{0xdc,0x90,0xb8,0x28,0,0,0,1,0,0,0x29,0x21,0,0,0,0,
        0,0,0,4,0,0,0,1};
    for(unsigned i=0;i<500;++i){
        const std::uint8_t category=i==0?1:0;
        golden.insert(golden.end(),{0,0,0,4,0,0,0,category,0,0,0,4,0,0,0,0,0,0,0,1,1});
    }
    golden[36]=0x12;golden[37]=0x34;golden[38]=0x56;golden[39]=0x78;
    golden.insert(golden.end(),24,0); // terminator5 +alignment3 +next-header gap16.
    const auto decoded=decode_native_unlock_chunk(golden);
    check(decoded.active_count==1&&decoded.contains(1,0x12345678u));
    check(!decoded.contains(0,0)); // Inactive slots must never grant unlocks.
    check(encode_native_unlock_chunk(decoded)==golden);
    auto modified=decoded;
    check(!modified.unlock(1,0x12345678u));check(!modified.unlock(13,123));
    check(modified.unlock(1,native_unlock_name_hash("terry_kennedy"))&&modified.active_count==2&&modified.records[1].flag==1);
    const auto path=std::filesystem::temp_directory_path()/"skate3-native-unlocks-regression.chunk";
    write_native_unlock_chunk(path,modified);write_native_unlock_chunk(path,decoded);
    check(read_native_unlock_chunk(path).records==decoded.records);std::filesystem::remove(path);

    const std::array<std::uint8_t,9> crc_message{'1','2','3','4','5','6','7','8','9'};
    check(native_profile_crc(crc_message)==0x74527081u); // Independent original-table oracle.
    check(native_profile_crc(std::array<std::uint8_t,8>{})==0x38fb2284u);
    check(native_profile_crc(std::array<std::uint8_t,4>{})==0xffffffffu);
    std::array<std::uint8_t,16> sequence{};for(unsigned i=0;i<sequence.size();++i)sequence[i]=static_cast<std::uint8_t>(i);
    check(native_profile_crc(sequence)==0x5e7a65abu);
    // Native raw-profile framing fixture, not a complete retail career profile.
    // An opaque component byte outside the unlock area must survive all edits.
    std::vector<std::uint8_t> profile(0x280004,0);
    const auto word=[&](std::size_t at,std::uint32_t value){for(unsigned i=0;i<4;++i)profile.at(at+i)=static_cast<std::uint8_t>(value>>(24-8*i));};
    word(20,0x59f2d89b);word(28,static_cast<std::uint32_t>(16+golden.size()+status.size()));profile[32]=1;
    word(36,0x11223344);word(44,static_cast<std::uint32_t>(golden.size()+status.size()));profile[48]=1;
    std::copy(golden.begin(),golden.end(),profile.begin()+52);
    std::copy(status.begin(),status.end(),profile.begin()+52+golden.size());profile[0x17000]=0xa7;
    word(0,native_profile_crc(std::span<const std::uint8_t>(profile).subspan(4)));
    check(decode_native_profile_unlocks(profile).contains(1,0x12345678u));
    check(decode_native_profile_challenge_status(profile)==history);
    const auto replaced=replace_native_profile_unlocks(profile,modified);
    check(decode_native_profile_unlocks(replaced).contains(1,native_unlock_name_hash("terry_kennedy")));
    bool unchanged=true;for(std::size_t i=4;i<profile.size();++i)if((i<52||i>=52+10529)&&profile[i]!=replaced[i])unchanged=false;
    check(unchanged&&replaced[0x17000]==0xa7);
    check(decode_native_profile_challenge_status(replaced)==history);
    const auto result_profile=replace_native_profile_challenge_status(replaced,result_history);
    check(decode_native_profile_challenge_status(result_profile)==result_history);
    check(decode_native_profile_unlocks(result_profile).records==modified.records);
    bool preserved=true;const auto status_offset=52+golden.size();
    for(std::size_t i=4;i<replaced.size();++i)if((i<status_offset||i>=status_offset+69717)&&replaced[i]!=result_profile[i])preserved=false;
    check(preserved);
    const auto raw_path=std::filesystem::temp_directory_path()/"skate3-native-profile-regression.raw";
    {std::ofstream file(raw_path,std::ios::binary);file.write(reinterpret_cast<const char*>(profile.data()),static_cast<std::streamsize>(profile.size()));}
    write_native_unlock_chunk(raw_path,modified);check(read_native_unlock_chunk(raw_path).active_count==2);std::filesystem::remove(raw_path);
    {std::ofstream file(raw_path,std::ios::binary);file.write(reinterpret_cast<const char*>(replaced.data()),static_cast<std::streamsize>(replaced.size()));}
    write_native_challenge_status_chunk(raw_path,result_history);
    check(read_native_challenge_status_chunk(raw_path)==result_history&&read_native_unlock_chunk(raw_path).records==modified.records);
    {std::fstream file(raw_path,std::ios::binary|std::ios::in|std::ios::out);file.seekp(1000);file.put('x');}
    std::ifstream damaged_file(raw_path,std::ios::binary);const std::vector<char> damaged((std::istreambuf_iterator<char>(damaged_file)),{});damaged_file.close();
    bool overwrite_rejected=false;try{write_native_challenge_status_chunk(raw_path,history);}catch(const std::runtime_error&){overwrite_rejected=true;}
    std::ifstream after_file(raw_path,std::ios::binary);const std::vector<char> after_damage((std::istreambuf_iterator<char>(after_file)),{});after_file.close();
    check(overwrite_rejected&&damaged==after_damage);std::filesystem::remove(raw_path);
    auto corrupt=profile;corrupt[1000]^=1;bool crc_rejected=false;
    try{(void)decode_native_profile_unlocks(corrupt);}catch(const std::runtime_error&){crc_rejected=true;}check(crc_rejected);

    const auto rejects=[&](auto bad){bool rejected=false;try{(void)decode_native_unlock_chunk(bad);}catch(const std::runtime_error&){rejected=true;}check(rejected);};
    auto bad=golden;bad[7]=2;rejects(bad);
    bad=golden;bad[22]=2;bad[23]=0;rejects(bad); //512 active entries exceed500.
    bad=golden;bad[19]=8;rejects(bad); // Count tuple width must be4.
    bad=golden;bad.resize(100);rejects(bad);
    bad=golden;bad[10528]=1;rejects(bad);
#if defined(SKATE3_PRIVATE_NATIVE_UNLOCK_REFERENCE)
    const std::filesystem::path reference=SKATE3_PRIVATE_NATIVE_UNLOCK_REFERENCE;
    if(std::filesystem::is_regular_file(reference)){
        std::ifstream file(reference,std::ios::binary|std::ios::ate);const auto size=file.tellg();
        std::vector<std::uint8_t> original(static_cast<std::size_t>(size));file.seekg(0);
        file.read(reinterpret_cast<char*>(original.data()),static_cast<std::streamsize>(original.size()));
        check(encode_native_unlock_chunk(decode_native_unlock_chunk(original))==original);
    }
#endif
    return checks;
}
