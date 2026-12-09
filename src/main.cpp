#include <cstdio>
#include <exception>

#include "game/Game.h"

int main() {
    try {
        Game game;
        game.run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Fatal error: %s\n", e.what());
        return 1;
    }
    return 0;
}
