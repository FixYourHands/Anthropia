#pragma once

#include "game_client/render/render_backend.hpp"

#include <memory>

namespace sim::client {

/// Creates the Raylib + rlImGui backend. Defined in client_backend_raylib, so callers never see
/// <raylib.h> (audit P2-O).
[[nodiscard]] std::unique_ptr<IRenderBackend> make_raylib_render_backend();

} // namespace sim::client
