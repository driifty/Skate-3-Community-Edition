// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/profile_progression.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/profile_save.hpp"
#include <stdexcept>
#include "skate3/assets/native_challenge_status_save.hpp"
#include <algorithm>
#include <set>
#include <span>

namespace skate3::assets {
namespace {
std::uint64_t read_be(std::span<const std::uint8_t> bytes) {
    std::uint64_t value = 0;
    for (const auto byte : bytes) value = (value << 8) | byte;
    return value;
}

class Reader {
public:
    explicit Reader(const AttribDatabase& database) : db(database) {}

    ProfileProgression::Row row(const AttribCollection& collection) const {
        ProfileProgression::Row result;
        if (const auto* title = field(collection, attrib_hash64("Title"))) result.title = title->text();
        if (const auto* order = field(collection, 0x692F97FF95563BB4ull); order && order->raw.size() >= 2)
            result.order = static_cast<std::int16_t>(read_be(order->raw.first(2)));

        if (const auto* icon = ref(collection, 0x786255B8FF426A3Dull, attrib_hash64("fe_map_icons")))
            if (const auto* name = field(*icon, 0xFCFE787CCF2F775Eull)) result.icon = name->text();
        if (const auto* action = ref(collection, 0x51ADE02D62CB4254ull, attrib_hash64("progression_action"))) {
            if (const auto* trigger = field(*action, 0x40417FF1EFEFD7DBull);
                trigger && trigger->array && !trigger->array->items.empty()) {
                const auto first = trigger->array->items.front();
                if (first.size() >= 24 && read_be(first.first(4)) == 0)
                    result.target = read_be(first.subspan(16, 8));
            }
        }

        result.milestone = flag(collection, 0x60B0B3B5BE2768AAull);
        result.icons = {flag(collection, 0x5170A82CAB5EC30Eull), flag(collection, 0xF0657539821075EDull),
                        flag(collection, 0x98BEF8D8CA30738Dull)};
        if (const auto* unlock = field(collection, 0x34A3DFA6690CC33Dull); unlock && unlock->raw.size() >= 8) {
            const auto pointer = static_cast<std::uint32_t>(read_be(unlock->raw.subspan(4, 4)));
            if (pointer != 0)
                result.unlock = ProfileProgression::Unlock{static_cast<std::uint32_t>(read_be(unlock->raw.first(4))),
                                                          unlock->heap_string(pointer)};
        }

        const auto* groups = field(collection, 0x4ACBEE23F4D5A7B5ull);
        if (groups && groups->array) for (const auto group_ref : groups->array->items) {
            if (group_ref.size() < 8) continue;
            const auto* group = db.find_collection(attrib_hash64("progression_group"), read_be(group_ref.first(8)));
            if (!group) continue;
            const auto* challenges = field(*group, 0xEC1C213BBDBF1A68ull);
            if (challenges && challenges->array) for (const auto item : challenges->array->items) {
                if (item.size() < 8) continue;
                const auto id = read_be(item.first(8));
                result.challenges.push_back({id, killable(id)});
            }
        }
        return result;
    }

private:
    const AttribValue* field(const AttribCollection& collection, std::uint64_t hash) const {
        const auto value = db.resolve_field(collection, hash);
        return value ? value->value : nullptr;
    }
    bool flag(const AttribCollection& collection, std::uint64_t hash) const {
        const auto* value = field(collection, hash);
        return value && !value->raw.empty() && value->raw.front() != 0;
    }
    const AttribCollection* ref(const AttribCollection& collection, std::uint64_t hash, std::uint64_t type) const {
        const auto* value = field(collection, hash);
        if (!value || value->raw.size() < 8) return nullptr;
        return db.find_collection(type, read_be(value->raw.first(8)));
    }
    bool killable(std::uint64_t id) const {
        const auto* challenge = db.find_collection(0xA4F35B159D7432B5ull, id); // challenge_global_data
        if (!challenge) return false;
        const auto* type = field(*challenge, 0x02B828CCDB4785E4ull);
        if (type && type->as_u32() == 0x13) return true; // 827CDA70: Death Race
        const auto* objectives = field(*challenge, 0x3677267F3AECF0C8ull);
        return objectives && objectives->array && !objectives->array->items.empty();
    }
    const AttribDatabase& db;
};
}

ProfileProgression::Counts ProfileProgression::Row::counts(const NativeChallengeStatusChunk* status) const {
    Counts result;
    for (const auto& challenge : challenges) {
        ++result.total;
        if (challenge.killable) ++result.killable;
        if (!status) continue;
        const auto tier = status->prior_status(challenge.id);
        if (tier < 2) ++result.completed;
        if (tier == 1) ++result.killed;
    }
    return result;
}

ProfileProgression ProfileProgression::load(const std::filesystem::path& db_big) {
    auto db = load_attrib_database(db_big);
    const BigArchive big(db_big);
    // The summary rows live in skatercollections, while their class references
    // point into two separately loaded vaults in the same original BIG.
    for (const std::string bank : {"data/db/progressionbanks/main", "data/db/challengebanks/main"}) {
        const auto* vlt = big.find(bank + ".vlt");
        const auto* bin = big.find(bank + ".bin");
        if (!vlt || !bin) throw std::runtime_error("Career profile: missing retail vault " + bank);
        db.add_collections(big.read(*vlt), big.read(*bin));
    }
    ProfileProgression result;
    const Reader reader(db);
    const auto type = attrib_hash64("progression_summary_group");
    if (const auto* career = db.find_collection(type, attrib_hash64("allmilestones"))) result.overall_career = reader.row(*career);
    if (const auto* challenges = db.find_collection(type, attrib_hash64("allchallenges"))) result.overall_challenges = reader.row(*challenges);
    std::set<std::uint64_t> parents;
    for (const auto& collection : db.collections())
        if (collection.class_key == type) parents.insert(collection.parent);
    for (const auto& collection : db.collections()) {
        if (collection.class_key != type || parents.contains(collection.key)) continue;
        auto row = reader.row(collection);
        if (!row.title.empty()) result.rows.push_back(std::move(row));
    }
    std::stable_sort(result.rows.begin(), result.rows.end(), [](const auto& a, const auto& b) { return a.order < b.order; });

    // CompleteChallenge 827CDB10 / 827CDDD8 reads these inherited reward
    // blocks. The first two big-endian words are cash and board sales.
    constexpr std::array reward_fields{0x047ED7FFBB024AB8ull, 0x67699C4B88712759ull};
    for (const auto& challenge : db.collections()) {
        if (challenge.class_key != 0xA4F35B159D7432B5ull) continue;
        std::array<Payout, 2> payouts{};
        for (std::size_t i = 0; i < reward_fields.size(); ++i) {
            const auto field = db.resolve_field(challenge, reward_fields[i]);
            if (!field || field->value->raw.size() < 8) continue;
            const auto raw = field->value->raw;
            payouts[i] = {field->value->as_u32(), static_cast<std::uint32_t>(read_be(raw.subspan(4, 4)))};
        }
        if (payouts[0].cash || payouts[0].board_sales || payouts[1].cash || payouts[1].board_sales)
            result.payouts_.insert_or_assign(challenge.key, payouts);
    }
    return result;
}

bool ProfileProgression::record_offline_result(ProfileSave& save, std::uint64_t id, unsigned tier) const {
    auto status = save.challenge_status().value_or(NativeChallengeStatusChunk{});
    const auto previous = status.prior_status(id);
    if (!status.record_result(id, tier)) return false;

    Payout first, upgrade;
    if (const auto reward = payouts_.find(id); reward != payouts_.end()) {
        if (previous == 2) first = reward->second[0];
        if (tier == 1 && previous != 1) upgrade = reward->second[1];
    }
    const auto cash = first.cash + upgrade.cash;
    if (cash || first.board_sales || upgrade.board_sales) {
        const auto* leaf = save.leaf(save_tag::career_group, kSaveRewardDataTag);
        // Keep opaque or malformed leaves intact, even when a result is new.
        std::optional<SaveRewardData> rewards;
        if (!leaf) rewards.emplace();
        else if (leaf->version == 1) {
            try {
                auto decoded = decode_save_reward_data(*leaf);
                if (decoded.tuples == 6) rewards = std::move(decoded);
            } catch (const std::runtime_error&) {}
        }
        if (rewards) {
            rewards->board_sales_first_completion += first.board_sales;
            rewards->board_sales_tier1_upgrade += upgrade.board_sales;
            rewards->cash += cash;
            rewards->lifetime_cash += cash;
            encode_save_reward_data(*rewards, save.ensure_component(save_tag::career_group, kSaveRewardDataTag, 1));
            if (cash) save.statistics().set(Statistic::money_earned, static_cast<float>(rewards->cash)); // AwardCash 827CED48
        }
    }
    save.set_challenge_status(status);
    return true;
}
}
