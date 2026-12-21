#pragma once

#include <array>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include <bgfx/bgfx.h>
#include <glm/glm.hpp>

#include "../renderer.hpp"
#include "../types.hpp"

constexpr int SECTION_HEIGHT = 16;
constexpr int SECTION_COUNT = (WORLD_HEIGHT + SECTION_HEIGHT - 1) / SECTION_HEIGHT;
constexpr int SECTION_VOLUME = CHUNK_SIZE * CHUNK_SIZE * SECTION_HEIGHT;

// The block data of one 16 x 301 x 16 chunk. Stored as 16 tall sections that only
// exist once something is in them, so a flat world costs almost no memory.
// Each entry is 0 (air) or (index in BLOCK_TYPES) + 1.
struct ChunkData {
    using Section = std::array<uint16_t, SECTION_VOLUME>;
    std::array<std::unique_ptr<Section>, SECTION_COUNT> sections;
    bool modified = false; // changed by the player, so it must survive unloading

    uint16_t get(int lx, int y, int lz) const;
    void set(int lx, int y, int lz, uint16_t value);
};

// A loaded chunk: its blocks plus the render mesh and collision mesh built from them.
struct Chunk {
    ChunkData data;

    bgfx::VertexBufferHandle vbh = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle ibh = BGFX_INVALID_HANDLE;
    std::vector<AABB> collision; // one box per block that has an exposed side

    bool dirty = true;   // mesh needs rebuilding
    bool urgent = false; // rebuild this frame no matter the budget (player edit)
};

struct RayHit {
    bool hit = false;
    int x = 0, y = 0, z = 0;    // block that was hit
    int nx = 0, ny = 0, nz = 0; // normal of the face that was hit (points to where a block would be placed)
};

class World {
public:
    void init(const Renderer* renderer) { this->renderer = renderer; }
    void shutdown();

    // Loads chunks near the player (up to max_loads) and unloads far ones.
    void update_chunks(const glm::vec3& player_pos, int max_loads);
    // Rebuilds meshes. Chunks edited by the player always rebuild immediately,
    // other dirty chunks use max_background_meshes per call.
    void update_meshes(int max_background_meshes);
    void draw(Renderer& renderer) const;

    // 0 = air (or chunk not loaded), otherwise index in BLOCK_TYPES + 1
    uint16_t type_index_at(int x, int y, int z) const;
    std::optional<Block> get_block(int x, int y, int z) const;
    bool set_block(const Block& block);
    bool remove_block(int x, int y, int z);

    bool chunk_ready(int chunk_x, int chunk_z) const;
    void collect_colliders(const AABB& region, std::vector<AABB>& out) const;
    RayHit raycast(const glm::vec3& origin, const glm::vec3& direction, float max_distance) const;

    size_t loaded_chunk_count() const { return loaded.size(); }

private:
    using ChunkMap = std::unordered_map<ChunkPos, Chunk, ChunkPosHash>;

    bool set_index(int x, int y, int z, uint16_t index);
    void load_chunk(const ChunkPos& pos);
    ChunkMap::iterator unload_chunk(ChunkMap::iterator it);
    void mark_dirty(const ChunkPos& pos, bool urgent);
    void build_mesh(const ChunkPos& pos, Chunk& chunk);
    bool occludes(int x, int y, int z) const;
    void generate_flat(ChunkData& data) const;

    const Renderer* renderer = nullptr;
    ChunkMap loaded;
    // Chunks the player changed, kept after they unload so builds are still there when you return.
    std::unordered_map<ChunkPos, ChunkData, ChunkPosHash> saved;
};
