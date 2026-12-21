#pragma once

#include <glm/glm.hpp>

#include "../types.hpp"
#include "world.hpp"

class Player {
public:
    struct Input {
        float forward = 0.0f; // -1..1
        float strafe = 0.0f;  // -1..1 (right is positive)
        bool jump = false;
    };

    static constexpr float WIDTH = 0.6f;
    static constexpr float HEIGHT = 1.8f;
    static constexpr float EYE_HEIGHT = 1.62f;

    glm::vec3 pos{8.5f, 3.0f, 8.5f}; // feet position (center of the hitbox bottom)
    glm::vec3 vel{0.0f};
    float yaw = 0.0f;   // radians, 0 looks toward -Z
    float pitch = 0.0f; // radians

    void look(float dx_pixels, float dy_pixels);
    glm::vec3 eye() const { return pos + glm::vec3(0.0f, EYE_HEIGHT, 0.0f); }
    glm::vec3 forward() const;
    AABB aabb() const;

    // Returns the block type index that was walked on if a footstep should play, otherwise 0.
    uint16_t update(float dt, const Input& input, const World& world);

private:
    bool on_ground = false;
    float step_distance = 0.0f;
};
