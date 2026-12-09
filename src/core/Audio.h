#pragma once

#include <memory>
#include <string>

// Every sound effect. The files, levels and repeat limits are listed in the
// table in Audio.cpp (same order); tools/gen_sounds.py synthesizes the files.
enum class Sound {
    // Interface
    UiHover, UiClick, UiBack, Denied, Select,
    // Money and building
    Place, Upgrade, UpgradeMax, Sell, Coin,
    // Combat
    ShotPistol, ShotSniper, ShotRifle, Explosion,
    // Zombies
    ZombieHit, ZombieDeath, ZombieGroan, BigStep, BloaterBurst, Scream, BossRoar, BossSummon, BossDeath,
    // Abilities
    AimStart, GrenadeThrow, Adrenaline, MarkedShot, Payday, Rally, Stun, AbilityReady,
    // Game events
    GateHit, GateCollapse, WaveStart, BossWave, WaveClear, MapTravel, Victory, Defeat,
    Count
};

// Sound effects via miniaudio. Each sound has a few preloaded "voices" so it
// can overlap with itself, picks between recorded variants, varies its pitch a
// little, and is rate-limited; heavy gunfire is turned down automatically so 20
// rifles don't turn into noise. If no audio device is available the game runs
// silently.
class Audio {
public:
    explicit Audio(const std::string& soundDir);
    ~Audio();

    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    // pan: -1 = left ... 1 = right. pitch multiplies the playback speed.
    void play(Sound sound, float volume = 1.0f, float pan = 0.0f, float pitch = 1.0f);
    void update(float dt);  // advances the rate limiter
    void setMasterVolume(float v);
    void setSfxVolume(float v) { m_sfxVolume = v; }
    bool available() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    float m_sfxVolume = 1.0f;
};
