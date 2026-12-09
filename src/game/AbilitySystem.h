#pragma once

#include <random>
#include <vector>

#include <glm/glm.hpp>

#include "game/Projectile.h"

class Tower;
class Zombie;
class Effects;

// Tower abilities, unlocked by a tier 3 upgrade: Adrenaline (Pistol), Marked Shot
// (Sniper), Grenade Barrage (Assault rifle, needs a ground target picked with the
// mouse), Payday (Bank, the money is paid by Game) and Rally Cry (General).
class AbilitySystem {
public:
    enum class Result { Activated, StartedAiming, NotReady, NoTarget, Locked, Stunned };

    struct PendingGrenade {
        glm::vec3 from;
        glm::vec3 target;
        float delay;
    };

    void reset();

    // Triggers the tower's ability. Grenade Barrage only enters aiming mode;
    // call fireGrenades() once the player clicks the ground.
    Result activate(Tower& tower, std::vector<Zombie>& zombies, Effects& fx);

    bool isAiming() const { return m_aimingTower >= 0; }
    int aimingTowerId() const { return m_aimingTower; }
    void cancelAiming() { m_aimingTower = -1; }

    // Queues the barrage (grenades launch one after another) and starts the cooldown.
    void fireGrenades(Tower& tower, const glm::vec3& target);

    // Launches queued grenades whose delay has passed. Returns how many left.
    int update(float dt, std::vector<Projectile>& projectiles, Effects& fx);
    const std::vector<PendingGrenade>& pending() const { return m_pending; }

    // Height of the throw's arc, shared with the aiming preview.
    static float arcHeight(const glm::vec3& from, const glm::vec3& to) { return 2.5f + glm::length(to - from) * 0.12f; }

private:
    int m_aimingTower = -1;
    std::vector<PendingGrenade> m_pending;
    std::mt19937 m_rng{42};
};
