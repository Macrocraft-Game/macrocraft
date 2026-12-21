#pragma once

#include <cstdint>
#include <string_view>

class Renderer;

float text_width(std::string_view text, float size);
void draw_text(Renderer& renderer, std::string_view text, float x, float y, float size, uint32_t color);
