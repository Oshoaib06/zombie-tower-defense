#include "game/WaveSpawner.h"

#include "game/Config.h"

int WaveSpawner::totalWaves() const { return static_cast<int>(Config::waves.size()); }

void WaveSpawner::reset() {
    m_currentWave = 0;
    m_spawning = false;
    m_waveTime = 0.0f;
    m_groups.clear();
}

int WaveSpawner::waveSize() const {
    if (m_currentWave <= 0) return 0;
    int n = 0;
    for (const Config::SpawnGroup& g : Config::waves[static_cast<size_t>(m_currentWave - 1)].groups) n += g.count;
    return n;
}

int WaveSpawner::pending() const {
    if (!m_spawning) return 0;
    int n = waveSize();
    for (const GroupState& g : m_groups) n -= g.spawned;
    return n;
}

bool WaveSpawner::startNextWave() {
    if (!canStartNextWave()) return false;
    ++m_currentWave;
    m_spawning = true;
    m_waveTime = 0.0f;
    const Config::WaveDef& wave = Config::waves[static_cast<size_t>(m_currentWave - 1)];
    m_groups.assign(wave.groups.size(), GroupState{});
    return true;
}

void WaveSpawner::update(float dt, const SpawnFn& spawn) {
    if (!m_spawning) return;
    m_waveTime += dt;

    const Config::WaveDef& wave = Config::waves[static_cast<size_t>(m_currentWave - 1)];
    bool anyLeft = false;
    for (size_t g = 0; g < wave.groups.size(); ++g) {
        const Config::SpawnGroup& group = wave.groups[g];
        GroupState& state = m_groups[g];
        if (state.spawned >= group.count) continue;
        anyLeft = true;
        if (m_waveTime < group.delay) continue;

        state.timer -= dt;
        // A while-loop (not if) keeps the timing right even when dt > interval.
        while (state.timer <= 0.0f && state.spawned < group.count) {
            spawn(group.type, wave.hpMultiplier, m_currentWave);
            ++state.spawned;
            state.timer += group.interval;
        }
    }
    if (!anyLeft) m_spawning = false;
}
