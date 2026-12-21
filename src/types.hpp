#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include <glm/glm.hpp>

// Which screen/menu the game is currently in.
enum class GameState {
    MainMenu,
    Game,
};

// World dimensions. Blocks live at integer coordinates, y in [MIN_Y, MAX_Y].
constexpr int CHUNK_SIZE = 16;
constexpr int MIN_Y = 0;
constexpr int MAX_Y = 300;
constexpr int WORLD_HEIGHT = MAX_Y - MIN_Y + 1;
constexpr int RENDER_DISTANCE = 12; // in chunks

// A single block in the world. `block_type` is the `id` of a BlockType
// (see block_types.hpp) and decides what texture is drawn.
struct Block {
    int x = 0;
    int y = 0;
    int z = 0;
    std::string block_type;
};

struct AABB {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};

    bool overlaps(const AABB& o) const {
        return min.x < o.max.x && max.x > o.min.x
            && min.y < o.max.y && max.y > o.min.y
            && min.z < o.max.z && max.z > o.min.z;
    }
};

struct ChunkPos {
    int x = 0;
    int z = 0;
    bool operator==(const ChunkPos&) const = default;
};

struct ChunkPosHash {
    size_t operator()(const ChunkPos& p) const {
        return std::hash<int64_t>()((static_cast<int64_t>(p.x) << 32) ^ static_cast<uint32_t>(p.z));
    }
};

inline int floor_div(int a, int b) {
    int q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

inline int floor_mod(int a, int b) { return a - floor_div(a, b) * b; }
