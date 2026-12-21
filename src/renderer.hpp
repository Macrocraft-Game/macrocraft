#pragma once

#include <vector>

#include <bgfx/bgfx.h>
#include <glm/glm.hpp>

struct Vertex {
    float x, y, z;
    float u, v;
    uint32_t abgr;

    static bgfx::VertexLayout layout;
    static void init();
};

struct UvRect {
    float u0, v0, u1, v1;
};

// Owns the shader program, the block texture atlas and does all the draw calls.
// View 0 = 3D world, view 1 = 2D UI (pixel coordinates, origin top left).
class Renderer {
public:
    bool init();
    void shutdown();

    void begin_frame(int width, int height);
    void set_camera(const glm::mat4& view, float fov_degrees);

    // index = position in BLOCK_TYPES
    UvRect block_uv(size_t block_type_list_index) const;

    void draw_mesh(bgfx::VertexBufferHandle vbh, bgfx::IndexBufferHandle ibh);
    void draw_block_outline(int x, int y, int z);

    void ui_rect(float x, float y, float w, float h, uint32_t abgr);
    void ui_block_icon(float x, float y, float size, size_t block_type_list_index);

private:
    void ui_quad(float x, float y, float w, float h, const UvRect& uv, bgfx::TextureHandle tex, uint32_t abgr);
    bool build_atlas();

    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle atlas = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle white = BGFX_INVALID_HANDLE;
    std::vector<UvRect> uvs;
    int width = 1;
    int height = 1;
};
