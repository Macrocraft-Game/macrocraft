#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_syswm.h>
#if defined(__APPLE__)
#include <SDL_metal.h>
#endif

#include <bgfx/bgfx.h>
#if __has_include(<bgfx/platform.h>)
#include <bgfx/platform.h>
#else
#define BGFX_SWAPCHAIN_API 1 // newer bgfx: window handle + size live in bgfx::SwapChain
#endif

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <glm/gtc/matrix_transform.hpp>

#include "audio.hpp"
#include "block_types.hpp"
#include "funcs.hpp"
#include "renderer.hpp"
#include "types.hpp"

#include "game/block_selector.hpp"
#include "game/player.hpp"
#include "game/world.hpp"
#include "ui/button.hpp"
#include "ui/text.hpp"

std::string version = "0.1.0a";

constexpr float REACH = 6.0f;
constexpr float FOV = 70.0f;

static bool init_bgfx(SDL_Window* window, int width, int height) {
    void* native_window = nullptr;
    void* native_display = nullptr;
#if defined(__APPLE__)
    SDL_MetalView view = SDL_Metal_CreateView(window);
    native_window = SDL_Metal_GetLayer(view);
#else
    SDL_SysWMinfo wmi;
    SDL_VERSION(&wmi.version);
    if (!SDL_GetWindowWMInfo(window, &wmi)) {
        std::fprintf(stderr, "SDL_GetWindowWMInfo failed: %s\n", SDL_GetError());
        return false;
    }
    #if defined(_WIN32)
    native_window = wmi.info.win.window;
    #else
    if (wmi.subsystem != SDL_SYSWM_X11) {
        std::fprintf(stderr, "Only X11 is supported on Linux (use XWayland: SDL_VIDEODRIVER=x11)\n");
        return false;
    }
    native_display = wmi.info.x11.display;
    native_window = reinterpret_cast<void*>(static_cast<uintptr_t>(wmi.info.x11.window));
    #endif
#endif
    bgfx::renderFrame(); // makes bgfx run single threaded, required when the window is made by SDL

    bgfx::Init init;
#if defined(_WIN32)
    init.type = bgfx::RendererType::Direct3D12;
#elif defined(__APPLE__)
    init.type = bgfx::RendererType::Metal;
#else
    init.type = bgfx::RendererType::Vulkan;
#endif
#if defined(BGFX_SWAPCHAIN_API)
    init.swapChain.nwh = native_window;
    init.swapChain.ndt = native_display;
    init.swapChain.width = static_cast<uint32_t>(width);
    init.swapChain.height = static_cast<uint32_t>(height);
    init.reset = BGFX_RESET_VSYNC;
#else
    init.platformData.nwh = native_window;
    init.platformData.ndt = native_display;
    init.resolution.width = static_cast<uint32_t>(width);
    init.resolution.height = static_cast<uint32_t>(height);
    init.resolution.reset = BGFX_RESET_VSYNC;
#endif
    if (!bgfx::init(init)) return false;

    bgfx::setDebug(BGFX_DEBUG_TEXT); // used for all the text in this game
    return true;
}

int main(int, char**) {
#if !defined(_WIN32) && !defined(__APPLE__)
    if (!std::getenv("SDL_VIDEODRIVER")) SDL_SetHint(SDL_HINT_VIDEODRIVER, "x11");
#endif
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    int window_w = 1280;
    int window_h = 720;
    Uint32 window_flags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;
#if defined(__APPLE__)
    window_flags |= SDL_WINDOW_METAL;
#endif
    SDL_Window* window = SDL_CreateWindow("Block Game", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          window_w, window_h, window_flags);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return 1;
    }
    if (!init_bgfx(window, window_w, window_h)) return 1;

    Renderer renderer;
    if (!renderer.init()) {
        std::fprintf(stderr, "Renderer init failed (are the shaders in ./Resources/shaders?)\n");
        return 1;
    }

    Audio audio;
    audio.init();

    World world;
    world.init(&renderer);
    Player player;
    BlockSelector selector;

    // Game state variables
    GameState game_state = GameState::MainMenu;
    bool first_enter = true;
    bool break_pending = false;
    bool place_pending = false;
    bool relative_mouse = false;
    bool running = true;
    Button play_button([](int w, int h) {
        const float bw = std::min(240.0f, w * 0.8f);
        return ButtonRect{(w - bw) * 0.5f, h * 0.5f - 26.0f, bw, 52.0f};
    }, "Play", 20.0f);
    play_button.base_color = 0xff70c780;
    play_button.update(0.0f, 0, 0, window_w, window_h);

    auto start_game = [&] {
        play_button.cancel_press();
        game_state = GameState::Game;
        if (first_enter) {
            world.update_chunks(player.pos, INT_MAX);
            world.update_meshes(INT_MAX);
            first_enter = false;
        }
    };

    Uint64 last_counter = SDL_GetPerformanceCounter();
    float fps = 0.0f;

    while (running) {
        // ---- Events ----
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_QUIT:
                    running = false;
                    break;

                case SDL_WINDOWEVENT:
                    if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) play_button.cancel_press();
                    if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                        window_w = e.window.data1;
                        window_h = e.window.data2;
#if defined(BGFX_SWAPCHAIN_API)
                        bgfx::SwapChain swap_chain;
                        swap_chain.width = static_cast<uint32_t>(window_w);
                        swap_chain.height = static_cast<uint32_t>(window_h);
                        bgfx::reset(BGFX_RESET_VSYNC, &swap_chain);
#else
                        bgfx::reset(static_cast<uint32_t>(window_w), static_cast<uint32_t>(window_h), BGFX_RESET_VSYNC);
#endif
                    }
                    break;

                case SDL_KEYDOWN:
                    if (e.key.repeat) break;
                    switch (game_state) {
                        case GameState::MainMenu:
                            if (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER) {
                                start_game();
                            } else if (e.key.keysym.sym == SDLK_ESCAPE) {
                                running = false;
                            }
                            break;

                        case GameState::Game:
                            if (e.key.keysym.sym == SDLK_e) {
                                selector.open = !selector.open;
                            } else if (e.key.keysym.sym == SDLK_ESCAPE) {
                                if (selector.open) {
                                    selector.open = false;
                                } else {
                                    game_state = GameState::MainMenu;
                                }
                            }
                            break;
                    }
                    break;

                case SDL_MOUSEMOTION:
                    if (game_state == GameState::Game && !selector.open) {
                        player.look(static_cast<float>(e.motion.xrel), static_cast<float>(e.motion.yrel));
                    }
                    break;

                case SDL_MOUSEBUTTONDOWN:
                    if (game_state == GameState::MainMenu && e.button.button == SDL_BUTTON_LEFT) {
                        play_button.update(0.0f, e.button.x, e.button.y, window_w, window_h);
                        play_button.pointer_down(e.button.x, e.button.y);
                        break;
                    }
                    if (game_state != GameState::Game) break;
                    if (selector.open) {
                        if (e.button.button == SDL_BUTTON_LEFT) {
                            selector.handle_click(e.button.x, e.button.y, window_w, window_h);
                        }
                    } else if (e.button.button == SDL_BUTTON_LEFT) {
                        break_pending = true;
                    } else if (e.button.button == SDL_BUTTON_RIGHT) {
                        place_pending = true;
                    }
                    break;
                case SDL_MOUSEBUTTONUP:
                    if (game_state == GameState::MainMenu && e.button.button == SDL_BUTTON_LEFT) {
                        play_button.update(0.0f, e.button.x, e.button.y, window_w, window_h);
                        if (play_button.pointer_up(e.button.x, e.button.y)) start_game();
                    }
                    break;
            }
        }

        // Mouse is captured while playing, free while a menu is up.
        const bool want_relative = game_state == GameState::Game && !selector.open;
        if (want_relative != relative_mouse) {
            SDL_SetRelativeMouseMode(want_relative ? SDL_TRUE : SDL_FALSE);
            relative_mouse = want_relative;
        }

        // ---- Timing ----
        const Uint64 now_counter = SDL_GetPerformanceCounter();
        float dt = static_cast<float>(now_counter - last_counter) / static_cast<float>(SDL_GetPerformanceFrequency());
        last_counter = now_counter;
        dt = std::min(dt, 0.05f);
        if (dt > 0.0f) fps = fps * 0.95f + (1.0f / dt) * 0.05f;

        int mouse_x = 0, mouse_y = 0;
        SDL_GetMouseState(&mouse_x, &mouse_y);

        renderer.begin_frame(window_w, window_h);
        bgfx::dbgTextClear();

        // ---- Update + draw, per state ----
        switch (game_state) {
            case GameState::MainMenu: {
                renderer.ui_rect(0, 0, window_w, window_h, 0xff30271e);

                const float title_size = std::min(56.0f, window_w * 0.08f);
                draw_text(renderer, "Macrocraft", (window_w - text_width("Macrocraft", title_size)) * 0.5f,
                          window_h * 0.5f - title_size - 48.0f, title_size, 0xffffffff);

                const float version_size = std::min(14.0f, window_w * 0.025f);
                draw_text(renderer, "Version: " + version, 10.0f,
                          10.0f, version_size, 0xffffffff);

                play_button.update(dt, mouse_x, mouse_y, window_w, window_h);
                play_button.draw(renderer);
                break;
            }

            case GameState::Game: {
                world.update_chunks(player.pos, 6);

                Player::Input input;
                if (!selector.open) {
                    const Uint8* keys = SDL_GetKeyboardState(nullptr);
                    input.forward = (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
                    input.strafe = (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
                    input.jump = keys[SDL_SCANCODE_SPACE] != 0;
                }
                const uint16_t stepped_on = player.update(dt, input, world);
                if (const BlockType* type = block_type_from_index(stepped_on)) audio.play(type->walk_sound);

                // What the player is looking at
                const RayHit hit = world.raycast(player.eye(), player.forward(), REACH);

                if (break_pending && hit.hit) {
                    const BlockType* type = block_type_from_index(world.type_index_at(hit.x, hit.y, hit.z));
                    if (world.remove_block(hit.x, hit.y, hit.z) && type) audio.play(type->break_sound);
                }

                if (place_pending && hit.hit) {
                    const BlockType* target = block_type_from_index(world.type_index_at(hit.x, hit.y, hit.z));
                    const bool sneaking = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_LSHIFT] != 0;

                    if (target && target->on_right_click && !sneaking) {
                        // Right clicking a block with code attached runs it instead of placing.
                        if (auto block = world.get_block(hit.x, hit.y, hit.z)) {
                            const std::string before = block->block_type;
                            (*target->on_right_click)(*block);
                            if (block->block_type != before) world.set_block(*block);
                        }
                    } else if (hit.nx != 0 || hit.ny != 0 || hit.nz != 0) {
                        const BlockType& held = BLOCK_TYPES[selector.selected];
                        Block placed{hit.x + hit.nx, hit.y + hit.ny, hit.z + hit.nz, held.id};
                        const AABB block_box{{placed.x, placed.y, placed.z}, {placed.x + 1, placed.y + 1, placed.z + 1}};
                        if (!player.aabb().overlaps(block_box) && world.set_block(placed)) {
                            audio.play(held.place_sound);
                        }
                    }
                }
                break_pending = false;
                place_pending = false;

                world.update_meshes(4);

                // Draw
                const glm::mat4 view = glm::lookAtRH(player.eye(), player.eye() + player.forward(), glm::vec3(0, 1, 0));
                renderer.set_camera(view, FOV);
                world.draw(renderer);
                if (hit.hit && !selector.open) renderer.draw_block_outline(hit.x, hit.y, hit.z);

                if (!selector.open) {
                    const float cx = window_w / 2.0f;
                    const float cy = window_h / 2.0f;
                    renderer.ui_rect(cx - 10, cy - 1, 20, 2, 0xc0ffffff);
                    renderer.ui_rect(cx - 1, cy - 10, 2, 20, 0xc0ffffff);
                }
                if (selector.open) selector.draw(renderer, mouse_x, mouse_y, window_w, window_h);

                bgfx::dbgTextPrintf(0, 0, 0x0f, "FPS %.0f  pos %.1f %.1f %.1f  chunks %zu", fps, player.pos.x,
                                    player.pos.y, player.pos.z, world.loaded_chunk_count());
                bgfx::dbgTextPrintf(0, 1, 0x0f, "Holding: %s   [E] blocks  [LMB] break  [RMB] place  [Esc] menu",
                                    BLOCK_TYPES[selector.selected].name.c_str());
                break;
            }
        }

        bgfx::frame();
    }

    world.shutdown();
    renderer.shutdown();
    audio.shutdown();
    bgfx::shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
