#pragma once
#include <glm/glm.hpp>

namespace combat {

struct Projectile {
    glm::vec3 position    = {};
    glm::vec3 velocity    = {};    // world-space m/s
    float     lifetime    = 0.f;  // seconds remaining
    float     damage      = 25.f;
    bool      active      = false;
    bool      from_player = true;
};

class ProjectilePool {
public:
    static constexpr int MAX = 128;

    void fire(glm::vec3 pos, glm::vec3 vel, float lifetime,
              float damage, bool from_player);
    void update(float dt);

    Projectile*       begin()       { return m_pool; }
    Projectile*       end()         { return m_pool + MAX; }
    const Projectile* begin() const { return m_pool; }
    const Projectile* end()   const { return m_pool + MAX; }

private:
    Projectile m_pool[MAX] = {};
};

} // namespace combat
