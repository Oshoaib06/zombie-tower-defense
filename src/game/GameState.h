#pragma once

#include "game/Economy.h"

enum class Screen { MainMenu, Playing, Paused, Won, Lost };

// High-level match state (gate HP lives in Gate, wave progress in WaveSpawner).
struct GameState {
    Screen screen = Screen::MainMenu;
    Economy economy;
    int kills = 0;
    int leaked = 0;  // zombies that reached the gate
};
