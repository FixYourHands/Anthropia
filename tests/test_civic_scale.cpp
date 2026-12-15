#include <doctest/doctest.h>

#include "engine_test_support.hpp"
#include "storage_test_access.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/rng_stream.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/membership_index.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/social/social_graph.hpp"
#include "sim_core/sim_engine.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <vector>

// Batch B8: civic container scale (audit P1-10, P2-F).

namespace {

using Access = sim::StorageTestAccess;

/// Score weights of one elect_leader version (Band or Settlement).
struct LeaderWeights {
    float respect{0.0f};
    float ambition{0.0f};
    float boldness{0.0f};
    sim::TraitId third_trait{sim::TraitId::Sociability};
    float third{0.0f};
    float incumbency{0.0f};
};

constexpr LeaderWeights BAND_WEIGHTS{0.55f, 0.25f, 0.15f, sim::TraitId::Sociability, 0.10f, 0.12f};
constexpr LeaderWeights SETTLEMENT_WEIGHTS{0.50f, 0.20f, 0.10f, sim::TraitId::Patience, 0.15f,
                                           0.15f};

/// The pre-B8 O(n^2) election: one average_respect_from call per candidate.
[[nodiscard]] sim::PersonId reference_leader(std::span<const sim::PersonId> members,
                                             sim::PersonId incumbent,
                                             const sim::PersonStorage& people,
                                             const sim::SocialGraph& social,
                                             const LeaderWeights& w) {
    const auto col_amb{people.trait_column(sim::TraitId::Ambition)};
    const auto col_bold{people.trait_column(sim::TraitId::Boldness)};
    const auto col_third{people.trait_column(w.third_trait)};
    sim::PersonId best{};
    float best_score{-1e9f};
    for (const sim::PersonId pid : members) {
        const auto idx{people.dense_index(pid)};
        if (!idx.has_value()) {
            continue;
        }
        const float respect{social.average_respect_from(pid, members)};
        const float age_bonus{people.ages()[*idx] >= sim::SocialGraph::MIN_ADULT_AGE_YEARS
                                  ? 0.35f
                                  : -0.50f};
        const float incumbency{pid == incumbent ? w.incumbency : 0.0f};
        const float score{(respect * w.respect) + (col_amb[*idx] * w.ambition) +
                          (col_bold[*idx] * w.boldness) + (col_third[*idx] * w.third) +
                          age_bonus + incumbency};
        if (score > best_score) {
            best_score = score;
            best = pid;
        }
    }
    return best;
}

[[nodiscard]] std::uint32_t pick(std::mt19937_64& rng, std::uint32_t bound) {
    return static_cast<std::uint32_t>(rng() % bound);
}

[[nodiscard]] float signed_unit(std::mt19937_64& rng) {
    return static_cast<float>(static_cast<std::int32_t>(pick(rng, 2001u)) - 1000) / 1000.0f;
}

/// Seeded random population and social graph, with the same members in one Band and one
/// Settlement. Some members are removed (shifting positions), some die without leaving.
struct ElectionFixture {
    sim::PersonStorage people{};
    sim::SocialGraph social{};
    sim::BandStorage bands{};
    sim::SettlementStorage settlements{};
    sim::BandId band{};
    sim::SettlementId settlement{};

    explicit ElectionFixture(std::uint64_t seed) {
        std::mt19937_64 rng{seed};
        sim::RngStream spawn_rng{seed};
        const auto key{Access::key()};
        // Every fifth fixture has identical people and no links, so the tie-break decides.
        const bool all_tied{seed % 5u == 0u};
        const std::uint32_t members{2u + pick(rng, 48u)};
        const std::uint32_t outsiders{all_tied ? 0u : pick(rng, 10u)};

        std::vector<sim::PersonId> pool{};
        for (std::uint32_t i{0u}; i < members + outsiders; ++i) {
            sim::PersonSpawnDesc desc{};
            desc.position = sim::TileCoord{static_cast<std::int32_t>(i % 32u), 3};
            desc.cognitive_type =
                all_tied ? sim::CognitiveType::ENTJ
                         : static_cast<sim::CognitiveType>(pick(rng, 16u));
            desc.age_years = all_tied ? 30.0f : 10.0f + static_cast<float>(pick(rng, 50u));
            desc.trait_jitter = all_tied ? 0.0f : 0.15f;
            const sim::PersonId pid{people.spawn(desc, spawn_rng)};
            social.ensure_person(pid);
            pool.push_back(pid);
        }
        if (!all_tied) {
            for (const sim::PersonId from : pool) {
                const std::uint32_t links{pick(rng, 14u)};
                for (std::uint32_t l{0u}; l < links; ++l) {
                    const auto pool_size{static_cast<std::uint32_t>(pool.size())};
                    const sim::PersonId to{pool[pick(rng, pool_size)]};
                    social.adjust_link(from, to, 0.0f, 0.0f, 0.0f, signed_unit(rng), 0u);
                }
            }
        }

        band = bands.create_band(0u, {0, 0}, 0u, 0u);
        settlement = settlements.create_settlement(0u, {0, 0}, 0u, 0u);
        for (std::uint32_t i{0u}; i < members; ++i) {
            REQUIRE(bands.add_member(key, band, pool[i]));
            REQUIRE(settlements.add_resident(key, settlement, pool[i]));
        }
        if (all_tied) {
            return;
        }
        const std::uint32_t removals{pick(rng, members / 2u + 1u)};
        for (std::uint32_t r{0u}; r < removals; ++r) {
            const sim::PersonId gone{pool[pick(rng, members)]};
            (void)bands.remove_member(key, band, gone);
            (void)settlements.remove_resident(key, settlement, gone);
        }
        // A dead member that never left: skipped as a candidate, still counted as a voter.
        if (pick(rng, 2u) == 0u) {
            const sim::PersonId dead{pool[pick(rng, members)]};
            (void)people.despawn(dead);
            if (pick(rng, 2u) == 0u) {
                social.remove_person(dead);
            }
        }
    }
};

void spawn_crowd(sim::SimEngine& engine, std::size_t count, std::vector<sim::PersonId>& out) {
    for (std::size_t i{0u}; i < count; ++i) {
        const sim::TileCoord pos{static_cast<std::int32_t>(i % 64u),
                                 static_cast<std::int32_t>((i / 64u) % 64u)};
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{pos})};
        REQUIRE(pid.is_valid());
        out.push_back(pid);
    }
}

[[nodiscard]] sim::SimConfig crowd_config() {
    sim::SimConfig cfg{};
    cfg.seed = 88u;
    cfg.world_width_tiles = 64;
    cfg.world_height_tiles = 64;
    return cfg;
}

/// Removes id from expected, keeping the order of the rest (the order rule B8 must keep).
void erase_ids(std::vector<sim::PersonId>& expected, sim::PersonId id) {
    for (std::size_t i{0u}; i < expected.size(); ++i) {
        if (expected[i] == id) {
            expected.erase(expected.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
    }
}

} // namespace

TEST_CASE("MembershipIndex keeps positions through erase_at, erase_if and slot reuse") {
    sim::MembershipIndex<sim::BandId> index{};
    const sim::BandId a{0u, 1u};
    const sim::BandId b{1u, 1u};
    std::vector<sim::PersonId> in_a{};
    std::vector<sim::PersonId> in_b{};
    const sim::PersonId p0{0u, 1u};
    const sim::PersonId p1{1u, 1u};
    const sim::PersonId p2{2u, 1u};
    const sim::PersonId p3{3u, 1u};
    for (const sim::PersonId p : {p0, p1, p2, p3}) {
        index.append(a, in_a, p);
    }
    CHECK(index.find(a, in_a, p2) == 2u);
    CHECK_FALSE(index.find(b, in_a, p2).has_value());

    index.erase_at(a, in_a, 1u);
    CHECK(in_a == std::vector<sim::PersonId>{p0, p2, p3});
    CHECK_FALSE(index.find(a, in_a, p1).has_value());
    CHECK(index.find(a, in_a, p2) == 1u);
    CHECK(index.find(a, in_a, p3) == 2u);

    // p0 dies without leaving A and its slot is reused by p0b, who joins B.
    const sim::PersonId p0b{0u, 2u};
    index.append(b, in_b, p0b);
    CHECK(index.find(b, in_b, p0b) == 0u);
    CHECK_FALSE(index.find(a, in_a, p0).has_value());
    CHECK(index.find_or_scan(a, in_a, p0) == 0u);
    CHECK(index.scan_steps() == 1u);

    // Removing p0 from A must not touch p0b's record in B.
    index.erase_at(a, in_a, 0u);
    CHECK(in_a == std::vector<sim::PersonId>{p2, p3});
    CHECK(index.find(b, in_b, p0b) == 0u);
    CHECK(index.find(a, in_a, p2) == 0u);
    CHECK(index.find(a, in_a, p3) == 1u);

    index.erase_if(a, in_a, [p2](sim::PersonId p) noexcept { return p == p2; });
    CHECK(in_a == std::vector<sim::PersonId>{p3});
    CHECK(index.find(a, in_a, p3) == 0u);
    CHECK_FALSE(index.find(a, in_a, p2).has_value());
}

TEST_CASE("Civic storages refuse duplicate and second-container membership in O(1)") {
    sim::RngStream rng{12u};
    const auto key{Access::key()};
    sim::PersonStorage people{};
    sim::BandStorage bands{};
    sim::SettlementStorage settlements{};
    const sim::PersonId pid{people.spawn(sim::PersonSpawnDesc{}, rng)};
    const sim::BandId band_a{bands.create_band(0u, {0, 0}, 0u, 0u)};
    const sim::BandId band_b{bands.create_band(0u, {0, 0}, 0u, 0u)};
    const sim::SettlementId town_a{settlements.create_settlement(0u, {0, 0}, 0u, 0u)};
    const sim::SettlementId town_b{settlements.create_settlement(0u, {0, 0}, 0u, 0u)};

    REQUIRE(bands.add_member(key, band_a, pid));
    CHECK_FALSE(bands.add_member(key, band_a, pid));
    CHECK_FALSE(bands.add_member(key, band_b, pid));
    CHECK(bands.member_position(band_a, pid) == 0u);
    CHECK_FALSE(bands.member_position(band_b, pid).has_value());

    REQUIRE(settlements.add_resident(key, town_a, pid));
    CHECK_FALSE(settlements.add_resident(key, town_a, pid));
    CHECK_FALSE(settlements.add_resident(key, town_b, pid));

    // After leaving, joining another container works; an erased container holds no one.
    REQUIRE(bands.remove_member(key, band_a, pid));
    CHECK(bands.add_member(key, band_b, pid));
    REQUIRE(settlements.erase_settlement(town_a));
    CHECK(settlements.add_resident(key, town_b, pid));
    CHECK(bands.membership_scan_steps() == 0u);
    CHECK(settlements.residency_scan_steps() == 0u);
}

TEST_CASE("5,000 residents join and leave without scans and keep their order (audit P1-10)") {
    sim::SimEngine engine{crowd_config()};
    std::vector<sim::PersonId> crowd{};
    spawn_crowd(engine, 5000u, crowd);
    const sim::SettlementId sid{Access::settlements(engine).create_settlement(0u, {5, 5}, 0u, 0u)};
    const sim::BandId band{Access::bands(engine).create_band(0u, {5, 5}, 0u, 0u)};

    // Half join the settlement, half the band, interleaved.
    std::vector<sim::PersonId> expected_residents{};
    std::vector<sim::PersonId> expected_members{};
    for (std::size_t i{0u}; i < crowd.size(); ++i) {
        if (i % 2u == 0u) {
            REQUIRE(engine.transfer_residency(crowd[i], sid));
            expected_residents.push_back(crowd[i]);
        } else {
            REQUIRE(engine.transfer_residency(crowd[i], band));
            expected_members.push_back(crowd[i]);
        }
    }
    CHECK(engine.settlements().try_get(sid)->residents == expected_residents);
    CHECK(engine.bands().try_get(band)->members == expected_members);
    sim_test::check_invariants(engine);

    // Everyone but the first 500 of each leaves in a seeded order; a fifth swap containers.
    std::vector<sim::PersonId> leavers{crowd.begin() + 1000, crowd.end()};
    std::mt19937_64 rng{5000u};
    std::shuffle(leavers.begin(), leavers.end(), rng);
    for (std::size_t i{0u}; i < leavers.size(); ++i) {
        const sim::PersonId pid{leavers[i]};
        const bool was_resident{engine.people().settlement_ids()[*engine.people().dense_index(
                                    pid)] == sid};
        erase_ids(was_resident ? expected_residents : expected_members, pid);
        if (i % 5u == 0u) {
            REQUIRE(engine.transfer_residency(pid, was_resident ? sim::Residency{band}
                                                                : sim::Residency{sid}));
            (was_resident ? expected_members : expected_residents).push_back(pid);
        } else {
            REQUIRE(engine.transfer_residency(pid, sim::Residency{}));
        }
        if (i % 1000u == 0u) {
            sim_test::check_invariants(engine);
        }
    }

    CHECK(engine.settlements().try_get(sid)->residents == expected_residents);
    CHECK(engine.bands().try_get(band)->members == expected_members);
    CHECK(engine.settlements().residency_scan_steps() == 0u);
    CHECK(engine.bands().membership_scan_steps() == 0u);
    sim_test::check_invariants(engine);

    // A despawned resident leaves through the same O(1) lookup.
    const sim::PersonId first{expected_residents.front()};
    REQUIRE(engine.despawn_person(first));
    erase_ids(expected_residents, first);
    CHECK(engine.settlements().try_get(sid)->residents == expected_residents);
    CHECK(engine.settlements().residency_scan_steps() == 0u);
    sim_test::check_invariants(engine);
}

TEST_CASE("One-pass elect_leader picks the same winner as the O(n^2) version (audit P2-F)") {
    for (std::uint64_t seed{1u}; seed <= 50u; ++seed) {
        CAPTURE(seed);
        ElectionFixture f{seed};
        // Two rounds each: the second runs with the first round's winner as incumbent.
        for (int round{0}; round < 2; ++round) {
            CAPTURE(round);
            const sim::BandData* band{f.bands.try_get(f.band)};
            REQUIRE(band != nullptr);
            const sim::PersonId want_band{
                reference_leader(band->members, band->leader_id, f.people, f.social, BAND_WEIGHTS)};
            CHECK(f.bands.elect_leader(f.band, f.people, f.social) == want_band);

            const sim::SettlementData* town{f.settlements.try_get(f.settlement)};
            REQUIRE(town != nullptr);
            const sim::PersonId want_town{reference_leader(
                town->residents, town->leader_id, f.people, f.social, SETTLEMENT_WEIGHTS)};
            CHECK(f.settlements.elect_leader(f.settlement, f.people, f.social) == want_town);
        }
        if (seed % 5u == 0u) {
            // All tied: the first member wins, as before.
            CHECK(f.bands.try_get(f.band)->leader_id == f.bands.try_get(f.band)->members.front());
        }
    }
}
