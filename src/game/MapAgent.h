#pragma once

#include <random>

#include "game/WorldPlan.h"

// A goal-driven agent that designs each map. It works in steps, and after each
// one checks its own result and repairs or rejects it:
//
//   1. Observe  - look at the previous map, so the next one is different.
//   2. Theme    - choose a biome, then derive palette, light, weather and name.
//   3. Road     - propose many roads, score them, then keep improving the best
//                 ones by moving corners (a hill-climbing search).
//   4. Water    - try rivers and lakes; keep only ones the road can cross
//                 sensibly (short bridges, no road running along the water).
//   5. Features - place obstacles where they don't ruin the good tower spots.
//   6. Verify   - make sure enough building room is left.
//
// It runs locally (no network) and every decision is written to WorldPlan::log.
class MapAgent {
public:
    explicit MapAgent(unsigned seed) : m_rng(seed) {}

    WorldPlan design(const WorldPlan* previous);

private:
    float random(float a, float b);
    int randomInt(int a, int b);
    bool chance(float p) { return random(0.0f, 1.0f) < p; }

    void chooseTheme(WorldPlan& plan, const WorldPlan* previous);
    void designRoad(WorldPlan& plan, const WorldPlan* previous);
    void designWater(WorldPlan& plan);
    void placeObstacles(WorldPlan& plan);
    void verify(WorldPlan& plan);

    std::vector<glm::vec2> proposeRoad();
    void mutateRoad(std::vector<glm::vec2>& road);

    std::mt19937 m_rng;
    std::vector<Biome> m_visited;  // biomes already used, avoided until all were seen
};
