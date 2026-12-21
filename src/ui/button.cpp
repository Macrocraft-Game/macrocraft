#include "button.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

#include "../renderer.hpp"
#include "text.hpp"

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
    else draw_text(r, text, box.x + (box.w - text_width(text, font_size)) * 0.5f,
                   box.y + (box.h - font_size) * 0.5f, font_size, disabled ? 0xffffffff : 0xff171717);
}
