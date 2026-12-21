#include "block_selector.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <bgfx/bgfx.h>

#include "../block_types.hpp"

namespace {
constexpr int MAX_COLUMNS = 9;
constexpr float CELL = 56.0f;
constexpr float GAP = 8.0f;
constexpr float PAD = 16.0f;

struct Layout {
    int columns;
    float x, y, w, h; // panel rectangle
};

Layout compute_layout(int screen_w, int screen_h) {
    const int count = static_cast<int>(BLOCK_TYPES.size());
    const int columns = std::max(1, std::min(MAX_COLUMNS, count));
    const int rows = (count + columns - 1) / columns;
    const float w = columns * CELL + (columns - 1) * GAP + PAD * 2.0f;
    const float h = rows * CELL + (rows - 1) * GAP + PAD * 2.0f;
    return {columns, (screen_w - w) / 2.0f, (screen_h - h) / 2.0f, w, h};
}

// abgr = 0xAABBGGRR
constexpr uint32_t PANEL_COLOR = 0xd0181818;
constexpr uint32_t CELL_COLOR = 0xff3c3c3c;
constexpr uint32_t HOVER_COLOR = 0x70ffffff;
constexpr uint32_t SELECTED_COLOR = 0xff40c040;
} // namespace

std::optional<size_t> BlockSelector::hovered(int mx, int my, int sw, int sh) const {
    const Layout l = compute_layout(sw, sh);
    for (size_t i = 0; i < BLOCK_TYPES.size(); ++i) {
        const float cx = l.x + PAD + (i % l.columns) * (CELL + GAP);
        const float cy = l.y + PAD + (i / l.columns) * (CELL + GAP);
        if (mx >= cx && mx < cx + CELL && my >= cy && my < cy + CELL) return i;
    }
    return std::nullopt;
}

bool BlockSelector::handle_click(int mx, int my, int sw, int sh) {
    if (auto i = hovered(mx, my, sw, sh)) {
        selected = *i;
        open = false;
        return true;
    }
    return false;
}

void BlockSelector::draw(Renderer& r, int mx, int my, int sw, int sh) const {
    const Layout l = compute_layout(sw, sh);
    r.ui_rect(l.x, l.y, l.w, l.h, PANEL_COLOR);

    const auto hover = hovered(mx, my, sw, sh);
    for (size_t i = 0; i < BLOCK_TYPES.size(); ++i) {
        const float cx = l.x + PAD + (i % l.columns) * (CELL + GAP);
        const float cy = l.y + PAD + (i / l.columns) * (CELL + GAP);

        if (i == selected) r.ui_rect(cx - 4, cy - 4, CELL + 8, CELL + 8, SELECTED_COLOR);
        r.ui_rect(cx, cy, CELL, CELL, CELL_COLOR);
        r.ui_block_icon(cx + 4, cy + 4, CELL - 8, i);
        if (hover && *hover == i) r.ui_rect(cx, cy, CELL, CELL, HOVER_COLOR);
    }

    // Debug text uses an 8x16 pixel character grid.
    const char* title = "Select a block";
    const int title_col = static_cast<int>((l.x + l.w / 2.0f) / 8.0f) - static_cast<int>(std::strlen(title)) / 2;
    const int title_row = std::max(0, static_cast<int>(l.y / 16.0f) - 2);
    bgfx::dbgTextPrintf(static_cast<uint16_t>(std::max(0, title_col)), static_cast<uint16_t>(title_row), 0x0f, "%s", title);

    if (hover) {
        bgfx::dbgTextPrintf(static_cast<uint16_t>((mx + 16) / 8), static_cast<uint16_t>(my / 16), 0x0f, " %s ",
                            BLOCK_TYPES[*hover].name.c_str());
    }
}
