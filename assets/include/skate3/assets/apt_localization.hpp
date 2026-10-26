#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
namespace skate3::assets {
// Retail EA Localizer category plus its UCS2 histogram table.
class AptLocalization {
public:
    static AptLocalization parse(std::span<const std::uint8_t> category,
                                 std::span<const std::uint8_t> histogram);
    std::optional<std::u16string> find(std::string_view key) const;
private:
    std::unordered_map<std::uint32_t,std::vector<std::uint8_t>> packed_;
    std::vector<std::uint16_t> histogram_;
};
}
