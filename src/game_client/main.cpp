#include "game_client/app/observer_app.hpp"
#include "game_client/render/raylib_backend_factory.hpp"

int main() {
    sim::client::ObserverApp app{sim::client::make_raylib_render_backend()};
    return app.run();
}
