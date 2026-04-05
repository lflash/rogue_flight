#include "enemy.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>

namespace ai {

bool Enemy::update(float dt,
                   const glm::vec3& player_pos,
                   glm::vec3& out_proj_pos,
                   glm::vec3& out_proj_vel)
{
    if (dead) return false;

    glm::vec3 to_player = player_pos - ship.position;
    float dist = glm::length(to_player);
    if (dist < 0.001f) { ship.update(dt, 0,0,0,0); return false; }

    glm::vec3 dir = to_player / dist;

    // Project desired direction onto local axes to get pitch/yaw error
    float pitch = -glm::dot(ship.up(),    dir); // positive = nose down toward target
    float yaw   =  glm::dot(ship.right(), dir); // positive = nose right toward target

    // Throttle: close in until comfortable engagement range, then hold
    float throttle = (dist > 35.f) ? 1.f : (dist < 20.f ? -0.3f : 0.f);

    ship.update(dt, pitch, yaw, 0.f, throttle);

    // Shoot when nose is pointing close to the player and in range
    float alignment = glm::dot(ship.forward(), dir);
    fire_timer -= dt;
    bool fired = false;
    if (alignment > 0.96f && dist < 120.f && fire_timer <= 0.f) {
        out_proj_pos = ship.position + ship.forward() * 2.5f;
        out_proj_vel = ship.forward() * 90.f + ship.velocity;
        fire_timer   = fire_rate;
        fired        = true;
    }
    return fired;
}

void Enemy::take_damage(float dmg) {
    if (dead) return;
    health -= dmg;
    if (health <= 0.f) dead = true;
}

} // namespace ai
