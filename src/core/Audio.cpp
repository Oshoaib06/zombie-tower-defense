#include "core/Audio.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

// miniaudio is a single-header library; this file compiles its implementation.
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace {
struct SoundSpec {
    const char* file;
    int variants;       // > 1: files are file1.wav, file2.wav, ...
    float volume;       // level in the mix
    float pitchJitter;  // random +/- playback speed
    float minInterval;  // seconds before the same sound may start again
    int voices;         // copies of each variant that can overlap
    bool combat;        // turned down while a lot of fighting is going on
};

// Same order as enum Sound.
const SoundSpec kSounds[] = {
    {"ui_hover", 1, 0.30f, 0.02f, 0.03f, 3, false},
    {"ui_click", 1, 0.55f, 0.02f, 0.03f, 3, false},
    {"ui_back", 1, 0.55f, 0.0f, 0.05f, 2, false},
    {"denied", 1, 0.55f, 0.0f, 0.18f, 2, false},
    {"select", 1, 0.55f, 0.02f, 0.04f, 3, false},

    {"place", 1, 0.80f, 0.04f, 0.05f, 3, false},
    {"upgrade", 1, 0.65f, 0.02f, 0.06f, 3, false},
    {"upgrade_max", 1, 0.75f, 0.0f, 0.1f, 2, false},
    {"sell", 1, 0.65f, 0.03f, 0.08f, 3, false},
    {"coin", 1, 0.30f, 0.06f, 0.16f, 3, false},

    {"shot_pistol", 2, 0.34f, 0.07f, 0.065f, 3, true},
    {"shot_sniper", 1, 0.55f, 0.05f, 0.12f, 3, true},
    {"shot_rifle", 3, 0.26f, 0.08f, 0.06f, 3, true},
    {"explosion", 2, 0.75f, 0.08f, 0.09f, 3, false},

    {"zombie_hit", 3, 0.20f, 0.12f, 0.07f, 2, true},
    {"zombie_death", 3, 0.42f, 0.10f, 0.08f, 2, true},
    {"zombie_groan", 4, 0.34f, 0.10f, 0.5f, 1, false},
    {"big_step", 1, 0.42f, 0.10f, 0.2f, 2, false},
    {"bloater_burst", 1, 0.65f, 0.08f, 0.12f, 2, false},
    {"scream", 1, 0.55f, 0.07f, 0.4f, 2, false},
    {"boss_roar", 1, 0.90f, 0.04f, 0.5f, 2, false},
    {"boss_summon", 1, 0.70f, 0.05f, 0.4f, 2, false},
    {"boss_death", 1, 0.95f, 0.0f, 0.3f, 2, false},

    {"aim_start", 1, 0.70f, 0.0f, 0.1f, 2, false},
    {"grenade_throw", 1, 0.55f, 0.08f, 0.08f, 5, false},
    {"adrenaline", 1, 0.75f, 0.03f, 0.1f, 3, false},
    {"marked_shot", 1, 0.85f, 0.02f, 0.1f, 3, false},
    {"payday", 1, 0.75f, 0.02f, 0.1f, 2, false},
    {"rally", 1, 0.80f, 0.02f, 0.2f, 2, false},
    {"stun", 1, 0.45f, 0.06f, 0.35f, 2, false},
    {"ability_ready", 1, 0.45f, 0.0f, 0.4f, 2, false},

    {"gate_hit", 2, 0.65f, 0.07f, 0.12f, 3, false},
    {"gate_collapse", 1, 1.0f, 0.0f, 1.0f, 1, false},
    {"wave_start", 1, 0.60f, 0.0f, 0.3f, 2, false},
    {"boss_wave", 1, 0.85f, 0.0f, 0.5f, 2, false},
    {"wave_clear", 1, 0.55f, 0.0f, 0.3f, 2, false},
    {"map_travel", 1, 0.70f, 0.0f, 0.5f, 1, false},
    {"victory", 1, 0.85f, 0.0f, 1.0f, 1, false},
    {"defeat", 1, 0.80f, 0.0f, 1.0f, 1, false},
};
static_assert(sizeof(kSounds) / sizeof(kSounds[0]) == static_cast<size_t>(Sound::Count), "one entry per Sound");

constexpr float kHeadroom = 0.85f;  // keeps stacked sounds from clipping
}  // namespace

struct Audio::Impl {
    ma_engine engine{};
    bool ok = false;

    struct Variant {
        std::vector<std::unique_ptr<ma_sound>> voices;
        size_t next = 0;
    };
    struct Entry {
        std::vector<Variant> variants;
        size_t last = 0;
        float cooldown = 0.0f;
    };
    std::vector<Entry> sounds;
    float heat = 0.0f;  // rises with every combat sound, cools quickly
    std::mt19937 rng{7};
};

Audio::Audio(const std::string& soundDir) : m_impl(std::make_unique<Impl>()) {
    if (ma_engine_init(nullptr, &m_impl->engine) != MA_SUCCESS) {
        std::fprintf(stderr, "[Audio] no audio device, sound disabled\n");
        return;
    }
    m_impl->ok = true;

    m_impl->sounds.resize(static_cast<size_t>(Sound::Count));
    for (size_t i = 0; i < m_impl->sounds.size(); ++i) {
        const SoundSpec& spec = kSounds[i];
        Impl::Entry& e = m_impl->sounds[i];
        for (int v = 0; v < spec.variants; ++v) {
            const std::string path = soundDir + spec.file + (spec.variants > 1 ? std::to_string(v + 1) : "") + ".wav";
            Impl::Variant variant;
            for (int c = 0; c < spec.voices; ++c) {
                auto sound = std::make_unique<ma_sound>();
                // DECODE: decompress once into memory; the resource manager shares
                // the decoded data between all voices of the same file.
                if (ma_sound_init_from_file(&m_impl->engine, path.c_str(), MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION,
                                            nullptr, nullptr, sound.get()) != MA_SUCCESS) {
                    std::fprintf(stderr, "[Audio] could not load %s\n", path.c_str());
                    break;
                }
                variant.voices.push_back(std::move(sound));
            }
            if (!variant.voices.empty()) e.variants.push_back(std::move(variant));
        }
    }
}

Audio::~Audio() {
    if (!m_impl->ok) return;
    for (auto& e : m_impl->sounds)
        for (auto& variant : e.variants)
            for (auto& v : variant.voices) ma_sound_uninit(v.get());
    ma_engine_uninit(&m_impl->engine);
}

bool Audio::available() const { return m_impl->ok; }

void Audio::play(Sound sound, float volume, float pan, float pitch) {
    if (!m_impl->ok) return;
    const SoundSpec& spec = kSounds[static_cast<size_t>(sound)];
    Impl::Entry& e = m_impl->sounds[static_cast<size_t>(sound)];
    if (e.variants.empty() || e.cooldown > 0.0f) return;
    e.cooldown = spec.minInterval;

    std::uniform_real_distribution<float> jitter(1.0f - spec.pitchJitter, 1.0f + spec.pitchJitter);
    // Never the same variant twice in a row.
    size_t pick = 0;
    if (e.variants.size() > 1) {
        pick = std::uniform_int_distribution<size_t>(0, e.variants.size() - 2)(m_impl->rng);
        if (pick >= e.last) ++pick;
    }
    e.last = pick;

    float level = spec.volume * volume * m_sfxVolume;
    if (spec.combat) {
        level /= 1.0f + 0.07f * m_impl->heat;
        m_impl->heat += 1.0f;
    }

    // Round-robin voices; if the chosen one is still playing it gets restarted.
    Impl::Variant& variant = e.variants[pick];
    ma_sound* v = variant.voices[variant.next].get();
    variant.next = (variant.next + 1) % variant.voices.size();
    ma_sound_set_volume(v, level);
    ma_sound_set_pan(v, std::clamp(pan, -1.0f, 1.0f));
    ma_sound_set_pitch(v, pitch * jitter(m_impl->rng));
    ma_sound_seek_to_pcm_frame(v, 0);
    ma_sound_start(v);
}

void Audio::update(float dt) {
    for (auto& e : m_impl->sounds) e.cooldown -= dt;
    m_impl->heat *= std::exp(-dt * 6.0f);
}

void Audio::setMasterVolume(float v) {
    if (m_impl->ok) ma_engine_set_volume(&m_impl->engine, v * kHeadroom);
}
