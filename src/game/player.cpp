#include "player.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr float WALK_SPEED = 4.3f;
constexpr float JUMP_SPEED = 9.0f;
constexpr float GRAVITY = 32.0f;
constexpr float TERMINAL_VELOCITY = 50.0f;
constexpr float STRIDE = 1.8f;
constexpr float MAX_SUBSTEP = 1.0f / 120.0f;
constexpr float MOUSE_SENSITIVITY = 0.0025f;
} // namespace

void Player::look(float dx, float dy) {
    yaw -= dx * MOUSE_SENSITIVITY;
    pitch -= dy * MOUSE_SENSITIVITY;
    const float limit = glm::radians(89.0f);
    pitch = std::clamp(pitch, -limit, limit);
}

glm::vec3 Player::forward() const {
    return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}

AABB Player::aabb() const {
    const float h = WIDTH / 2.0f;
    return {{pos.x - h, pos.y, pos.z - h}, {pos.x + h, pos.y + HEIGHT, pos.z + h}};
}

uint16_t Player::update(float dt, const Input& input, const World& world) {
    // Wait until the chunk under us has its collision mesh, otherwise we'd fall through the world.
    if (!world.chunk_ready(floor_div(static_cast<int>(std::floor(pos.x)), CHUNK_SIZE),
                           floor_div(static_cast<int>(std::floor(pos.z)), CHUNK_SIZE))) {
        return 0;
    }

    const glm::vec3 flat_forward(-std::sin(yaw), 0.0f, -std::cos(yaw));
    const glm::vec3 right(std::cos(yaw), 0.0f, -std::sin(yaw));
    glm::vec3 wish = flat_forward * input.forward + right * input.strafe;
    if (glm::dot(wish, wish) > 0.0f) wish = glm::normalize(wish);
    vel.x = wish.x * WALK_SPEED;
    vel.z = wish.z * WALK_SPEED;

    if (input.jump && on_ground) {
        vel.y = JUMP_SPEED;
        on_ground = false;
    }

    const int steps = std::max(1, static_cast<int>(std::ceil(dt / MAX_SUBSTEP)));
    const float h = dt / static_cast<float>(steps);
    const glm::vec3 start = pos;
    std::vector<AABB> colliders;

    for (int i = 0; i < steps; ++i) {
        vel.y = std::max(vel.y - GRAVITY * h, -TERMINAL_VELOCITY);
        const glm::vec3 delta = vel * h;

        AABB region = aabb();
        const glm::vec3 pad = glm::abs(delta) + glm::vec3(0.1f);
        region.min -= pad;
        region.max += pad;
        colliders.clear();
        world.collect_colliders(region, colliders);

        on_ground = false;

        // Move one axis at a time and push out of whatever we hit.
        auto move_axis = [&](int axis, float amount) {
            if (amount == 0.0f) return;
            pos[axis] += amount;
            for (const AABB& box : colliders) {
                if (!aabb().overlaps(box)) continue;
                const float size = (axis == 1) ? HEIGHT : WIDTH / 2.0f;
                if (amount > 0.0f) {
                    pos[axis] = box.min[axis] - size;
                } else {
                    pos[axis] = box.max[axis] + (axis == 1 ? 0.0f : WIDTH / 2.0f);
                    if (axis == 1) on_ground = true;
                }
                vel[axis] = 0.0f;
            }
        };
        move_axis(1, delta.y);
        move_axis(0, delta.x);
        move_axis(2, delta.z);
    }

    // Fell out of the world (mined through the floor): back to spawn.
    if (pos.y < -40.0f) {
        pos = {8.5f, 3.0f, 8.5f};
        vel = glm::vec3(0.0f);
        return 0;
    }

    if (on_ground) {
        step_distance += glm::length(glm::vec2(pos.x - start.x, pos.z - start.z));
        if (step_distance >= STRIDE) {
            step_distance = 0.0f;
            return world.type_index_at(static_cast<int>(std::floor(pos.x)),
                                       static_cast<int>(std::floor(pos.y - 0.05f)),
                                       static_cast<int>(std::floor(pos.z)));
        }
    }
    return 0;
}
