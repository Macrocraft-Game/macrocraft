#pragma once

#include <optional>

#include "../renderer.hpp"

// The popup opened with E: a grid with one button per entry in BLOCK_TYPES.
class BlockSelector {
public:
    bool open = false;
    size_t selected = 0; // index in BLOCK_TYPES, this is what gets placed

    // Returns true if a block was picked (the menu closes itself).
    bool handle_click(int mouse_x, int mouse_y, int screen_w, int screen_h);
    void draw(Renderer& renderer, int mouse_x, int mouse_y, int screen_w, int screen_h) const;

private:
    std::optional<size_t> hovered(int mouse_x, int mouse_y, int screen_w, int screen_h) const;
};
