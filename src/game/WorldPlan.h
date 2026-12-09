#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

// Everything the map agent decides about one map. Map (build grid), World (3D
// scenery) and the lighting all read from this, so they always agree.
// 2D points are (x, z) on the ground.

enum class Biome { Meadow = 0, Autumn, Tundra, Desert, Swamp, Volcanic, Count };
constexpr int kBiomeCount = static_cast<int>(Biome::Count);

enum class Liquid { Water, Ice, Lava, Murk };
enum class Weather { Pollen, Leaves, Snow, Dust, Fireflies, Embers };

struct Blob {
    glm::vec2 center;
    float radius;
};

// A decoration standing inside the playfield: nothing can be built on it.
struct Obstacle {
    enum class Kind { Grove, Rocks, Ruin, Camp, Monument };
    Kind kind;
    glm::vec2 center;
    float radius;
};

struct WorldPlan {
    std::string name;
    Biome biome = Biome::Meadow;
    unsigned seed = 0;

    std::vector<glm::vec2> road;  // corner points; the last one is the gate
    bool flipped = false;         // true: zombies come from the east, gate in the west

    std::vector<glm::vec2> river;  // empty = no river
    float riverWidth = 0.0f;
    std::vector<Blob> ponds;
    std::vector<Obstacle> obstacles;
    Liquid liquid = Liquid::Water;

    // Palette
    glm::vec3 ground{0.3f}, groundAlt{0.3f}, shore{0.4f}, rock{0.4f}, peak{0.8f};
    glm::vec3 liquidShallow{0.2f}, liquidDeep{0.05f};
    glm::vec3 roadTint{1.0f};
    glm::vec3 foliage{0.2f}, foliageAlt{0.3f};
    float mountainHeight = 8.0f;
    float snowLine = 100.0f;  // terrain above this height is drawn with `peak`

    // Mood
    float sunAzimuth = 40.0f, sunElevation = 40.0f;
    glm::vec3 sunColor{1.0f}, ambient{0.3f}, fog{0.7f}, sky{1.0f};
    Weather weather = Weather::Pollen;

    std::vector<std::string> log;  // the agent's reasoning, shown in game

    // Signed distance to the nearest river or pond edge (negative = in it).
    float waterDistance(const glm::vec2& p) const;
};
