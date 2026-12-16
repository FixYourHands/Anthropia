#pragma once

// Private to SimEngine's translation units (sim_engine.cpp, sim_engine_actions.cpp): the
// tuning constants and templates more than one of them needs. Not part of sim_core's API.

#include "sim_core/core/rng_stream.hpp"
#include "sim_core/sim_engine.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>

namespace sim {

namespace detail {

constexpr std::int32_t LOCAL_SEARCH_RADIUS{16};

/// finder(r_near), and finder(r_far) only if the near search finds nothing.
template <typename Finder>
[[nodiscard]] std::optional<TileCoord> find_with_fallback(Finder&& finder, std::int32_t r_near,
                                                          std::int32_t r_far) {
    if (auto near{finder(r_near)}; near.has_value()) {
        return near;
    }
    return finder(r_far);
}

} // namespace detail

template <typename Visitor>
void SimEngine::visit_nearby_people(TileCoord pos, std::uint64_t sampler, Visitor&& visitor,
                                    NeighborScanStats* stats) const {
    const std::uint64_t start{stream_key(m_seed, m_tick, sampler, RngPurpose::NeighborSample)};
    const std::size_t visited{m_chunk_grid.visit_chunk_radius(
        pos, 1, start, NEIGHBOR_SCAN_CAP, std::forward<Visitor>(visitor))};
    if (stats != nullptr) {
        ++stats->scans;
        stats->visits += visited;
        stats->max_visits_per_scan = std::max(stats->max_visits_per_scan, visited);
    }
}

template <typename Visitor>
void SimEngine::visit_nearby_people(TileCoord pos, std::uint64_t sampler, Visitor&& visitor) {
    visit_nearby_people(pos, sampler, std::forward<Visitor>(visitor), &m_scan_stats);
}

template <typename Fn>
void SimEngine::for_each_peer(TileCoord pos, PersonId self, std::int32_t radius, Fn&& fn,
                              NeighborScanStats* stats) const {
    visit_nearby_people(pos, handle_bits(self), [&](PersonId other) {
        if (other == self) {
            return false;
        }
        const auto o_idx{m_people.dense_index(other)};
        if (!o_idx.has_value() || m_people.health()[*o_idx] <= 0.0f) {
            return false;
        }
        const TileCoord o_pos{m_people.positions()[*o_idx]};
        const std::int32_t dist{m_world.chebyshev_distance(pos, o_pos)};
        if (dist > radius) {
            return false;
        }
        return static_cast<bool>(fn(other, *o_idx, o_pos, dist));
    }, stats);
}

template <typename Fn>
void SimEngine::for_each_peer(TileCoord pos, PersonId self, std::int32_t radius, Fn&& fn) {
    for_each_peer(pos, self, radius, std::forward<Fn>(fn), &m_scan_stats);
}

} // namespace sim
