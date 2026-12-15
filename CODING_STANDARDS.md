# C++20 & AI-Ready Coding Standards

**Project:** Society Simulation Game  
**Target Standard:** ISO C++20 (`-std=c++20`)  
**Baseline Heritage:** ISO C++ Core Guidelines + Data-Oriented Simulation Design  

---

## 1. Philosophy & Goals

This codebase is designed for **two audiences**:
1. **A human lead engineer** who needs clean, predictable, easy-to-audit C++ across a deep simulation.
2. **AI coding assistants** that write C++ best when rules are explicit, consistent, and mechanically verifiable.

Our top priorities, in order:
1. **Correctness & Determinism:** Simulation behavior must be reproducible and testable without opening a window.
2. **Cache-Friendly Performance:** Keep hot simulation loops tight (`const`, `constexpr`, contiguous arrays, minimal allocations).
3. **Human Readability:** Small functions, explicit types/casts, shallow nesting, and clear naming (`m_`, `UPPER_SNAKE_CASE`, `enum class`).

---

## 2. File & Directory Layout

### One Class Per File Pair (Default Rule)
- Every primary class gets its own `.hpp` and `.cpp` pair named in **`snake_case`** matching the class name:
  - `PersonNeeds` $\rightarrow$ `person_needs.hpp` / `person_needs.cpp`
  - `KnowledgeRegistry` $\rightarrow$ `knowledge_registry.hpp` / `knowledge_registry.cpp`
- **Permitted Exceptions** (to avoid file bloat):
  - Small plain-data (POD/ECS) structs (`Vec2i`, `PersonVitals`) may be grouped in a cohesive domain header (e.g., `agent_components.hpp`).
  - Strongly coupled `enum class` types and typed ID wrappers (`PersonId`, `BandId`) may live with their primary class or in a dedicated `sim_types.hpp`.
  - Template-only utilities live in a single `.hpp` file.

### Header Hygiene & Include Order
- Always use `#pragma once` at the top of every `.hpp` file.
- Keep headers minimal: forward-declare classes in `.hpp` files when only pointers/references are used; include full headers in `.cpp`.
- Order `#include` directives in four separated groups (matching `.clang-format`):
  1. Matching header (in `.cpp`, e.g., `#include "agents/person_needs.hpp"`)
  2. Project headers (`"sim_core/..."`)
  3. Third-party headers (`<raylib.h>`, `<imgui.h>`, `<entt/entt.hpp>`)
  4. C++ Standard Library headers (`<cstdint>`, `<vector>`, `<span>`)

### Architectural Boundary Fence
- **`sim_core` must remain 100% pure C++20.** Never include `raylib.h`, `SDL.h`, `imgui.h`, or OS windowing headers inside `sim_core/`.
- **`game_client` owns rendering, input, and Dear ImGui.** Keep third-party graphics calls behind a thin renderer/platform wrapper so swapping Raylib for SDL3 later never touches simulation code.

---

## 3. Naming Conventions

| Entity | Convention | Example |
| :--- | :--- | :--- |
| **Files** | `snake_case.hpp` / `.cpp` | `person_needs.hpp`, `tile_grid.cpp` |
| **Namespaces** | `snake_case` | `namespace sim`, `namespace sim::client` |
| **Classes / Structs / Type Aliases** | `PascalCase` | `PersonAgent`, `TileCoord`, `PersonId` |
| **`enum class` & Enumerators** | `PascalCase` | `enum class NeedState`, `NeedState::Critical` |
| **Functions / Methods / Locals** | `snake_case` | `advance_tick()`, `food_surplus` |
| **Private & Protected Members** | `m_snake_case` | `m_hunger`, `m_knowledge_xp` |
| **Public Struct Data Fields (POD only)** | `snake_case` (no `m_`) | `coord.x`, `vitals.health` |
| **Constants (`constexpr` / `const` globals)** | `UPPER_SNAKE_CASE` | `SPEED_IN_MPH`, `MAX_URGENCY` |

> **Class vs. Struct Rule:** Use `struct` only for passive data aggregates with no private invariants (like `Vec2i` or ECS components). Use `class` whenever the type enforces invariants, owns resources, or has private `m_` members.

---

## 4. Initialization, Types & Casts

### Uniform Brace Initialization (`{}`)
Prefer brace initialization (`{}`) over `=` everywhere possible. It prevents silent narrowing conversions (e.g., `float` to `int`) and "Most Vexing Parse" bugs.

```cpp
// Good
const int population_cap{500};
const float initial_hunger{0.25f};
PersonNeeds needs{initial_hunger};
std::vector<int> primes{2, 3, 5, 7};

// Avoid
int population_cap = 500;
float initial_hunger = 0.25; // Implicit double-to-float narrowing
```

> **Important C++ Container Exception:** For containers that have a `std::initializer_list` constructor (like `std::vector`), use parentheses `()` when specifying `(count, value)`!
> ```cpp
> std::vector<int> ten_zeros(10, 0);   // 10 elements, all 0 (REQUIRED exception)
> std::vector<int> two_nums{10, 0};    // 2 elements: [10, 0]
> ```

### Scoped Enums (`enum class`)
Always use `enum class` with an explicit compact underlying integer type (`std::uint8_t`, `std::uint16_t`) for simulation state to minimize memory footprint.

```cpp
// Good
enum class BiomeType : std::uint8_t {
    Ocean = 0,
    Grassland,
    Forest,
    Desert,
    Tundra
};

// Avoid: leaks names into outer scope and defaults to 4-byte int
enum Biome { OCEAN, GRASSLAND };
```

### Explicit C++ Casts (`static_cast`)
Never use C-style casts `(int)x` or functional casts `int(x)`. Always use `static_cast<TargetType>(value)`. Avoid `const_cast` and `reinterpret_cast` in simulation and gameplay code.

```cpp
// Good
const int tile_x{static_cast<int>(world_x / TILE_SIZE_PX)};

// Avoid
const int tile_x = (int)(world_x / TILE_SIZE_PX);
```

---

## 5. Memory Ownership & Pointers

- **Never write raw `new` or `delete`** in simulation or client code.
- **No raw owning pointers.** A raw pointer (`T*`) must never imply ownership.

Use this strict ownership hierarchy:
1. **Hot Simulation Entities (`sim_core`):** Store people, tiles, bands, and settlements **by value inside contiguous `std::vector`s** (or EnTT pools) and refer to them using lightweight typed IDs (`PersonId`, `BandId`). This avoids per-agent heap allocations and keeps CPU caches hot.
2. **Single-Owner Subsystems & Polymorphism:** Use `std::unique_ptr<T>` via `std::make_unique<T>(...)` (e.g., `std::unique_ptr<IRenderBackend>`).
3. **Shared Ownership (Rare):** Use `std::shared_ptr<T>` only when multiple unrelated owners genuinely control lifetime.
4. **Non-Owning Parameters & Views:** Pass `const T&`, `T&`, `std::span<const T>`, or `std::string_view`. Use `std::optional<T>` or `T*` (documented non-owning) only when "absent" is a valid state.

```cpp
// Good: single ownership with smart pointer, non-owning view in helper
auto renderer{std::make_unique<RaylibRenderer>()};

void draw_banner(const RendererConfig& config, std::span<const TileCoord> path);
```

---

## 6. `const`, `constexpr` & Performance

### `const` Correctness Everywhere
- Mark every local variable `const` unless it is genuinely mutated later.
- Mark every non-mutating member function `const`.
- Pass read-only non-trivial objects by `const T&` (pass small primitives, enums, IDs, `std::span`, and `std::string_view` by value).

### Compile-Time Evaluation (`constexpr` / `consteval`)
- Put all physics/simulation constants, conversion helpers, and static lookup tables in `constexpr` (or `consteval` when guaranteed compile-time only).
- Mark small non-throwing getters and math helpers `noexcept`, and mark value-returning getters/factories `[[nodiscard]]`.

### Hot-Loop Performance Rules
- **Reserve vectors:** Call `vec.reserve(expected_size)` before loops that push many items.
- **No $O(N^2)$ scans:** Never loop over all agents inside an agent update loop; query the spatial chunk grid instead.
- **No virtual calls per agent per tick:** Use data-oriented loops or `switch` over `enum class` rather than calling virtual `virtual void update()` on 10,000 separate heap objects.
- **Avoid allocations in `tick()`:** Reuse scratch buffers across ticks instead of allocating temporary `std::vector` or `std::string` objects inside per-person AI evaluation.

---

## 7. Control Flow & Readability

- **Braces:** Attached K&R style (`if (cond) {`), always using `{}` even for single-line `if`/`for` bodies.
- **Early Returns:** Prefer guard clauses to reduce indentation depth. Keep nesting at $\le 3$ levels and functions focused ($\le 50$ lines where practical).
- **Documentation:**
  - Use `///` Doxygen comments on public classes, structs, and public methods explaining contract/units (e.g., `/// Advances needs by delta_hours in game-hours.`).
  - Inside functions, comment **why** an invariant or edge-case guard exists—never narrate obvious syntax.

### Complete Reference Example

```cpp
// person_needs.hpp
#pragma once

#include <cstdint>

namespace sim {

enum class NeedState : std::uint8_t {
    Satisfied = 0,
    Low,
    Critical
};

/// Tracks core biological drives for a single human agent in [0.0, 1.0].
class PersonNeeds final {
public:
    static constexpr float MAX_URGENCY{1.0f};
    static constexpr float CRITICAL_THRESHOLD{0.85f};
    static constexpr float HUNGER_PER_HOUR{0.04f};

    explicit PersonNeeds(float initial_hunger) noexcept
        : m_hunger{clamp_unit(initial_hunger)} {}

    [[nodiscard]] float hunger() const noexcept { return m_hunger; }

    [[nodiscard]] NeedState hunger_state() const noexcept {
        if (m_hunger >= CRITICAL_THRESHOLD) {
            return NeedState::Critical;
        }
        if (m_hunger >= 0.5f) {
            return NeedState::Low;
        }
        return NeedState::Satisfied;
    }

    /// Advances hunger drive over the given simulated game-hours.
    void advance_tick(float delta_hours) noexcept {
        if (delta_hours <= 0.0f) {
            return;
        }
        m_hunger = clamp_unit(m_hunger + (HUNGER_PER_HOUR * delta_hours));
    }

private:
    [[nodiscard]] static constexpr float clamp_unit(float value) noexcept {
        if (value < 0.0f) {
            return 0.0f;
        }
        if (value > MAX_URGENCY) {
            return MAX_URGENCY;
        }
        return value;
    }

    float m_hunger{0.0f};
    float m_thirst{0.0f};
    float m_fatigue{0.0f};
};

} // namespace sim
```

---

## 8. Simulation Determinism Rules

- **No mutable globals or singletons in `sim_core`.** All simulation state lives inside an explicit `WorldState` / `SimulationEngine` instance so multiple headless worlds can run in tests.
- **Keyed, portable RNG (audit B14):** Never call `std::rand()` or create hidden generators inside simulation logic, and never use `std::uniform_*_distribution` / `std::bernoulli_distribution` in `sim_core` (their output differs between standard libraries). Each draw site builds an `RngStream` from `stream_key(seed, tick, handle_bits(id), RngPurpose::...)` (`core/rng_stream.hpp`) and draws through `core/sim_random.hpp` (`uniform_below`, `uniform_unit`, `uniform_range`, `bernoulli`). Key on a handle, never on a dense index. Add a new `RngPurpose` at the end of the enum for each new draw site.
- **Portable float math:** `sim_core` builds with `-ffp-contract=off` / `/fp:precise`. Do not call libm transcendentals (`exp`, `exp2`, `pow`, `log`, `sin`, ...) in simulation logic; their results differ between platforms. Use a project-owned approximation such as `trait_exp2`.
- **Fixed Timestep:** Simulation logic always advances by fixed `DELTA_HOURS` ticks, independent of render FPS.

---

## 9. Testing & Compiler Hygiene

- **Strict Warnings:** Every file must compile cleanly with zero warnings under `-std=c++20 -Wall -Wextra -Wpedantic -Werror` (or MSVC `/W4 /WX`).
- **Paired Unit Tests:** Every new class or system in `sim_core` must include deterministic unit tests (e.g., Catch2 / doctest) verifying normal behavior and edge cases (zero delta, boundary caps, empty groups).

---

## 10. AI Collaboration Checklist

Before finishing any AI-generated or human-edited C++ change, verify:
- [ ] New classes live in their own `snake_case` `.hpp` / `.cpp` pair (`sim_core` has zero graphics includes).
- [ ] K&R attached braces (`{` on same line), 4-space indent, formatted cleanly against `.clang-format`.
- [ ] Private/protected members use `m_`, constants use `UPPER_SNAKE_CASE`, enums use `enum class`.
- [ ] Brace initialization `{}` used everywhere appropriate (`()` used intentionally for `std::vector(count, value)`).
- [ ] `const`, `constexpr`, `[[nodiscard]]`, `noexcept`, `static_cast`, and smart pointers / value handles used properly.
- [ ] Unit tests and headless build pass with zero warnings.
