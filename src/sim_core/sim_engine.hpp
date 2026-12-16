#pragma once

#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/invariant_report.hpp"
#include "sim_core/core/rng_stream.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/sim_command.hpp"
#include "sim_core/knowledge/knowledge_registry.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/social/social_graph.hpp"
#include "sim_core/world/chunk_grid.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace sim {

/// Immutable configuration used to construct a deterministic SimEngine world.
struct SimConfig {
    std::uint64_t seed{42u};
    std::int32_t world_width_tiles{ChunkGrid::DEFAULT_WORLD_TILES};
    std::int32_t world_height_tiles{ChunkGrid::DEFAULT_WORLD_TILES};
    bool wrap_x{false};
    float delta_hours{0.25f};
    KnowledgePreset knowledge_preset{KnowledgePreset::BasicInstincts};
    std::uint8_t default_naming_rule_id{NameTable::RULE_TWO_PART_PATRILINEAL};
};

/// Counters for SimEngine's bounded neighbor scans (audit P1-G). Diagnostic only: they are not
/// simulation state and are excluded from state_hash.
struct NeighborScanStats {
    std::uint64_t scans{0u};
    std::uint64_t visits{0u};
    std::size_t max_visits_per_scan{0u};
};

/// The civic container a person lives in: none, one Band, or one Settlement (never both).
using Residency = std::variant<std::monostate, BandId, SettlementId>;

/// Top-level headless simulation engine owning all world state.
/// There is no shared sequential generator: every random draw comes from its own keyed stream
/// (sim_core/core/rng_stream.hpp `stream_key`, distributions in core/sim_random.hpp), so no
/// draw, inside the engine or out, can shift any other, and the result is the same on every
/// compiler and standard library (audit B14).
class SimEngine final {
public:
    /// Most people one neighbor scan (Rally, Socialize, ShareFood, Teach, band joining, a
    /// predator or prey looking for people) inspects. Crowded chunks are sampled, not scanned
    /// whole, so a decision costs O(K) however many people share the 3x3 chunk block.
    static constexpr std::size_t NEIGHBOR_SCAN_CAP{32u};

    explicit SimEngine(const SimConfig& config = {});

    /// Spawns a person into PersonStorage and registers them in ChunkGrid and SocialGraph.
    /// Traits and names draw from stream_key(seed, tick, spawn serial, PersonSpawn); each call
    /// advances the serial. Returns an invalid id if the position is outside the world (x is
    /// wrapped first on wrap_x worlds). Stored positions are always normalized.
    [[nodiscard]] PersonId spawn_person(const PersonSpawnDesc& desc);

    /// Spawns an offspring from two live parents, inheriting traits, names, Band, and kinship.
    /// Returns an invalid id if pos is outside the world.
    [[nodiscard]] PersonId spawn_offspring(PersonId parent_a, PersonId parent_b, TileCoord pos);

    /// The only way to change a person's civic container. Leaves the current Band or Settlement
    /// (erasing it if it empties, as despawn does), joins the target and updates PersonStorage,
    /// so band_ids/members and settlement_ids/residents stay in sync and exclusive. Returns
    /// false, changing nothing, if the person or the target container is not alive. Moving to
    /// the container the person is already in is a successful no-op.
    bool transfer_residency(PersonId id, Residency to);

    /// Removes a person from BandStorage, SocialGraph, ChunkGrid, and PersonStorage.
    bool despawn_person(PersonId id) noexcept;

    /// Moves a live person to a new tile coordinate and updates ChunkGrid buckets.
    [[nodiscard]] bool move_person(PersonId id, TileCoord to);

    /// Spawns a wildlife entity into WildlifeStorage and registers it in WildlifeChunkGrid.
    /// Returns an invalid id if the position is outside the world.
    [[nodiscard]] WildlifeId spawn_wildlife(const WildlifeSpawnDesc& desc);

    /// Removes a wildlife entity from both WildlifeChunkGrid and WildlifeStorage.
    bool despawn_wildlife(WildlifeId id) noexcept;

    /// Moves a live wildlife entity to a new tile coordinate and updates WildlifeChunkGrid.
    [[nodiscard]] bool move_wildlife(WildlifeId id, TileCoord to);

    /// Deterministically populates walkable tiles with initial prey and predators.
    void populate_wildlife(std::size_t prey_count, std::size_t predator_count);

    /// Advances the simulation by the specified number of fixed-timestep ticks. Pending
    /// commands are applied at the start of each tick, before any system runs.
    void step(std::uint64_t ticks = 1);

    /// Queues a Director command (audit P1-O). It changes nothing until the next tick boundary:
    /// the start of the next step(), or apply_pending_commands(). Its effect depends only on the
    /// tick it is applied at and its place in the queue, never on wall-clock frame timing.
    void enqueue(const SimCommand& command);

    /// Applies every queued command now, in order, and appends each to command_log() with the
    /// current tick. Equivalent to what the next step() does first, so a paused client can
    /// flush without changing the outcome. Spawn commands draw only from keyed streams
    /// (stream_key(seed, tick, sequence, DirectorSpawn)), never from the engine's PRNG.
    void apply_pending_commands();

    /// Every applied command, oldest first, with its tick: enough to replay the session.
    [[nodiscard]] std::span<const CommandRecord> command_log() const noexcept {
        return m_command_log;
    }

    [[nodiscard]] std::uint64_t tick() const noexcept { return m_tick; }
    [[nodiscard]] float delta_hours() const noexcept { return m_delta_hours; }

    [[nodiscard]] const PersonStorage& people() const noexcept { return m_people; }
    /// Needs, emotions and traits only: structural PersonStorage mutators take an EngineKey.
    [[nodiscard]] PersonStorage& people_mut() noexcept { return m_people; }

    [[nodiscard]] const WildlifeStorage& wildlife() const noexcept { return m_wildlife; }

    [[nodiscard]] const ChunkGrid& chunk_grid() const noexcept { return m_chunk_grid; }
    [[nodiscard]] const WildlifeChunkGrid& wildlife_grid() const noexcept {
        return m_wildlife_grid;
    }
    [[nodiscard]] const WorldGrid& world() const noexcept { return m_world; }
    [[nodiscard]] WorldGrid& world_mut() noexcept { return m_world; }
    [[nodiscard]] const NameTable& name_table() const noexcept { return m_name_table; }
    [[nodiscard]] NameTable& name_table_mut() noexcept { return m_name_table; }
    [[nodiscard]] const SocialGraph& social_graph() const noexcept { return m_social_graph; }
    [[nodiscard]] SocialGraph& social_graph_mut() noexcept { return m_social_graph; }
    [[nodiscard]] const BandStorage& bands() const noexcept { return m_bands; }
    [[nodiscard]] const SettlementStorage& settlements() const noexcept { return m_settlements; }
    [[nodiscard]] const KnowledgeRegistry& knowledge_registry() const noexcept {
        return m_knowledge_registry;
    }

    /// Formats a person's display name lazily using the interned NameTable.
    void resolve_person_name(PersonId id, std::string& out) const;

    /// Deterministic FNV-1a hash of all simulation state (people, wildlife, social graph, bands,
    /// settlements, world tiles and the PRNG position). Excludes render bookkeeping such as
    /// the ChunkSummary revisions. Does not mutate state. Diagnostic only: O(people + tiles).
    [[nodiscard]] std::uint64_t state_hash() const noexcept;

    /// Checks cross-structure invariants: grid buckets vs. stored positions (people and
    /// wildlife), band_ids vs. members and settlement_ids vs. residents in both directions
    /// (including the storages' O(1) membership indexes), Band/Settlement exclusivity, and
    /// in-bounds stored positions. Diagnostic only.
    [[nodiscard]] InvariantReport validate_invariants() const;

    /// Cumulative bounded-neighbor-scan counters since construction.
    [[nodiscard]] const NeighborScanStats& neighbor_scan_stats() const noexcept {
        return m_scan_stats;
    }

    /// The LocalContext the scorer would see for id if it decided now, from the same builder
    /// step_people uses (for the inspector and tests; allocates, and records no scan stats).
    /// nullopt if id is stale.
    [[nodiscard]] std::optional<LocalContext> local_context(PersonId id) const;

private:
    friend struct StorageTestAccess;

    /// Where XP goes when the primary domain's DAG prerequisites are unmet.
    struct XpFallback {
        KnowledgeDomain domain{KnowledgeDomain::Toolmaking};
        float delta_xp{0.0f};
    };

    struct NearbyWildlife {
        WildlifeId predator_id{};
        TileCoord predator_pos{};
        std::int32_t predator_dist{0};
        WildlifeId prey_id{};
        TileCoord prey_pos{};
        std::int32_t prey_dist{0};
        /// Predators within the threat radius the scan was given (saturates at 65535).
        std::uint16_t threat_count{0u};
    };

    /// The student a teacher would teach this tick and the domain with the widest gap.
    struct TeachPlan {
        PersonId student{};
        std::size_t student_idx{0u};
        KnowledgeDomain domain{KnowledgeDomain::Foraging};
        float gap{0.0f};
    };

    /// The nearest live person a wild animal sees (id invalid if none within its chase range).
    struct NearestPerson {
        PersonId id{};
        TileCoord pos{};
        std::int32_t dist{0};
    };

    /// What a person senses of wildlife this tick, with the threat-interrupt hysteresis applied.
    struct WildlifeSense {
        NearbyWildlife nearby{};
        bool threat_nearby{false};
    };

    // --- sim_engine_agents.cpp ---
    void step_wildlife();
    /// Nearest live person to pos in the bounded neighbor sample keyed on sampler.
    [[nodiscard]] NearestPerson find_nearest_person(TileCoord pos, std::uint64_t sampler);
    /// Attacks an adjacent person or chases one in range. Returns false if it did neither.
    bool step_predator(std::size_t dense_idx, const NearestPerson& near);
    /// Steps away from a person within PREY_FLEE_RADIUS. Returns false if none is that close.
    bool step_prey(std::size_t dense_idx, const NearestPerson& near);
    /// Every third tick (staggered by id), one random walkable step.
    void wander_wildlife(std::size_t dense_idx);
    void step_people();
    /// Scans wildlife around the person at the sense or release radius, by whether a threat
    /// interrupt is already active. scratch is the query buffer.
    [[nodiscard]] WildlifeSense sense_wildlife(std::size_t dense_idx,
                                               std::vector<WildlifeId>& scratch) const;
    /// Starts a threat interrupt for a new threat, re-plans an agent locked into a non-threat
    /// action under the same threat, and clears the interrupt once the threat is gone.
    void refresh_threat_state(std::size_t dense_idx, const WildlifeSense& sense);

    // --- sim_engine_civic.cpp ---
    void step_social_and_bands();
    /// Each live adult in no live container immigrates to a nearby Settlement, or joins or
    /// forms a Band.
    void assign_unaffiliated_adults();
    /// The first Settlement with room whose reach covers pos, or an invalid id.
    [[nodiscard]] SettlementId find_settlement_to_join(TileCoord pos) const;
    void join_or_form_band(std::size_t dense_idx);
    void form_band(std::size_t founder_idx, PersonId peer);
    /// Refreshes every Band, erases empty ones, founds Settlements and splits Bands.
    void update_bands();
    void split_band_at(BandId bid);
    /// Rolls a birth for each nearby partnered couple that can reproduce.
    void schedule_births();
    void spawn_scheduled_births();
    void step_settlements();
    [[nodiscard]] bool try_found_settlement_from_band(BandId band_id);
    [[nodiscard]] bool can_found_settlement(const BandData& band) const noexcept;
    [[nodiscard]] std::uint32_t name_founded_settlement(BandId band_id, const BandData& band,
                                                        TileCoord site);
    /// Transfers every band member into sid; the band may be erased by the last transfer.
    void move_band_into_settlement(const BandData& band, SettlementId sid);
    [[nodiscard]] std::optional<TileCoord> find_founding_site(TileCoord origin) const noexcept;

    // --- sim_engine_settlement_work.cpp ---
    [[nodiscard]] std::optional<TileCoord> find_settlement_build_tile(
        const SettlementData& settlement, bool prefer_fertile) const noexcept;
    /// Harvests the ripe plot if adjacent, else steps toward it.
    void harvest_crop_plot(std::size_t dense_idx, TileCoord plot);
    /// Plants (or walks to) a new CropPlot if the person can and the settlement wants one.
    /// Returns false if there was nothing to plant.
    bool try_plant_crop_plot(std::size_t dense_idx, const SettlementData& settlement);
    /// Tends (or walks to) the settlement's first CropPlot.
    void tend_crop_plot(std::size_t dense_idx, const SettlementData& settlement);
    /// The nearest source of material (LOCAL radius, then the material radius).
    [[nodiscard]] std::optional<TileCoord> find_material_source(
        TileCoord pos, SettlementResource material) const;
    /// Works on (or walks to) the settlement's pending structure.
    void work_pending_structure(std::size_t dense_idx, TileCoord pending,
                                const XpFallback& shelter_xp);
    /// The next structure the settlement needs, in priority order, or None.
    [[nodiscard]] StructureKind choose_next_structure(const SettlementData& settlement,
                                                      std::size_t dense_idx) const;

    // --- sim_engine.cpp ---
    /// Not noexcept: collecting the dead may grow the scratch vectors (audit B24).
    void prune_dead_entities();
    /// A parent's status for offspring trait inheritance: 1 for a leader, 0.25 for a Settlement
    /// resident, 0.2 for a Band member, else 0. Sets settlement_name_id from the parent's
    /// Settlement if it is still EMPTY_TOKEN_ID.
    [[nodiscard]] float parent_status(PersonId pid, std::uint32_t& settlement_name_id) const;
    void leave_civic_containers(PersonId id, BandId band_id,
                                SettlementId settlement_id) noexcept;
    /// Nearest predator and prey within max_radius, and the predators within threat_radius;
    /// scratch is the query buffer.
    [[nodiscard]] NearbyWildlife scan_nearby_wildlife(TileCoord pos, std::int32_t max_radius,
                                                        std::int32_t threat_radius,
                                                        std::vector<WildlifeId>& scratch) const;
    /// The one LocalContext builder (audit P2-3): step_people and local_context both call it.
    /// stats receives the teach-peer scan, or nothing if null.
    [[nodiscard]] LocalContext build_local_context(std::size_t dense_idx,
                                                   const NearbyWildlife& nearby,
                                                   bool threat_nearby,
                                                   NeighborScanStats* stats) const;
    /// Runs the person's locked action: a switch over ActionId that calls one act_* or
    /// perform_* function (sim_engine_actions.cpp; audit Pass 2B decomposition, batch B21b).
    void execute_person_action(std::size_t dense_idx, const NearbyWildlife& nearby);
    void act_drink(std::size_t dense_idx);
    void act_forage(std::size_t dense_idx);
    void act_hunt(std::size_t dense_idx, const NearbyWildlife& nearby);
    void act_rest(std::size_t dense_idx);
    void act_flee(std::size_t dense_idx, const NearbyWildlife& nearby);
    /// Defend, Attack and ProtectDependant.
    void act_combat(std::size_t dense_idx, ActionId action, const NearbyWildlife& nearby);
    void act_rally(std::size_t dense_idx);
    void act_socialize(std::size_t dense_idx);
    void act_migrate(std::size_t dense_idx);
    void act_share_food(std::size_t dense_idx);
    void act_craft(std::size_t dense_idx);
    void act_seek_shelter(std::size_t dense_idx);
    /// Eats from the Settlement stockpile if inside its territory, else from the Band pool if
    /// within 6 tiles of camp. Returns true if any food was drawn.
    [[nodiscard]] bool eat_from_stores(std::size_t dense_idx);
    /// Harvests the person's tile: hunger relief scaled by Foraging mastery, Foraging and Botany
    /// XP, surplus to the stores once sated, and a FoodFound memory if they were hungry.
    void forage_here(std::size_t dense_idx);
    /// Steps toward the nearest flora (LOCAL radius, then WIDE). Returns true if moved.
    bool seek_nearest_flora(std::size_t dense_idx);
    /// step_person_toward if target has a value. Returns true if the person moved.
    bool step_toward_found(std::size_t dense_idx, std::optional<TileCoord> target);
    /// Moves a person one tile toward target. Takes a greedy step unless the person is following
    /// a detour; when the greedy step is blocked, follows WorldGrid::step_toward_with_detour.
    /// If no reachable tile is nearer the target, drops the action lock and records a
    /// PathBlocked memory at the target. Returns true if the person moved.
    bool step_person_toward(std::size_t dense_idx, TileCoord target);
    /// The one teach predicate (has_teachable_peer and perform_teach): a live peer within
    /// TEACH_RADIUS who trails the teacher by more than 5 XP in a domain the teacher has at least
    /// MIN_TEACHABLE_XP in, and can learn it with the teacher as mentor. Returns the widest gap,
    /// or with stop_at_first the first match found. Records the scan in stats if not null.
    [[nodiscard]] std::optional<TeachPlan> find_best_student(std::size_t teacher_idx,
                                                             bool stop_at_first,
                                                             NeighborScanStats* stats) const;
    [[nodiscard]] bool has_teachable_peer(std::size_t teacher_idx,
                                          NeighborScanStats* stats) const;
    /// visit_nearby_people keyed on self, skipping self, the dead, and anyone beyond radius.
    /// fn(PersonId other, std::size_t other_idx, TileCoord other_pos, std::int32_t dist)
    /// returns true to stop.
    template <typename Fn>
    void for_each_peer(TileCoord pos, PersonId self, std::int32_t radius, Fn&& fn,
                       NeighborScanStats* stats) const;
    /// The same scan, recording it in m_scan_stats.
    template <typename Fn>
    void for_each_peer(TileCoord pos, PersonId self, std::int32_t radius, Fn&& fn);
    /// Adds food to the person's Settlement stockpile, otherwise to their Band's pool.
    void credit_food(std::size_t dense_idx, float amount);
    /// Takes up to amount from the person's Settlement stockpile, otherwise their Band's pool.
    [[nodiscard]] float draw_food(std::size_t dense_idx, float amount);
    /// One random walkable step from the (tick, person) wander stream. Returns true if moved.
    bool wander(PersonId pid, TileCoord pos);
    /// The container of type Id that parent a lives in if alive, else parent b's, else Id{}.
    template <typename Id, typename Storage>
    [[nodiscard]] Id inherit_civic(const Storage& containers, std::span<const Id> ids,
                                   PersonId parent_a, PersonId parent_b) const;
    /// Visits at most NEIGHBOR_SCAN_CAP people in the 3x3 chunk block around pos, own chunk
    /// first. Each bucket's start is keyed on (seed, tick, sampler), so the same sampler gets
    /// the same sample for every scan it makes in one tick.
    /// visitor(PersonId) returns true to stop. Records the scan in m_scan_stats.
    template <typename Visitor>
    void visit_nearby_people(TileCoord pos, std::uint64_t sampler, Visitor&& visitor);
    /// The same scan, recording it in stats if that is not null.
    template <typename Visitor>
    void visit_nearby_people(TileCoord pos, std::uint64_t sampler, Visitor&& visitor,
                             NeighborScanStats* stats) const;
    void perform_experiment(std::size_t dense_idx);
    void perform_teach(std::size_t teacher_idx);
    void perform_farm(std::size_t dense_idx);
    void perform_gather_material(std::size_t dense_idx);
    void perform_settlement_build(std::size_t dense_idx);
    /// The single XP choke point: grants delta_xp in domain only if the knowledge DAG allows it
    /// (KnowledgeRegistry::can_learn, optionally through a present mentor), otherwise grants
    /// fallback->delta_xp in fallback->domain if that is learnable, otherwise nothing. Records a
    /// LearnedSkill memory on a level-up. Returns the domain that got the XP, or nullopt.
    std::optional<KnowledgeDomain> grant_xp_with_memory(
        PersonId pid, KnowledgeDomain domain, float delta_xp, TileCoord pos,
        std::optional<XpFallback> fallback = std::nullopt, const KnowledgeMap* mentor = nullptr);
    /// One step in a direction drawn from the keyed stream `key`; nullopt if boxed in.
    [[nodiscard]] std::optional<TileCoord> random_walkable_step(TileCoord from, std::uint64_t key);
    /// spawn_person with the trait and name draws taken from rng.
    [[nodiscard]] PersonId spawn_person_from(const PersonSpawnDesc& desc, RngStream& rng);
    void apply_command(CommandRecord& record);
    void apply_spawn_batch(const SpawnBatch& batch, std::uint64_t key, CommandRecord& record);
    /// Cluster layout: walkable tiles on a 2-tile lattice within 8 tiles of the anchor.
    void spawn_batch_cluster(const SpawnBatch& batch, RngStream& trait_rng,
                             CommandRecord& record);
    /// Spawns the batch's next person at tile and records it.
    void spawn_batch_member(const SpawnBatch& batch, TileCoord tile, RngStream& trait_rng,
                            CommandRecord& record);

    // No sequential engine PRNG (audit P2-K, batch B14): every draw site makes its own
    // RngStream from stream_key(m_seed, m_tick, id, purpose), keyed on a handle, never on a
    // dense index (P2-J). Calls with no handle (spawn_person, populate_wildlife) key on
    // m_spawn_serial, which counts them and is part of state_hash().
    std::uint64_t m_seed{42u};
    std::uint64_t m_spawn_serial{0u};
    PersonStorage m_people{};
    WildlifeStorage m_wildlife{};
    ChunkGrid m_chunk_grid;
    WildlifeChunkGrid m_wildlife_grid;
    WorldGrid m_world;
    NameTable m_name_table{};
    SocialGraph m_social_graph{};
    BandStorage m_bands{};
    SettlementStorage m_settlements{};
    KnowledgeRegistry m_knowledge_registry{};
    std::vector<WildlifeId> m_scratch_wildlife{};
    std::vector<PersonId> m_scratch_dead_people{};
    std::vector<WildlifeId> m_scratch_dead_wildlife{};
    std::vector<BandId> m_scratch_band_ids{};
    std::vector<SettlementId> m_scratch_settlement_ids{};
    /// Settlements founded in the current social pass; step_settlements skips them because
    /// founding already refreshed them (audit P2-N).
    std::vector<SettlementId> m_scratch_founded_settlements{};
    std::vector<std::pair<PersonId, PersonId>> m_scratch_birth_pairs{};
    std::vector<PersonId> m_scratch_movers{};
    std::vector<SimCommand> m_pending_commands{};
    std::vector<CommandRecord> m_command_log{};
    std::uint64_t m_tick{0};
    NeighborScanStats m_scan_stats{};
    float m_delta_hours{0.25f};
    KnowledgePreset m_knowledge_preset{KnowledgePreset::BasicInstincts};
    std::uint8_t m_default_naming_rule_id{NameTable::RULE_TWO_PART_PATRILINEAL};
    std::uint8_t m_next_band_color{0u};
    std::uint8_t m_next_settlement_color{0u};
};

} // namespace sim
