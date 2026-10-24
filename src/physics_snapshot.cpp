#include "skate3/physics_probe.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>

namespace skate3::research {
Snapshot read_snapshot(const std::filesystem::path& path) {
    // 56-byte header + 116 input words + 56 expected output words.
    std::array<std::uint8_t,744> bytes{};
    std::ifstream file(path,std::ios::binary);
    if (!file || !file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Missing or truncated physics snapshot");
    if (file.peek()!=std::char_traits<char>::eof()) throw std::runtime_error("Trailing physics snapshot data");
    constexpr std::array<std::uint8_t,8> magic={'S','K','3','P','H','Y','0','1'};
    if (!std::equal(magic.begin(),magic.end(),bytes.begin())) throw std::runtime_error("Invalid physics snapshot magic");
    std::size_t at=8;
    const auto word=[&](bool little) {
        std::uint32_t value=0;
        for (unsigned i=0;i<4;++i) value |= std::uint32_t(bytes[at++]) << ((little?i:3-i)*8);
        return value;
    };
    if(word(true)!=1) throw std::runtime_error("Unsupported physics snapshot version");
    Snapshot result;
    result.kernel=static_cast<Kernel>(word(true));
    result.origin=static_cast<Origin>(word(true));
    if(word(true)!=0) throw std::runtime_error("Nonzero physics snapshot reserved field");
    if(result.kernel!=Kernel::displacement_prefix && result.kernel!=Kernel::sleep_tail)
        throw std::runtime_error("Unknown physics snapshot kernel");
    if(result.origin!=Origin::synthetic && result.origin!=Origin::external_unverified)
        throw std::runtime_error("Unknown physics snapshot origin");
    std::copy_n(bytes.begin()+at,32,result.image_sha256.begin()); at+=32;
    if(result.origin==Origin::external_unverified && std::all_of(result.image_sha256.begin(),result.image_sha256.end(),[](auto b){return b==0;}))
        throw std::runtime_error("External snapshots require an image SHA-256");
    const auto section=[&](auto& values) {for(auto& value:values) value=word(false);};
    section(result.body); section(result.reactions); section(result.simulation); section(result.inertia);
    result.angular_squared=word(false); result.linear_squared=word(false);
    section(result.expected.body);
    section(result.expected.prefix.linear_displacement);
    section(result.expected.prefix.angular_displacement);
    section(result.expected.prefix.orientation_displacement);
    if(result.kernel==Kernel::sleep_tail) {
        const auto zero=[](const auto& values) {return std::all_of(values.begin(),values.end(),[](auto value){return value==0;});};
        if(!zero(result.expected.prefix.linear_displacement) || !zero(result.expected.prefix.angular_displacement) || !zero(result.expected.prefix.orientation_displacement))
            throw std::runtime_error("Sleep-tail snapshot has nonzero unused vector outputs");
    }
    return result;
}
}
