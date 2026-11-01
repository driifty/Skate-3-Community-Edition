// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/native_profile_data_save.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

using namespace skate3::assets;

namespace {
void fixture_word(std::vector<std::uint8_t>& bytes,std::uint32_t value){
    for(int shift=24;shift>=0;shift-=8)bytes.push_back(static_cast<std::uint8_t>(value>>shift));
}
void fixture_tuple(std::vector<std::uint8_t>& bytes,std::span<const std::uint8_t> data){
    fixture_word(bytes,static_cast<std::uint32_t>(data.size()));
    bytes.insert(bytes.end(),data.begin(),data.end());
}
}

unsigned run_native_profile_data_save_tests(){
    unsigned checks=0;
    const auto check=[&](bool ok){++checks;if(!ok)throw std::runtime_error("Native ProfileData fixture mismatch");};

    NativeProfileDataChunk expected;
    expected.reserved_header=0xc0dec0deu;
    for(std::size_t i=0;i<expected.profile_name.size();++i){
        expected.profile_name[i]=static_cast<std::uint8_t>(0x80u+i);
        expected.opaque_48[i]=static_cast<std::uint8_t>(0xffu-i);
    }
    expected.opaque_words_68_74={0x00010203u,0x89abcdefu,0x80000000u,0xffffffffu};
    expected.opaque_bytes_78={0x00,0x7f,0x80,0xff,0x01,0x23,0x45,0x67};

    // Independent wire fixture: literal tag/version/length and separate tuple writer.
    std::vector<std::uint8_t> fixture;
    fixture_word(fixture,0x900625f7u);fixture_word(fixture,5);fixture_word(fixture,137);
    fixture_word(fixture,expected.reserved_header);
    fixture_tuple(fixture,expected.profile_name);fixture_tuple(fixture,expected.opaque_48);
    for(const auto value:expected.opaque_words_68_74){
        fixture_word(fixture,4);fixture_word(fixture,value);
    }
    fixture_tuple(fixture,expected.opaque_bytes_78);
    fixture.insert(fixture.end(),5,0);
    check(fixture.size()==137);
    fixture.insert(fixture.end(),19,0); // Header-inclusive stored length plus three alignment bytes.
    check(fixture.size()==156);

    check(encode_native_profile_data_chunk(expected)==fixture);
    check(decode_native_profile_data_chunk(fixture)==expected);
    check(decode_native_profile_data_chunk(std::span<const std::uint8_t>(fixture).first(137))==expected);

    const auto rejects=[&](const std::vector<std::uint8_t>& bytes){
        try{(void)decode_native_profile_data_chunk(bytes);}catch(const std::runtime_error&){return true;}
        return false;
    };
    auto bad=fixture;bad[0]^=1;check(rejects(bad)); // Wrong tag.
    bad=fixture;bad[7]^=1;check(rejects(bad)); // Unsupported version.
    bad=fixture;bad[11]^=1;check(rejects(bad)); // Wrong stored size.
    bad=fixture;bad.resize(136);check(rejects(bad)); // Truncated stored component.

    for(const auto offset:std::array<std::size_t,7>{16,52,88,96,104,112,120}){
        bad=fixture;bad[offset+3]^=1;check(rejects(bad)); // Wrong fixed tuple width.
    }
    bad=fixture;bad[132]=1;check(rejects(bad)); // Terminator body.
    bad=fixture;bad[136]=1;check(rejects(bad)); // Final terminator byte.
    return checks;
}
