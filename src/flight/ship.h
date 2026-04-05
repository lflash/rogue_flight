#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace flight {

// Physical state of the player's ship.
// Orientation is a quaternion; we integrate angular velocity each tick.
// All values in world-space units per second.
struct Ship {
    glm::vec3 position    = {0.f, 0.f, 0.f};
    glm::quat orientation = {1.f, 0.f, 0.f, 0.f}; // identity = nose along +Z

    glm::vec3 velocity    = {0.f, 0.f, 0.f};  // world-space
    glm::vec3 ang_vel     = {0.f, 0.f, 0.f};  // local-space (pitch, yaw, roll) rad/s

    // Tuning
    float thrust_accel  = 18.f;   // m/s² per unit throttle
    float drag          = 0.92f;  // velocity multiplier per tick (flight-assist damping)
    float ang_drag      = 0.85f;  // angular damping per tick
    float pitch_rate    = 1.8f;   // rad/s max
    float yaw_rate      = 1.4f;   // rad/s max
    float roll_rate     = 2.5f;   // rad/s max
    float max_speed     = 40.f;

    // Computed each tick from orientation
    glm::vec3 forward() const { return orientation * glm::vec3(0, 0, 1); }
    glm::vec3 right()   const { return orientation * glm::vec3(1, 0, 0); }
    glm::vec3 up()      const { return orientation * glm::vec3(0, 1, 0); }

    glm::mat4 model_matrix() const;

    // Apply one fixed-step update (dt seconds).
    // input: pitch [-1,1], yaw [-1,1], roll [-1,1], throttle [-1,1]
    void update(float dt, float pitch, float yaw, float roll, float throttle);
};

} // namespace flight
