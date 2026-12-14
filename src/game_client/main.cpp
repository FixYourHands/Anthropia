#include "game_client/app/observer_app.hpp"
#include "game_client/render/raylib_render_backend.hpp"

#include <memory>

int main() {
    auto backend{std::make_unique<sim::client::RaylibRenderBackend>()};
    sim::client::ObserverApp app{std::move(backend)};
    return app.run();
}
