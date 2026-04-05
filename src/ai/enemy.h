#pragma once
#include "flight/ship.h"
#include <glm/glm.hpp>

namespace ai {

struct Enemy {
    flight::Ship ship;
    float health     = 100.f;
    float fire_timer = 0.f;   // counts down to next shot
    float fire_rate  = 1.2f;  // seconds between shots
    bool  dead       = false;

    // Steers toward player_pos, shoots when aligned.
    // Returns true if a projectile should be spawned this tick;
    // out_proj_pos / out_proj_vel are set accordingly.
    bool update(float dt,
                const glm::vec3& player_pos,
                glm::vec3& out_proj_pos,
                glm::vec3& out_proj_vel);

    void take_damage(float dmg);
};

} // namespace ai
