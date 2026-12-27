#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <3ds.h>

namespace gf {

class AudioManager {
public:
    bool init();
    void shutdown();

    bool isAvailable() const { return available_; }
    void setVolume(int vol0to100);
    void setMuted(bool muted);
    void play(const std::string& name);

private:
    struct SoundBuffer {
        uint8_t* pcmData = nullptr;
        uint32_t numSamples = 0;
        uint32_t sampleRate = 22050;
        uint16_t channels = 1;
        ndspWaveBuf waveBuf{};
    };

    bool available_ = false;
    bool muted_ = false;
    int volume_ = 80;
    int nextChannel_ = 0;
    ndspWaveBuf activeBufs_[16]{};
    std::unordered_map<std::string, SoundBuffer> cache_;

    const SoundBuffer* loadWav(const std::string& name);
};

} // namespace gf
