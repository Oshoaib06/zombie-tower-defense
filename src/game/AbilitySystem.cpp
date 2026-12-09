#include "game/AbilitySystem.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>

#include "game/Config.h"
#include "game/Effects.h"
#include "game/Tower.h"
#include "game/Zombie.h"

void AbilitySystem::reset() {
    m_aimingTower = -1;
    m_pending.clear();
}

AbilitySystem::Result AbilitySystem::activate(Tower& tower, std::vector<Zombie>& zombies, Effects& fx) {
    if (!tower.abilityUnlocked()) return Result::Locked;
    if (tower.stunned()) return Result::Stunned;
    if (!tower.abilityReady()) return Result::NotReady;

    switch (tower.def().ability.type) {
        case AbilityType::Adrenaline:
            tower.startAdrenaline(Config::adrenalineDuration);
            tower.startAbilityCooldown();
            fx.upgradeSparkle(tower.position());
            fx.beam(tower.position(), {3.0f, 1.1f, 0.2f}, 0.55f, 3.5f, 0.9f);
            fx.shockwave(tower.position() + glm::vec3(0, 0.1f, 0), 1.8f, {3.0f, 1.1f, 0.2f}, 0.5f);
            fx.light(tower.position() + glm::vec3(0, 1.5f, 0), {5.0f, 2.0f, 0.4f}, 5.0f, 0.6f);
            return Result::Activated;

        case AbilityType::MarkedShot: {
            const int targetId = tower.chooseTarget(zombies);
            auto it = std::find_if(zombies.begin(), zombies.end(), [&](const Zombie& z) { return z.id() == targetId; });
            if (it == zombies.end()) return Result::NoTarget;
            Zombie& z = *it;
            // Small zombies die instantly; Big, Bloater and Boss take heavy damage.
            const bool heavy = z.type() == ZombieType::Big || z.type() == ZombieType::Boss ||
                               z.type() == ZombieType::Bloater;
            const float damage = heavy ? Config::markedShotBigDamage : z.hp() + 1.0f;
            z.takeDamage(damage);

            tower.snapAim(z.chestPosition());  // turn to the target so the shot leaves the barrel
            const glm::vec3 muzzle = tower.muzzlePosition();
            const glm::vec3 hit = z.chestPosition();
            // Bright, long-lived tracer that continues past the target.
            const glm::vec3 beyond = hit + glm::normalize(hit - muzzle) * 6.0f;
            fx.tracer(muzzle, beyond, {6.0f, 4.0f, 1.2f}, 0.12f, 0.6f);
            fx.tracer(muzzle, beyond, {8.0f, 8.0f, 8.0f}, 0.04f, 0.35f);
            fx.muzzleFlash(muzzle, tower.aimDirection(), 2.0f);
            fx.hitSparks(hit, glm::normalize(muzzle - hit));
            // The mark: a red column and collapsing rings on the victim.
            fx.beam(z.position(), {3.5f, 0.3f, 0.15f}, 0.45f * zombieDef(z.type()).scale, 4.0f, 0.8f);
            fx.shockwave(z.position() + glm::vec3(0, 0.1f, 0), 1.6f, {3.5f, 0.3f, 0.15f}, 0.5f);
            fx.light(hit, {6.0f, 4.0f, 1.5f}, 5.0f, 0.3f);
            fx.screenFlash(0.55f);
            fx.shake(0.3f);
            tower.onFired();
            tower.startAbilityCooldown();
            return Result::Activated;
        }

        case AbilityType::GrenadeBarrage:
            m_aimingTower = tower.id();
            return Result::StartedAiming;

        case AbilityType::Payday:
            tower.startAbilityCooldown();
            fx.upgradeSparkle(tower.position());
            fx.coinBurst(tower.position() + glm::vec3(0, 1.3f, 0), 28);
            fx.beam(tower.position(), {2.4f, 1.8f, 0.3f}, 0.55f, 3.5f, 0.9f);
            fx.light(tower.position() + glm::vec3(0, 1.5f, 0), {4.0f, 3.0f, 0.8f}, 5.0f, 0.5f);
            return Result::Activated;

        case AbilityType::RallyCry:
            tower.startRally(Config::rallyDuration);
            tower.startAbilityCooldown();
            fx.shockwave(tower.position(), tower.stats().range, {3.0f, 2.0f, 0.4f}, 0.7f);
            fx.shockwave(tower.position(), tower.stats().range * 0.65f, {3.0f, 2.0f, 0.4f}, 1.0f);
            fx.beam(tower.position(), {3.0f, 2.0f, 0.4f}, 0.65f, 5.0f, 1.2f);
            fx.light(tower.position() + glm::vec3(0, 2.0f, 0), {5.0f, 3.4f, 0.8f}, 8.0f, 0.9f);
            fx.shake(0.2f);
            fx.upgradeSparkle(tower.position());
            return Result::Activated;
    }
    return Result::NotReady;
}

void AbilitySystem::fireGrenades(Tower& tower, const glm::vec3& target) {
    std::uniform_real_distribution<float> angle(0.0f, glm::two_pi<float>());
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const glm::vec3 from = tower.position() + glm::vec3(0, 1.4f, 0);
    for (int i = 0; i < Config::grenadeCount; ++i) {
        // Scatter uniformly inside a disc: radius = R * sqrt(u) avoids clumping at the center.
        const float a = angle(m_rng);
        const float r = Config::grenadeSpread * std::sqrt(unit(m_rng));
        const glm::vec3 t = target + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
        m_pending.push_back({from, t, i * Config::grenadeInterval});
    }
    tower.startAbilityCooldown();
    m_aimingTower = -1;
}

int AbilitySystem::update(float dt, std::vector<Projectile>& projectiles, Effects& fx) {
    int launched = 0;
    for (PendingGrenade& g : m_pending) {
        g.delay -= dt;
        if (g.delay <= 0.0f) {
            Projectile p;
            p.start = g.from;
            p.end = g.target;
            p.duration = Config::grenadeFlightTime;
            p.arcHeight = arcHeight(g.from, g.target);
            ++launched;
            p.damage = Config::grenadeDamage;
            p.radius = Config::grenadeRadius;
            projectiles.push_back(p);
            fx.muzzleFlash(g.from, glm::normalize(g.target - g.from + glm::vec3(0, 3, 0)), 0.8f);
        }
    }
    m_pending.erase(std::remove_if(m_pending.begin(), m_pending.end(),
                                   [](const PendingGrenade& g) { return g.delay <= 0.0f; }),
                    m_pending.end());
    return launched;
}
