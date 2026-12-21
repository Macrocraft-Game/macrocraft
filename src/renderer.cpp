#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "renderer.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include <glm/gtc/matrix_transform.hpp>

#include "block_types.hpp"
#include "funcs.hpp"

namespace {

constexpr int VIEW_WORLD = 0;
constexpr int VIEW_UI = 1;

// Every block texture is resampled to this size inside the atlas.
constexpr int ATLAS_TILE = 16;

constexpr uint64_t STATE_WORLD = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z
                               | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_MSAA;
constexpr uint64_t STATE_LINES = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z
                               | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_PT_LINES;
constexpr uint64_t STATE_UI = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_ALPHA;

const char* shader_dir_for_renderer() {
    switch (bgfx::getRendererType()) {
        case bgfx::RendererType::Direct3D11:
        case bgfx::RendererType::Direct3D12: return "dx11";
        case bgfx::RendererType::Metal: return "metal";
        case bgfx::RendererType::Vulkan: return "spirv";
        case bgfx::RendererType::OpenGLES: return "essl";
        default: return "glsl";
    }
}

bgfx::ShaderHandle load_shader(const std::string& name) {
    const std::string dir = std::string("./Resources/shaders/") + shader_dir_for_renderer() + "/";
    // Depending on the bgfx.cmake version the output is name.bin or name.sc.bin
    for (const char* suffix : {".bin", ".sc.bin"}) {
        std::vector<uint8_t> bytes = read_file_bytes(dir + name + suffix);
        if (!bytes.empty()) {
            return bgfx::createShader(bgfx::copy(bytes.data(), static_cast<uint32_t>(bytes.size())));
        }
    }
    std::fprintf(stderr, "Could not find compiled shader %s in %s\n", name.c_str(), dir.c_str());
    return BGFX_INVALID_HANDLE;
}

// Loads a png and resamples (nearest neighbour) to ATLAS_TILE x ATLAS_TILE RGBA.
// Missing files become a magenta/black checkerboard so it's obvious what's wrong.
std::vector<uint8_t> load_tile(const std::string& path) {
    std::vector<uint8_t> tile(ATLAS_TILE * ATLAS_TILE * 4);
    int w = 0, h = 0, channels = 0;
    stbi_uc* data = stbi_load(path.c_str(), &w, &h, &channels, 4);
    if (!data) {
        std::fprintf(stderr, "Could not load texture %s\n", path.c_str());
        for (int y = 0; y < ATLAS_TILE; ++y) {
            for (int x = 0; x < ATLAS_TILE; ++x) {
                bool magenta = ((x / 4) + (y / 4)) % 2 == 0;
                uint8_t* p = &tile[(y * ATLAS_TILE + x) * 4];
                p[0] = magenta ? 255 : 0;
                p[1] = 0;
                p[2] = magenta ? 255 : 0;
                p[3] = 255;
            }
        }
        return tile;
    }
    for (int y = 0; y < ATLAS_TILE; ++y) {
        for (int x = 0; x < ATLAS_TILE; ++x) {
            int sx = x * w / ATLAS_TILE;
            int sy = y * h / ATLAS_TILE;
            std::memcpy(&tile[(y * ATLAS_TILE + x) * 4], &data[(sy * w + sx) * 4], 4);
        }
    }
    stbi_image_free(data);
    return tile;
}

uint32_t pack_color(float r, float g, float b, float a) {
    auto c = [](float f) { return static_cast<uint32_t>(std::fmin(std::fmax(f, 0.0f), 1.0f) * 255.0f); };
    return (c(a) << 24) | (c(b) << 16) | (c(g) << 8) | c(r);
}

} // namespace

bgfx::VertexLayout Vertex::layout;

void Vertex::init() {
    layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();
}

bool Renderer::init() {
    Vertex::init();

    bgfx::ShaderHandle vs = load_shader("vs_block");
    bgfx::ShaderHandle fs = load_shader("fs_block");
    if (!bgfx::isValid(vs) || !bgfx::isValid(fs)) return false;
    program = bgfx::createProgram(vs, fs, true);
    sampler = bgfx::createUniform("s_texColor", bgfx::UniformType::Sampler);

    const uint32_t flags = BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT
                         | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    const uint8_t white_pixel[4] = {255, 255, 255, 255};
    white = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, flags,
                                  bgfx::copy(white_pixel, sizeof(white_pixel)));

    return build_atlas();
}

// Packs every texture in BLOCK_TYPES into one atlas so a whole chunk can be one mesh.
bool Renderer::build_atlas() {
    const size_t count = BLOCK_TYPES.size();
    const int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
    const int rows = static_cast<int>((count + cols - 1) / cols);
    const int atlas_w = cols * ATLAS_TILE;
    const int atlas_h = rows * ATLAS_TILE;
    std::vector<uint8_t> pixels(static_cast<size_t>(atlas_w) * atlas_h * 4, 0);

    uvs.clear();
    const float inset = 0.02f; // fraction of a texel, avoids bleeding between tiles
    for (size_t i = 0; i < count; ++i) {
        const int col = static_cast<int>(i) % cols;
        const int row = static_cast<int>(i) / cols;
        std::vector<uint8_t> tile = load_tile(BLOCK_TYPES[i].texture);
        for (int y = 0; y < ATLAS_TILE; ++y) {
            std::memcpy(&pixels[(static_cast<size_t>(row * ATLAS_TILE + y) * atlas_w + col * ATLAS_TILE) * 4],
                        &tile[static_cast<size_t>(y) * ATLAS_TILE * 4], ATLAS_TILE * 4);
        }
        uvs.push_back({
            (col * ATLAS_TILE + inset) / atlas_w,
            (row * ATLAS_TILE + inset) / atlas_h,
            ((col + 1) * ATLAS_TILE - inset) / atlas_w,
            ((row + 1) * ATLAS_TILE - inset) / atlas_h,
        });
    }

    const uint32_t flags = BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT
                         | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    atlas = bgfx::createTexture2D(static_cast<uint16_t>(atlas_w), static_cast<uint16_t>(atlas_h), false, 1,
                                  bgfx::TextureFormat::RGBA8, flags,
                                  bgfx::copy(pixels.data(), static_cast<uint32_t>(pixels.size())));
    return bgfx::isValid(atlas);
}

void Renderer::shutdown() {
    if (bgfx::isValid(atlas)) bgfx::destroy(atlas);
    if (bgfx::isValid(white)) bgfx::destroy(white);
    if (bgfx::isValid(sampler)) bgfx::destroy(sampler);
    if (bgfx::isValid(program)) bgfx::destroy(program);
}

void Renderer::begin_frame(int w, int h) {
    width = w;
    height = h;

    bgfx::setViewClear(VIEW_WORLD, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x87ceebff, 1.0f, 0);
    bgfx::setViewRect(VIEW_WORLD, 0, 0, static_cast<uint16_t>(w), static_cast<uint16_t>(h));
    bgfx::touch(VIEW_WORLD);

    bgfx::setViewRect(VIEW_UI, 0, 0, static_cast<uint16_t>(w), static_cast<uint16_t>(h));
    bgfx::setViewMode(VIEW_UI, bgfx::ViewMode::Sequential); // UI is drawn in submit order
    const bool homogeneous = bgfx::getCaps()->homogeneousDepth;
    glm::mat4 ortho = homogeneous
        ? glm::orthoRH_NO(0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f, -1.0f, 1.0f)
        : glm::orthoRH_ZO(0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f, -1.0f, 1.0f);
    glm::mat4 identity(1.0f);
    bgfx::setViewTransform(VIEW_UI, &identity[0][0], &ortho[0][0]);
}

void Renderer::set_camera(const glm::mat4& view, float fov_degrees) {
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    const bool homogeneous = bgfx::getCaps()->homogeneousDepth;
    const float fov = glm::radians(fov_degrees);
    glm::mat4 proj = homogeneous
        ? glm::perspectiveRH_NO(fov, aspect, 0.1f, 600.0f)
        : glm::perspectiveRH_ZO(fov, aspect, 0.1f, 600.0f);
    bgfx::setViewTransform(VIEW_WORLD, &view[0][0], &proj[0][0]);
}

UvRect Renderer::block_uv(size_t i) const {
    return i < uvs.size() ? uvs[i] : UvRect{0, 0, 1, 1};
}

void Renderer::draw_mesh(bgfx::VertexBufferHandle vbh, bgfx::IndexBufferHandle ibh) {
    bgfx::setVertexBuffer(0, vbh);
    bgfx::setIndexBuffer(ibh);
    bgfx::setTexture(0, sampler, atlas);
    bgfx::setState(STATE_WORLD);
    bgfx::submit(VIEW_WORLD, program);
}

void Renderer::draw_block_outline(int x, int y, int z) {
    bgfx::TransientVertexBuffer tvb;
    bgfx::allocTransientVertexBuffer(&tvb, 24, Vertex::layout); // returns void in newer bgfx (grows on demand)

    const float e = 0.003f;
    const float lo[3] = {x - e, y - e, z - e};
    const float hi[3] = {x + 1 + e, y + 1 + e, z + 1 + e};
    auto corner = [&](int i) {
        return glm::vec3((i & 1) ? hi[0] : lo[0], (i & 2) ? hi[1] : lo[1], (i & 4) ? hi[2] : lo[2]);
    };
    // 12 edges as pairs of cube corner indices (bit0 = x, bit1 = y, bit2 = z)
    static const int edges[12][2] = {
        {0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3},
        {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7},
    };
    auto* v = reinterpret_cast<Vertex*>(tvb.data);
    for (int i = 0; i < 12; ++i) {
        for (int j = 0; j < 2; ++j) {
            glm::vec3 p = corner(edges[i][j]);
            v[i * 2 + j] = {p.x, p.y, p.z, 0.5f, 0.5f, 0xff000000};
        }
    }
    bgfx::setVertexBuffer(0, &tvb);
    bgfx::setTexture(0, sampler, white);
    bgfx::setState(STATE_LINES);
    bgfx::submit(VIEW_WORLD, program);
}

void Renderer::ui_quad(float x, float y, float w, float h, const UvRect& uv, bgfx::TextureHandle tex, uint32_t abgr) {
    bgfx::TransientVertexBuffer tvb;
    bgfx::TransientIndexBuffer tib;
    if (!bgfx::allocTransientBuffers(&tvb, Vertex::layout, 4, &tib, 6)) return;

    auto* v = reinterpret_cast<Vertex*>(tvb.data);
    v[0] = {x, y + h, 0.0f, uv.u0, uv.v1, abgr};
    v[1] = {x + w, y + h, 0.0f, uv.u1, uv.v1, abgr};
    v[2] = {x + w, y, 0.0f, uv.u1, uv.v0, abgr};
    v[3] = {x, y, 0.0f, uv.u0, uv.v0, abgr};
    auto* idx = reinterpret_cast<uint16_t*>(tib.data);
    const uint16_t quad[6] = {0, 1, 2, 0, 2, 3};
    std::memcpy(idx, quad, sizeof(quad));

    bgfx::setVertexBuffer(0, &tvb);
    bgfx::setIndexBuffer(&tib);
    bgfx::setTexture(0, sampler, tex);
    bgfx::setState(STATE_UI);
    bgfx::submit(VIEW_UI, program);
}

void Renderer::ui_rect(float x, float y, float w, float h, uint32_t abgr) {
    ui_quad(x, y, w, h, {0.5f, 0.5f, 0.5f, 0.5f}, white, abgr);
}

void Renderer::ui_block_icon(float x, float y, float size, size_t i) {
    ui_quad(x, y, size, size, block_uv(i), atlas, pack_color(1, 1, 1, 1));
}