# AI Agent Instructions — Society Simulation Game

Before designing or writing any code in this repository, read:
1. `game_design_and_architecture_plan.md` — Game vision, 4-tier Hybrid LOD simulation, MBTI + Temperament model, Tiered Knowledge Mastery, and phased roadmap.
2. `CODING_STANDARDS.md` — Mandatory C++20 style, ownership, naming, and performance rules.

## Non-Negotiable Architecture Rules

- **Strict Core/Client Separation:** Keep `sim_core` 100% pure C++20 with **zero** graphics, audio, or UI library headers (`raylib.h`, `SDL.h`, `imgui.h`). All simulation logic must run and pass tests headlessly.
- **Thin Renderer Boundary:** Isolate rendering and input calls in `game_client` behind a small backend interface so Raylib can be swapped for SDL3 later without touching `sim_core`.
- **Deterministic Simulation:** Never use mutable globals, hidden singletons, or `std::rand()` inside `sim_core`. Pass RNG state explicitly and step by fixed simulation ticks.

## Non-Negotiable C++20 Style Rules

- **File Naming:** `snake_case` filenames (`person_needs.hpp` / `person_needs.cpp`), one primary class per `.hpp`/`.cpp` pair unless grouping small POD structs/enums.
- **Braces & Layout:** K&R attached opening braces (`BreakBeforeBraces: Attach`), 4-space indentation, matching `.clang-format`.
- **Naming:**
  - Classes, Structs, Type Aliases, `enum class`, Enumerators: `PascalCase`
  - Functions, Methods, Locals, Public Struct Fields: `snake_case`
  - Private & Protected Class Members: `m_snake_case`
  - Constants (`constexpr` / `const` globals): `UPPER_SNAKE_CASE` (e.g., `SPEED_IN_MPH`)
- **Modern C++ Safety & Performance:**
  - Use `const` and `constexpr` wherever possible, plus `[[nodiscard]]` and `noexcept` on simple getters/helpers.
  - Prefer brace initialization `{}` over `=` (except `std::vector(count, value)` where `()` is required).
  - Prefer `static_cast<T>(x)` over C-style casts; avoid `const_cast` and `reinterpret_cast`.
  - Prefer `enum class` with explicit underlying types over unscoped `enum`.
  - Never use raw `new`/`delete` or raw owning pointers. Use contiguous value storage + typed IDs for hot sim entities and `std::unique_ptr` for owned subsystems.

## Verification Expectations

- Compile all changes cleanly with zero warnings (`-std=c++20 -Wall -Wextra -Wpedantic -Werror`).
- Add or update unit tests for every new `sim_core` feature and run them before reporting completion.
