#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include "audio.hpp"

#include <cstdio>

struct Audio::Impl {
    ma_engine engine;
    bool ok = false;
};

Audio::Audio() : impl(std::make_unique<Impl>()) {}
Audio::~Audio() { shutdown(); }

bool Audio::init() {
    impl->ok = ma_engine_init(nullptr, &impl->engine) == MA_SUCCESS;
    if (!impl->ok) std::fprintf(stderr, "Could not start the audio engine, sound is disabled\n");
    return impl->ok;
}

void Audio::shutdown() {
    if (impl && impl->ok) {
        ma_engine_uninit(&impl->engine);
        impl->ok = false;
    }
}

void Audio::play(const std::optional<std::string>& file) {
    if (!impl->ok || !file) return;
    ma_engine_play_sound(&impl->engine, file->c_str(), nullptr);
}
