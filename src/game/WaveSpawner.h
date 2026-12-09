#pragma once

#include <functional>
#include <vector>

#include "game/ZombieTypes.h"

// Spawns zombies over time following the wave table in Config.
// One wave spawns at a time; the next can start once the current one has
// finished spawning (its zombies may still be walking).
class WaveSpawner {
public:
    using SpawnFn = std::function<void(ZombieType type, float hpMultiplier, int wave)>;

    void reset();
    // Debug: jump so that `wave` counts as the last wave already sent.
    void skipTo(int wave) {
        m_currentWave = wave;
        m_spawning = false;
    }

    // Starts the next wave. Returns false if spawning is in progress or no waves remain.
    bool startNextWave();
    void update(float dt, const SpawnFn& spawn);

    bool isSpawning() const { return m_spawning; }
    int waveSize() const;  // zombies the current wave brings in total
    int pending() const;   // of those, not spawned yet
    bool canStartNextWave() const { return !m_spawning && m_currentWave < totalWaves(); }
    bool allWavesStarted() const { return m_currentWave >= totalWaves(); }
    int currentWave() const { return m_currentWave; }  // 1-based; 0 before the first wave
    int totalWaves() const;

    // True once wave `wave` (1-based) has spawned all of its zombies.
    bool waveFinishedSpawning(int wave) const {
        return wave < m_currentWave || (wave == m_currentWave && !m_spawning);
    }

private:
    struct GroupState {
        int spawned = 0;
        float timer = 0.0f;  // counts down to the next spawn
    };

    int m_currentWave = 0;
    bool m_spawning = false;
    float m_waveTime = 0.0f;
    std::vector<GroupState> m_groups;
};
