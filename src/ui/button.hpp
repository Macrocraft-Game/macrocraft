#pragma once

#include <functional>
#include <cstdint>
#include <string>

class Renderer;

struct ButtonRect {
    float x, y, w, h;

    bool contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

class Button {
public:
    using Layout = std::function<ButtonRect(int, int)>;
    using Image = std::function<void(Renderer&, const ButtonRect&)>;

    Button(Layout layout, std::string text, float font_size, bool disabled = false);

    void update(float dt, int mouse_x, int mouse_y, int screen_w, int screen_h);
    void pointer_down(int x, int y);
    bool pointer_up(int x, int y);
    void cancel_press();
    void draw(Renderer& renderer, const Image& image = {}) const;

    uint32_t base_color = 0xffe8e8e8; // ABGR
    bool disabled = false;

private:
    Layout layout;
    ButtonRect rect{};
    std::string text;
    float font_size;
    float hover_scale = 1.0f;
    float press_offset = 0.0f;
    float animation = 0.0f;
    bool pressed = false;
};
