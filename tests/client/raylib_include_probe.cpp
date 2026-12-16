// Audit P2-O compile-fail probe: built only by the client_core_rejects_raylib test, which
// passes when this file fails to compile. game_client_core must not see Raylib's headers.
#include <raylib.h>

int raylib_include_probe() {
    return 0;
}
