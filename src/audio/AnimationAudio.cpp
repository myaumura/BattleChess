#include "drawing/AnimationHost.h"
#include "system/SDLHelpers.h"
#include <algorithm>
#include <cstdio>
#include <stdexcept>

// Native platform adapter (no direct original address): play decoded sound through SDL. Related
// MACPLAYS starts at file offset 0x115fc; its busy-driver check is at 0x11608
// (tools/3rd-party/dump.log).
void AnimationHost::sound(void *context, unsigned soundIndex, unsigned, int parameter) {
    auto &self = *static_cast<AnimationHost *>(context);
    if (!self.soundEnabled || self.fast)
        return;
    // MACPLAYS 0x11608: reject while sound driver is busy; color is unused on Mac.
    if (self.audio && SDL_GetAudioStreamQueued(self.audio) > 0)
        return;
    self.playSound(soundIndex, parameter);
}

void AnimationHost::playSound(unsigned soundIndex, int parameter) {
    SDL_DestroyAudioStream(audio);
    audio = nullptr;
    char name[40];
    std::snprintf(name, sizeof name, "sfx_%02u.decoded.bin", soundIndex);
    auto raw = readAsset(assets / "audio" / name);
    startSoundStream(raw, parameter);
}

void AnimationHost::startSoundStream(const std::vector<uint8_t> &raw, int parameter) {
    if (raw.size() < 10)
        throw std::runtime_error("Truncated original sound");
    int period = std::max(20, int(raw[0] * 256 + raw[1]) - int(int8_t(parameter)) * 8);
    unsigned end = 4 + 2 * (raw[2] * 256 + raw[3]);
    if (end > raw.size() || end < 10)
        throw std::runtime_error("Invalid original sound length");
    SDL_AudioSpec spec{SDL_AUDIO_U8, 1, int((1000000.0 / 44.93) * 180 / period + 0.5)};
    audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    require(audio, "Sound device");
    require(SDL_PutAudioStreamData(audio, raw.data() + 10, int(end - 10)), "Sound samples");
    require(SDL_FlushAudioStream(audio), "Flush sound");
    require(SDL_ResumeAudioStreamDevice(audio), "Play sound");
}
