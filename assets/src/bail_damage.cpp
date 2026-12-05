// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/bail_damage.hpp"
#include "skate3/assets/game_data.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

namespace skate3::assets {
namespace {
std::uint32_t word(std::span<const std::uint8_t> raw, std::size_t offset) {
    return (std::uint32_t(raw[offset]) << 24) | (std::uint32_t(raw[offset + 1]) << 16) |
           (std::uint32_t(raw[offset + 2]) << 8) | raw[offset + 3];
}
}

BailDamage BailDamage::load(const std::filesystem::path& db_big, BailDamageConstants constants) {
    const auto db = load_attrib_database(db_big);
    const auto* row = db.find_collection("scoring_wipeouts", "default"); // 82DA28B8
    if (!row) throw std::runtime_error("Missing scoring_wipeouts/default");
    const auto bones = db.resolve_field(*row, 0x1F9B5EA147CBEEE9ull);
    const auto scale = db.resolve_field(*row, 0xB7514DE7EBDE9D01ull);
    constexpr unsigned stride = 0x54;
    if (!bones || bones->value->raw.size() != kBailBoneCount * stride || !scale || scale->value->raw.size() != 4)
        throw std::runtime_error("Invalid retail wipeout damage settings");

    BailDamage result;
    result.constants_ = constants;
    result.vault_damage_scale_ = scale->value->as_float(); // layout +0xBFC
    for (unsigned i = 0; i < kBailBoneCount; ++i) {
        const auto raw = bones->value->raw.subspan(i * stride, stride);
        auto& settings = result.settings_[i];
        if (word(raw, 0) != i) throw std::runtime_error("Unexpected retail HoM bone order");
        for (unsigned j = 0; j < settings.connected.size(); ++j) {
            const auto index = std::bit_cast<std::int32_t>(word(raw, 4 + j * 8));
            const float weight = std::bit_cast<float>(word(raw, 8 + j * 8));
            if (index < -1 || index >= static_cast<int>(kBailBoneCount) || !std::isfinite(weight) || weight < 0.f || weight > 1.f)
                throw std::runtime_error("Invalid retail HoM bone connection");
            settings.connected[j] = {index, weight};
        }
        for (unsigned j = 0; j < settings.damage.size(); ++j)
            settings.damage[j] = {word(raw, 0x24 + j * 8), std::bit_cast<float>(word(raw, 0x28 + j * 8))};
    }
    return result;
}

void BailDamage::reset() {
    running_.fill(0.f);
    peak_.fill(0.f);
}

void BailDamage::damage(unsigned index, unsigned source, float amount) {
    running_[index] += amount;
    peak_[index] = std::max(peak_[index], running_[index]);
    // DamageBone 82DAE6F0 accumulates into each connected bone in table
    // order. Skip the bone that sent this damage and reject weak branches.
    for (const auto& link : settings_[index].connected) {
        if (link.index < 0 || static_cast<unsigned>(link.index) == source) continue;
        const float propagated = link.scale * amount;
        if (propagated > constants_.minimum)
            damage(static_cast<unsigned>(link.index), index, propagated);
    }
}

void BailDamage::tick(const std::array<BailContactForce, 24>& contacts) {
    // UpdateBones 82DAE9A8 maps ordinary entries to physical parts 1..23,
    // and FACE/GROIN to the specific-point channels of parts 1 and 23.
    for (unsigned i = 0; i < kBailBoneCount; ++i) {
        const float force = i < 23 ? contacts[i + 1].normal : contacts[i == 23 ? 1 : 23].specific;
        const float amount = (force * constants_.force_multiplier) * (host_damage_scale_ ? *host_damage_scale_ : vault_damage_scale_); // (==== Realistic Mod ====)
        if (std::isfinite(amount) && amount > constants_.minimum) damage(i, i, amount);
    }
    for (float& value : running_) value *= constants_.decay; // 82DAF324
}

BailDamageResult BailDamage::result() const {
    BailDamageResult out{};
    out.levels.fill(BailDamageLevel::none);
    for (unsigned i = 0; i < kBailBoneCount; ++i) {
        const auto& levels = settings_[i].damage;
        for (std::size_t j = levels.size(); j-- > 0;) {
            if (!(levels[j].threshold > 0.f && peak_[i] > levels[j].threshold)) continue;
            out.levels[i] = static_cast<BailDamageLevel>(j);
            out.score += levels[j].points;
            break;
        }
    }
    return out;
}

}
