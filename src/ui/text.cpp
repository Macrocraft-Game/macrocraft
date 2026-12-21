#include "text.hpp"

#include <cstdint>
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

constexpr uint8_t digits[10][7] = {
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
    {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14}
};
constexpr uint8_t dot[7] = {0,0,0,0,0,4,4};
constexpr uint8_t colon[7] = {0,4,4,0,4,4,0};

}

float text_width(std::string_view text, float size) {
    return text.empty() ? 0.0f : (text.size() * 6.0f - 1.0f) * size / 7.0f;
}

void draw_text(Renderer& r, std::string_view text, float x, float y, float size, uint32_t color) {
    if (text.empty()) return;
    const float pixel = size / 7.0f;
    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        const uint8_t* glyph = nullptr;
        if (c >= 'A' && c <= 'Z') glyph = letters[c - 'A'];
        else if (c >= '0' && c <= '9') glyph = digits[c - '0'];
        else if (c == '.') glyph = dot;
        else if (c == ':') glyph = colon;
        if (!glyph) continue;
        for (int row = 0; row < 7; ++row) {
            const uint8_t bits = glyph[row];
            for (int col = 0; col < 5; ++col) {
                if (bits & (1 << (4 - col)))
                    r.ui_rect(x + (i * 6 + col) * pixel, y + row * pixel, pixel, pixel, color);
            }
        }
    }
}

