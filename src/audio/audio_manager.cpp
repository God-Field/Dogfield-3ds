#include "audio_manager.hpp"
#include <cstdio>
#include <cstring>

namespace gf {

bool AudioManager::init() {
    if (R_FAILED(ndspInit())) {
        available_ = false;
        return false;
    }
    available_ = true;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    for (int ch = 0; ch < 16; ++ch) {
        ndspChnReset(ch);
        ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
        ndspChnSetRate(ch, 22050.0f);
        ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
        float mix[12] = {1.0f, 1.0f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        ndspChnSetMix(ch, mix);
    }
    return true;
}

void AudioManager::shutdown() {
    if (!available_) return;
    for (int ch = 0; ch < 16; ++ch) {
        ndspChnWaveBufClear(ch);
    }
    for (auto& [k, sb] : cache_) {
        if (sb.pcmData) linearFree(sb.pcmData);
    }
    cache_.clear();
    ndspExit();
    available_ = false;
}

void AudioManager::setVolume(int vol0to100) {
    if (vol0to100 < 0) vol0to100 = 0;
    if (vol0to100 > 100) vol0to100 = 100;
    volume_ = vol0to100;
}

void AudioManager::setMuted(bool muted) {
    muted_ = muted;
}

const AudioManager::SoundBuffer* AudioManager::loadWav(const std::string& name) {
    auto it = cache_.find(name);
    if (it != cache_.end()) return &it->second;

    std::string path = "romfs:/audio/" + name + ".wav";
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return nullptr;
    std::setvbuf(f, nullptr, _IONBF, 0); // the samples in one read, not a kilobyte at a time

    uint8_t hdr[44];
    if (std::fread(hdr, 1, 44, f) != 44 || std::memcmp(hdr, "RIFF", 4) != 0) {
        std::fclose(f);
        return nullptr;
    }

    uint16_t channels = hdr[22] | (hdr[23] << 8);
    uint32_t sampleRate = hdr[24] | (hdr[25] << 8) | (hdr[26] << 16) | (hdr[27] << 24);
    uint32_t dataSize = 0;

    // Scan chunks in case ffmpeg wrote a LIST/INFO chunk before data
    std::fseek(f, 12, SEEK_SET);
    uint8_t chunk[8];
    while (std::fread(chunk, 1, 8, f) == 8) {
        uint32_t csize = chunk[4] | (chunk[5] << 8) | (chunk[6] << 16) | (chunk[7] << 24);
        if (std::memcmp(chunk, "data", 4) == 0) {
            dataSize = csize;
            break;
        }
        std::fseek(f, static_cast<long>(csize), SEEK_CUR);
    }

    if (dataSize == 0) {
        std::fclose(f);
        return nullptr;
    }

    auto* pcm = static_cast<uint8_t*>(linearAlloc(dataSize));
    if (!pcm) {
        std::fclose(f);
        return nullptr;
    }
    size_t readBytes = std::fread(pcm, 1, dataSize, f);
    std::fclose(f);
    if (readBytes == 0) {
        linearFree(pcm);
        return nullptr;
    }
    DSP_FlushDataCache(pcm, readBytes);

    SoundBuffer sb;
    sb.pcmData = pcm;
    sb.channels = channels ? channels : 1;
    sb.sampleRate = sampleRate ? sampleRate : 22050;
    sb.numSamples = static_cast<uint32_t>(readBytes) / (2 * sb.channels);
    std::memset(&sb.waveBuf, 0, sizeof(sb.waveBuf));
    sb.waveBuf.data_vaddr = pcm;
    sb.waveBuf.nsamples = sb.numSamples;
    sb.waveBuf.looping = false;

    auto [ins, _] = cache_.emplace(name, sb);
    return &ins->second;
}

void AudioManager::play(const std::string& name) {
    if (!available_ || muted_ || volume_ <= 0) return;
    const SoundBuffer* sb = loadWav(name);
    if (!sb) return;

    int ch = nextChannel_;
    nextChannel_ = (nextChannel_ + 1) % 16;

    ndspChnWaveBufClear(ch);
    ndspChnSetRate(ch, static_cast<float>(sb->sampleRate));
    ndspChnSetFormat(ch, sb->channels == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
    float gain = static_cast<float>(volume_) / 100.0f;
    float mix[12] = {gain, gain, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    ndspChnSetMix(ch, mix);

    activeBufs_[ch] = sb->waveBuf;
    ndspChnWaveBufAdd(ch, &activeBufs_[ch]);
}

} // namespace gf
