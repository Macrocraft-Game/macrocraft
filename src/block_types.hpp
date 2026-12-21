#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "types.hpp"

struct BlockType {
    std::string name;    // Shown when hovering the block in the block selector
    std::string id;      // The string stored in Block::block_type
    std::string texture; // Path to a .png

    std::optional<std::string> break_sound; // .mp3, played when the block is broken
    std::optional<std::string> place_sound; // .mp3, played when the block is placed
    std::optional<std::string> walk_sound;  // .mp3, played when walking on the block

    // Runs when the block is right clicked (hold Shift to place a block instead).
    // If the callback changes `block.block_type` to another valid id, the block is replaced.
    std::optional<std::function<void(Block&)>> on_right_click;
};

// ---------------------------------------------------------------------------
// ALL BLOCK TYPES LIVE HERE.
// To add a block, add another BlockType to this list. That's it: the texture is
// added to the atlas and a button shows up in the block selector automatically.
//
// Example with every field filled in:
//
//     BlockType{
//         .name = "Stone",
//         .id = "stone",
//         .texture = "./Resources/Textures/stone.png",
//         .break_sound = "./Resources/Sounds/stone_break.mp3",
//         .place_sound = "./Resources/Sounds/stone_place.mp3",
//         .walk_sound = "./Resources/Sounds/stone_walk.mp3",
//         .on_right_click = [](Block& block) { std::printf("clicked %d %d %d\n", block.x, block.y, block.z); },
//     },
// ---------------------------------------------------------------------------
inline const std::vector<BlockType> BLOCK_TYPES = {
    BlockType{
        .name = "Bedrock",
        .id = "bedrock",
        .texture = "./Resources/Textures/Blocks/bedrock.png",
    },

    BlockType{
        .name = "Planks",
        .id = "planks",
        .texture = "./Resources/Textures/Blocks/planks.png",
    },

    BlockType{
        .name = "Grass",
        .id = "grass",
        .texture = "./Resources/Textures/Blocks/grass.png",
    },

    BlockType{
        .name = "Dirt",
        .id = "dirt",
        .texture = "./Resources/Textures/Blocks/dirt.png",
    },
};

// Blocks are stored in chunks as a small number: 0 = air, otherwise
// (position in BLOCK_TYPES) + 1. These helpers convert between the forms.
inline uint16_t block_type_index(const std::string& id) {
    static const std::unordered_map<std::string, uint16_t> lookup = [] {
        std::unordered_map<std::string, uint16_t> m;
        for (size_t i = 0; i < BLOCK_TYPES.size(); ++i) {
            m[BLOCK_TYPES[i].id] = static_cast<uint16_t>(i + 1);
        }
        return m;
    }();
    auto it = lookup.find(id);
    return it == lookup.end() ? 0 : it->second;
}

inline const BlockType* block_type_from_index(uint16_t index) {
    if (index == 0 || index > BLOCK_TYPES.size()) return nullptr;
    return &BLOCK_TYPES[index - 1];
}

inline const BlockType* find_block_type(const std::string& id) {
    return block_type_from_index(block_type_index(id));
}
