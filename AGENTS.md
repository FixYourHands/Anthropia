# AGENTS.md — Global Rules & Engineering Conventions

Follow these rules for every file in **Society Simulation Game**. Detailed examples live in [CODING_STANDARDS.md](CODING_STANDARDS.md); game architecture lives in [docs/gdd.md](docs/gdd.md).

## 1. Repository Boundaries
- **`sim_core/` (Pure C++20):** Headless simulation only. **Zero** graphics, audio, windowing, or UI headers (`raylib.h`, `SDL.h`, `imgui.h`).
- **`game_client/` (Rendering & UI):** Isolates rendering/input behind a thin `IRenderBackend` boundary so Raylib can be swapped for SDL3 without touching `sim_core` or Dear ImGui panels.
- **`features/`:** Per-domain brainstorming docs and checklists; keep raw ideas there rather than cluttering `docs/gdd.md`.

## 2. File & Header Organization
- **One primary class per `snake_case` `.hpp` / `.cpp` pair** (e.g., `person_needs.hpp` / `person_needs.cpp`).
- **Exceptions:** Small POD/ECS component structs, tightly coupled `enum class` / typed IDs, and header-only templates.
- Use `#pragma once`; forward-declare in headers when possible; sort `#include` blocks: own header $\rightarrow$ project (`"..."`) $\rightarrow$ third-party (`<...>`) $\rightarrow$ STL (`<...>`).

## 3. Formatting & Naming (`.clang-format` / `.clang-tidy`)
- **Standard:** ISO C++20 (`-std=c++20`), 4-space indent, 100-char limit, **K&R attached opening braces** (`BreakBeforeBraces: Attach`), `PointerAlignment: Left`.
- **Classes / Structs / Type Aliases / `enum class` / Enumerators:** `PascalCase`
- **Namespaces / Files / Functions / Methods / Locals / Public POD Fields:** `snake_case`
- **Private & Protected Class Members:** `m_snake_case` (e.g., `m_hunger`)
- **Constants (`constexpr` / `const` globals):** `UPPER_SNAKE_CASE` (e.g., `SPEED_IN_MPH`, `MAX_URGENCY`)

## 4. Modern C++, Safety & Performance
- **Initialization:** Prefer brace `{}` over `=`; **exception:** use `()` for `(count, value)` on `std::initializer_list` containers (e.g., `std::vector<int>(10, 0)`).
- **Const & Compile-Time:** Use `const` on all read-only locals/methods/`const T&` params; use `constexpr` / `consteval` for constants and pure helpers; mark getters/math `[[nodiscard]]` and `noexcept`.
- **Casts & Enums:** Use `static_cast<T>(x)` (no C-style casts, avoid `const_cast`/`reinterpret_cast`); use `enum class` with compact underlying types (`std::uint8_t`/`std::uint16_t`).
- **Ownership:** Zero raw `new`/`delete` or raw owning pointers. Store hot sim entities by value in contiguous `std::vector`s/ECS pools referenced by typed IDs; use `std::unique_ptr` for owned subsystems; pass `const T&`, `std::span`, or `std::string_view` for non-owning views.
- **Hot Loops:** Call `reserve()`, reuse scratch buffers across ticks, use spatial chunk queries over $O(N^2)$ scans, and avoid virtual dispatch per agent per tick.
- **Readability:** Keep functions focused ($\le 50$ lines), use early-return guard clauses ($\le 3$ nesting levels), add `///` docstrings on public APIs, and comment *why* on non-obvious invariants.

## 5. Determinism & Verification
- **Deterministic Sim:** No mutable globals, hidden singletons, or `std::rand()` in `sim_core`. Pass explicit PRNG state and step by fixed simulation ticks.
- **Verification:** Compile warning-free (`-std=c++20 -Wall -Wextra -Wpedantic -Werror` or MSVC `/W4 /WX`) and add/run Catch2/doctest unit tests for every new `sim_core` module.
