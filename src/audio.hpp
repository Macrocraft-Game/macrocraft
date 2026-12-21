#pragma once

#include <memory>
#include <optional>
#include <string>

// Tiny wrapper around miniaudio. Plays .mp3 files as fire-and-forget sounds.
class Audio {
public:
    Audio();
    ~Audio();

    bool init();
    void shutdown();
    void play(const std::optional<std::string>& file);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
