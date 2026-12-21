#include "button.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

#include "../renderer.hpp"

namespace {
// Five-column bitmap glyphs, with seven rows per character.
constexpr uint8_t letters[26][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
    {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,14}, {17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12},
    {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
    {17,17,17,21,21,27,17}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}
};

void draw_label(Renderer& r, const std::string& text, const ButtonRect& box, float size, uint32_t color) {
    if (text.empty()) return;
    const float pixel = size / 7.0f;
    const float width = (text.size() * 6.0f - 1.0f) * pixel;
    const float x = box.x + (box.w - width) * 0.5f;
    const float y = box.y + (box.h - size) * 0.5f;
    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (c < 'A' || c > 'Z') continue;
        for (int row = 0; row < 7; ++row) {
            const uint8_t bits = letters[c - 'A'][row];
            for (int col = 0; col < 5; ++col) {
                if (bits & (1 << (4 - col)))
                    r.ui_rect(x + (i * 6 + col) * pixel, y + row * pixel, pixel, pixel, color);
            }
        }
    }
}
}

Button::Button(Layout fn, std::string label, float size, bool is_disabled)
    : disabled(is_disabled), layout(std::move(fn)), text(std::move(label)), font_size(size) {}

void Button::update(float dt, int mx, int my, int sw, int sh) {
    rect = layout(sw, sh);
    const bool hovered = !disabled && rect.contains(mx, my);
    if (disabled) pressed = false;
    const float hover_target = hovered ? 1.06f : 1.0f;
    hover_scale += (hover_target - hover_scale) * (1.0f - std::exp(-12.0f * dt));
    const float offset_target = pressed && hovered ? 4.0f : 0.0f;
    press_offset += (offset_target - press_offset) * (1.0f - std::exp(-15.0f * dt));
    animation = std::clamp(animation + (hovered ? 1.0f : -1.0f) * dt * 8.0f, 0.0f, 1.0f);
}

void Button::pointer_down(int x, int y) {
    pressed = !disabled && rect.contains(x, y);
}

bool Button::pointer_up(int x, int y) {
    const bool clicked = pressed && !disabled && rect.contains(x, y);
    pressed = false;
    return clicked;
}

void Button::cancel_press() { pressed = false; }

void Button::draw(Renderer& r, const Image& image) const {
    const ButtonRect box{
        rect.x - rect.w * (hover_scale - 1.0f) * 0.5f,
        rect.y - rect.h * (hover_scale - 1.0f) * 0.5f + press_offset,
        rect.w * hover_scale, rect.h * hover_scale
    };
    const uint32_t body = disabled ? 0xff555555 : base_color;
    const float border = 3.0f;
    r.ui_rect(box.x, box.y + 4.0f, box.w, box.h, 0xff161616);
    r.ui_rect(box.x, box.y, box.w, box.h, 0xff202020);
    r.ui_rect(box.x + border, box.y + border, box.w - border * 2, box.h - border * 2, body);
    if (!disabled && animation > 0.0f) {
        const uint32_t alpha = static_cast<uint32_t>(animation * 45.0f);
        r.ui_rect(box.x + border, box.y + border, box.w - border * 2, box.h - border * 2,
                  (alpha << 24) | 0x00ffffff);
    }
    if (image) image(r, box);
    else draw_label(r, text, box, font_size, disabled ? 0xffffffff : 0xff171717);
}
