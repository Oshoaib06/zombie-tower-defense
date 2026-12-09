#include "game/ZombieTypes.h"

#include "game/Config.h"

const ZombieDef& zombieDef(ZombieType type) { return Config::zombies[static_cast<int>(type)]; }
