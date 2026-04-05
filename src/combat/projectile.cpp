#include "projectile.h"

namespace combat {

void ProjectilePool::fire(glm::vec3 pos, glm::vec3 vel, float lifetime,
                           float damage, bool from_player) {
    for (auto& p : m_pool) {
        if (!p.active) {
            p.position    = pos;
            p.velocity    = vel;
            p.lifetime    = lifetime;
            p.damage      = damage;
            p.from_player = from_player;
            p.active      = true;
            return;
        }
    }
    // Pool exhausted — silently drop (rare at MAX=128)
}

void ProjectilePool::update(float dt) {
    for (auto& p : m_pool) {
        if (!p.active) continue;
        p.lifetime -= dt;
        if (p.lifetime <= 0.f) { p.active = false; continue; }
        p.position += p.velocity * dt;
    }
}

} // namespace combat
