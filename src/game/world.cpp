#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "../block_types.hpp"

uint16_t ground_block = block_type_index("grass");

// ---------------------------------------------------------------------------
// ChunkData
// ---------------------------------------------------------------------------

static inline int section_slot(int lx, int y, int lz) {
    return ((y & (SECTION_HEIGHT - 1)) << 8) | (lz << 4) | lx;
}

uint16_t ChunkData::get(int lx, int y, int lz) const {
    const auto& section = sections[y / SECTION_HEIGHT];
    if (!section) return 0;
    return (*section)[section_slot(lx, y, lz)];
}

void ChunkData::set(int lx, int y, int lz, uint16_t value) {
    auto& section = sections[y / SECTION_HEIGHT];
    if (!section) {
        if (value == 0) return;
        section = std::make_unique<Section>(); // zero initialised
    }
    (*section)[section_slot(lx, y, lz)] = value;
}

// ---------------------------------------------------------------------------
// Chunk loading / unloading
// ---------------------------------------------------------------------------

void World::generate_flat(ChunkData& data) const {
    if (ground_block == 0) ground_block = 1; // fall back to the first block in the list
    for (int lz = 0; lz < CHUNK_SIZE; ++lz) {
        for (int lx = 0; lx < CHUNK_SIZE; ++lx) {
            data.set(lx, MIN_Y, lz, ground_block);
        }
    }
}

void World::mark_dirty(const ChunkPos& pos, bool urgent) {
    auto it = loaded.find(pos);
    if (it == loaded.end()) return;
    it->second.dirty = true;
    it->second.urgent = it->second.urgent || urgent;
}

void World::load_chunk(const ChunkPos& pos) {
    Chunk& chunk = loaded.try_emplace(pos).first->second;
    auto saved_it = saved.find(pos);
    if (saved_it != saved.end()) {
        chunk.data = std::move(saved_it->second);
        saved.erase(saved_it);
    } else {
        generate_flat(chunk.data);
    }
    chunk.dirty = true;

    // Neighbours treat unloaded chunks as solid, so now that this one exists they need a rebuild.
    mark_dirty({pos.x + 1, pos.z}, false);
    mark_dirty({pos.x - 1, pos.z}, false);
    mark_dirty({pos.x, pos.z + 1}, false);
    mark_dirty({pos.x, pos.z - 1}, false);
}

World::ChunkMap::iterator World::unload_chunk(ChunkMap::iterator it) {
    Chunk& chunk = it->second;
    if (bgfx::isValid(chunk.vbh)) bgfx::destroy(chunk.vbh);
    if (bgfx::isValid(chunk.ibh)) bgfx::destroy(chunk.ibh);
    if (chunk.data.modified) saved[it->first] = std::move(chunk.data);
    return loaded.erase(it);
}

void World::shutdown() {
    for (auto it = loaded.begin(); it != loaded.end();) it = unload_chunk(it);
}

void World::update_chunks(const glm::vec3& player_pos, int max_loads) {
    const ChunkPos center{
        floor_div(static_cast<int>(std::floor(player_pos.x)), CHUNK_SIZE),
        floor_div(static_cast<int>(std::floor(player_pos.z)), CHUNK_SIZE),
    };

    // Unload with a one chunk margin so walking along the edge doesn't thrash.
    const int unload_r2 = (RENDER_DISTANCE + 1) * (RENDER_DISTANCE + 1);
    for (auto it = loaded.begin(); it != loaded.end();) {
        const int dx = it->first.x - center.x;
        const int dz = it->first.z - center.z;
        if (dx * dx + dz * dz > unload_r2) {
            it = unload_chunk(it);
        } else {
            ++it;
        }
    }

    std::vector<std::pair<int, ChunkPos>> wanted;
    for (int dz = -RENDER_DISTANCE; dz <= RENDER_DISTANCE; ++dz) {
        for (int dx = -RENDER_DISTANCE; dx <= RENDER_DISTANCE; ++dx) {
            const int d2 = dx * dx + dz * dz;
            if (d2 > RENDER_DISTANCE * RENDER_DISTANCE) continue;
            const ChunkPos pos{center.x + dx, center.z + dz};
            if (!loaded.count(pos)) wanted.push_back({d2, pos});
        }
    }
    std::sort(wanted.begin(), wanted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    for (size_t i = 0; i < wanted.size() && static_cast<int>(i) < max_loads; ++i) {
        load_chunk(wanted[i].second);
    }
}

// ---------------------------------------------------------------------------
// Block access
// ---------------------------------------------------------------------------

uint16_t World::type_index_at(int x, int y, int z) const {
    if (y < MIN_Y || y > MAX_Y) return 0;
    auto it = loaded.find({floor_div(x, CHUNK_SIZE), floor_div(z, CHUNK_SIZE)});
    if (it == loaded.end()) return 0;
    return it->second.data.get(floor_mod(x, CHUNK_SIZE), y - MIN_Y, floor_mod(z, CHUNK_SIZE));
}

std::optional<Block> World::get_block(int x, int y, int z) const {
    const BlockType* type = block_type_from_index(type_index_at(x, y, z));
    if (!type) return std::nullopt;
    return Block{x, y, z, type->id};
}

bool World::set_index(int x, int y, int z, uint16_t index) {
    if (y < MIN_Y || y > MAX_Y) return false;
    const ChunkPos cp{floor_div(x, CHUNK_SIZE), floor_div(z, CHUNK_SIZE)};
    auto it = loaded.find(cp);
    if (it == loaded.end()) return false;

    const int lx = floor_mod(x, CHUNK_SIZE);
    const int lz = floor_mod(z, CHUNK_SIZE);
    Chunk& chunk = it->second;
    if (chunk.data.get(lx, y - MIN_Y, lz) == index) return false;

    chunk.data.set(lx, y - MIN_Y, lz, index);
    chunk.data.modified = true;
    chunk.dirty = true;
    chunk.urgent = true;

    // Edits on a chunk border change which faces the neighbouring chunk can see.
    if (lx == 0) mark_dirty({cp.x - 1, cp.z}, true);
    if (lx == CHUNK_SIZE - 1) mark_dirty({cp.x + 1, cp.z}, true);
    if (lz == 0) mark_dirty({cp.x, cp.z - 1}, true);
    if (lz == CHUNK_SIZE - 1) mark_dirty({cp.x, cp.z + 1}, true);
    return true;
}

bool World::set_block(const Block& block) {
    const uint16_t index = block_type_index(block.block_type);
    if (index == 0) return false;
    return set_index(block.x, block.y, block.z, index);
}

bool World::remove_block(int x, int y, int z) { return set_index(x, y, z, 0); }

bool World::chunk_ready(int chunk_x, int chunk_z) const {
    auto it = loaded.find({chunk_x, chunk_z});
    return it != loaded.end() && !it->second.dirty;
}

// ---------------------------------------------------------------------------
// Meshing: one render mesh + one collision mesh per chunk, only exposed faces.
// ---------------------------------------------------------------------------

// Used for face culling. Unloaded chunks count as solid so we don't draw
// faces that point at nothing at the edge of the render distance.
bool World::occludes(int x, int y, int z) const {
    if (y < MIN_Y) return true;
    if (y > MAX_Y) return false;
    auto it = loaded.find({floor_div(x, CHUNK_SIZE), floor_div(z, CHUNK_SIZE)});
    if (it == loaded.end()) return true;
    return it->second.data.get(floor_mod(x, CHUNK_SIZE), y - MIN_Y, floor_mod(z, CHUNK_SIZE)) != 0;
}

namespace {

struct Face {
    int dx, dy, dz;      // neighbour that has to be empty for the face to be visible
    float corners[4][3]; // bottom left, bottom right, top right, top left (seen from outside)
    float shade;         // flat tint so the sides of a block can be told apart (not real lighting)
};

const Face FACES[6] = {
    {1, 0, 0, {{1, 0, 1}, {1, 0, 0}, {1, 1, 0}, {1, 1, 1}}, 0.80f},   // +X
    {-1, 0, 0, {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}}, 0.80f},  // -X
    {0, 1, 0, {{0, 1, 1}, {1, 1, 1}, {1, 1, 0}, {0, 1, 0}}, 1.00f},   // +Y
    {0, -1, 0, {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}, 0.50f},  // -Y
    {0, 0, 1, {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}}, 0.65f},   // +Z
    {0, 0, -1, {{1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {1, 1, 0}}, 0.65f},  // -Z
};

} // namespace

void World::build_mesh(const ChunkPos& pos, Chunk& chunk) {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    chunk.collision.clear();

    for (int s = 0; s < SECTION_COUNT; ++s) {
        const auto& section = chunk.data.sections[s];
        if (!section) continue;

        for (int i = 0; i < SECTION_VOLUME; ++i) {
            const uint16_t type = (*section)[i];
            if (type == 0) continue;

            const int lx = i & 15;
            const int lz = (i >> 4) & 15;
            const int y = MIN_Y + s * SECTION_HEIGHT + (i >> 8);
            if (y > MAX_Y) continue;
            const int wx = pos.x * CHUNK_SIZE + lx;
            const int wz = pos.z * CHUNK_SIZE + lz;

            const UvRect uv = renderer->block_uv(type - 1);
            bool exposed = false;

            for (const Face& face : FACES) {
                if (occludes(wx + face.dx, y + face.dy, wz + face.dz)) continue;
                exposed = true;

                const uint8_t c = static_cast<uint8_t>(face.shade * 255.0f);
                const uint32_t abgr = 0xff000000u | (c << 16) | (c << 8) | c;
                const float us[4] = {uv.u0, uv.u1, uv.u1, uv.u0};
                const float vs[4] = {uv.v1, uv.v1, uv.v0, uv.v0};

                const uint32_t base = static_cast<uint32_t>(vertices.size());
                for (int k = 0; k < 4; ++k) {
                    vertices.push_back({wx + face.corners[k][0], y + face.corners[k][1], wz + face.corners[k][2],
                                        us[k], vs[k], abgr});
                }
                const uint32_t quad[6] = {0, 1, 2, 0, 2, 3};
                for (uint32_t q : quad) indices.push_back(base + q);
            }

            // Blocks buried completely inside other blocks can never be touched, so skip them.
            if (exposed) {
                chunk.collision.push_back({{wx, y, wz}, {wx + 1, y + 1, wz + 1}});
            }
        }
    }

    if (bgfx::isValid(chunk.vbh)) bgfx::destroy(chunk.vbh);
    if (bgfx::isValid(chunk.ibh)) bgfx::destroy(chunk.ibh);
    chunk.vbh = BGFX_INVALID_HANDLE;
    chunk.ibh = BGFX_INVALID_HANDLE;

    if (!vertices.empty()) {
        chunk.vbh = bgfx::createVertexBuffer(
            bgfx::copy(vertices.data(), static_cast<uint32_t>(vertices.size() * sizeof(Vertex))), Vertex::layout);
        chunk.ibh = bgfx::createIndexBuffer(
            bgfx::copy(indices.data(), static_cast<uint32_t>(indices.size() * sizeof(uint32_t))),
            BGFX_BUFFER_INDEX32);
    }
    chunk.dirty = false;
    chunk.urgent = false;
}

void World::update_meshes(int max_background_meshes) {
    int budget = max_background_meshes;
    for (auto& [pos, chunk] : loaded) {
        if (!chunk.dirty) continue;
        if (chunk.urgent) {
            build_mesh(pos, chunk);
        } else if (budget > 0) {
            build_mesh(pos, chunk);
            --budget;
        }
    }
}

void World::draw(Renderer& r) const {
    for (const auto& [pos, chunk] : loaded) {
        if (bgfx::isValid(chunk.vbh)) r.draw_mesh(chunk.vbh, chunk.ibh);
    }
}

// ---------------------------------------------------------------------------
// Collision + raycasting
// ---------------------------------------------------------------------------

void World::collect_colliders(const AABB& region, std::vector<AABB>& out) const {
    const int cx0 = floor_div(static_cast<int>(std::floor(region.min.x)), CHUNK_SIZE);
    const int cx1 = floor_div(static_cast<int>(std::floor(region.max.x)), CHUNK_SIZE);
    const int cz0 = floor_div(static_cast<int>(std::floor(region.min.z)), CHUNK_SIZE);
    const int cz1 = floor_div(static_cast<int>(std::floor(region.max.z)), CHUNK_SIZE);

    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            auto it = loaded.find({cx, cz});
            if (it == loaded.end()) continue;
            for (const AABB& box : it->second.collision) {
                if (region.overlaps(box)) out.push_back(box);
            }
        }
    }
}

// Voxel traversal (Amanatides & Woo): walks the grid cells the ray passes through.
RayHit World::raycast(const glm::vec3& origin, const glm::vec3& dir, float max_distance) const {
    RayHit result;
    int pos[3] = {static_cast<int>(std::floor(origin.x)), static_cast<int>(std::floor(origin.y)),
                  static_cast<int>(std::floor(origin.z))};
    const float o[3] = {origin.x, origin.y, origin.z};
    const float d[3] = {dir.x, dir.y, dir.z};
    const float inf = std::numeric_limits<float>::infinity();

    int step[3];
    float t_max[3];
    float t_delta[3];
    for (int a = 0; a < 3; ++a) {
        if (d[a] > 0.0f) {
            step[a] = 1;
            t_delta[a] = 1.0f / d[a];
            t_max[a] = (pos[a] + 1 - o[a]) * t_delta[a];
        } else if (d[a] < 0.0f) {
            step[a] = -1;
            t_delta[a] = -1.0f / d[a];
            t_max[a] = (o[a] - pos[a]) * t_delta[a];
        } else {
            step[a] = 0;
            t_delta[a] = inf;
            t_max[a] = inf;
        }
    }

    int normal[3] = {0, 0, 0};
    float t = 0.0f;
    while (t <= max_distance) {
        if (type_index_at(pos[0], pos[1], pos[2]) != 0) {
            result.hit = true;
            result.x = pos[0];
            result.y = pos[1];
            result.z = pos[2];
            result.nx = normal[0];
            result.ny = normal[1];
            result.nz = normal[2];
            return result;
        }
        int axis = 0;
        if (t_max[1] < t_max[axis]) axis = 1;
        if (t_max[2] < t_max[axis]) axis = 2;
        t = t_max[axis];
        t_max[axis] += t_delta[axis];
        pos[axis] += step[axis];
        normal[0] = normal[1] = normal[2] = 0;
        normal[axis] = -step[axis];
    }
    return result;
}
