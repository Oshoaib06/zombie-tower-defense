#pragma once

#include <glm/glm.hpp>

enum class ZombieType { Regular = 0, Fast, Big, Bloater, Screamer, Boss, Count };
constexpr int kZombieTypeCount = static_cast<int>(ZombieType::Count);

// Per-type zombie stats and look. Values live in Config.cpp.
struct ZombieDef {
    const char* name;
    float hp;
    float speed;        // units per second along the path
    int gateDamage;
    int reward;         // money on kill
    float scale;        // uniform model scale
    float widthScale;   // extra X scale (< 1 = slim)
    float hitRadius;    // horizontal radius used for piercing shots and explosions
    glm::vec3 skinColor;
    glm::vec3 shirtColor;
    glm::vec3 pantsColor;
};

const ZombieDef& zombieDef(ZombieType type);
