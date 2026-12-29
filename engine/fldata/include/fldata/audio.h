#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace fldata::audio {

enum class WavFormatStatus {
    Ok,
    UnsupportedCompressed,
    Invalid,
};

struct Clip {
    std::vector<float> samples;  // Interleaved, source channel count.
    int sampleRate = 0;
    int channels = 0;
    int bitsPerSample = 0;
    int formatTag = 0;
};

// Decodes PCM WAV (8/16/24/32-bit, mono/stereo) with bounds checks.
// Compressed WAV (MPEG Layer III 0x0055 in retail Freelancer) is reported as
// UnsupportedCompressed with a diagnostic rather than partially decoded.
WavFormatStatus decodeWav(const std::uint8_t* data, std::size_t size, Clip& out,
                          std::string& error);

struct SoundDef {
    std::string nickname;
    std::string file;
    float attenuation = 0.0f;
    float rangeMin = 0.0f;
    float rangeMax = 0.0f;
    bool hasRange = false;
};

class SoundConfig {
public:
    void parseIni(std::string_view text);
    const SoundDef* find(std::string_view nickname) const;
    std::size_t size() const noexcept { return defs_.size(); }

private:
    std::vector<SoundDef> defs_;
    std::unordered_map<std::string, std::size_t> index_;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct MixerStats {
    int activeVoices = 0;
    std::uint64_t played = 0;
    std::uint64_t dropped = 0;
    float peakSample = 0.0f;
};

class Mixer {
public:
    static constexpr int kSampleRate = 48000;
    static constexpr int kChannels = 2;
    static constexpr int kMaxVoices = 16;

    // Decodes, resamples to 48 kHz stereo, and stores a clip under name.
    bool loadClip(const std::string& name, const std::uint8_t* data, std::size_t size,
                  std::string& error);
    bool hasClip(std::string_view name) const;
    std::size_t clipCount() const;
    const Clip* clipInfo(std::string_view name) const;
    void clear();

    // pos == nullptr plays non-positional. Otherwise distance attenuation uses
    // [rangeMin, rangeMax] and stereo pan follows the listener right vector.
    bool play(std::string_view name, const Vec3* pos = nullptr, float gain = 1.0f,
              float rangeMin = 0.0f, float rangeMax = 0.0f, float attenuationDb = 0.0f);
    void setListener(const Vec3& pos, const Vec3& right);
    void setMasterVolume(float volume);
    void setMuted(bool muted);
    void setPaused(bool paused);
    float masterVolume() const;
    bool muted() const;
    bool paused() const;

    // Adds mixed stereo float samples into out (not cleared first).
    void render(float* out, int frames);
    MixerStats stats() const;

private:
    struct Voice {
        std::size_t clipIndex = 0;
        std::size_t cursor = 0;  // Source frames (48 kHz).
        float leftGain = 0.0f;
        float rightGain = 0.0f;
        bool active = false;
    };

    mutable std::mutex mutex_;
    std::vector<std::unique_ptr<Clip>> clips_;  // Resampled 48 kHz stereo.
    std::unordered_map<std::string, std::size_t> clipIndex_;
    std::vector<Voice> voices_;
    Vec3 listenerPos_;
    Vec3 listenerRight_{1.0f, 0.0f, 0.0f};
    float masterVolume_ = 0.8f;
    bool muted_ = false;
    bool paused_ = false;
    std::uint64_t played_ = 0;
    std::uint64_t dropped_ = 0;
    float peakSample_ = 0.0f;
};

}  // namespace fldata::audio
