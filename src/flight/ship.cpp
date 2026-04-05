#include "ship.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>

namespace flight {

glm::mat4 Ship::model_matrix() const {
    glm::mat4 t = glm::translate(glm::mat4(1.f), position);
    glm::mat4 r = glm::mat4_cast(orientation);
    return t * r;
}

void Ship::update(float dt, float pitch, float yaw, float roll, float throttle) {
    // Apply rotational inputs in local space
    ang_vel.x += pitch    * pitch_rate * dt;
    ang_vel.y += yaw      * yaw_rate   * dt;
    ang_vel.z += roll     * roll_rate  * dt;

    // Angular damping (flight-assist)
    ang_vel *= ang_drag;

    // Integrate orientation
    if (glm::length(ang_vel) > 1e-6f) {
        glm::quat delta = glm::angleAxis(glm::length(ang_vel) * dt,
                                         glm::normalize(ang_vel));
        orientation = glm::normalize(orientation * delta);
    }

    // Thrust along local forward axis
    if (std::abs(throttle) > 0.01f)
        velocity += forward() * (throttle * thrust_accel * dt);

    // Speed cap
    float spd = glm::length(velocity);
    if (spd > max_speed)
        velocity = velocity / spd * max_speed;

    // Velocity damping (flight-assist)
    velocity *= drag;

    // Integrate position
    position += velocity * dt;
}

} // namespace flight
