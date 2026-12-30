#pragma once

#include <array>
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

// Decodes PCM WAV (8/16/24/32-bit, mono/stereo) and MPEG Layer III WAV
// (format 0x0055, via vendored minimp3) with bounds checks. Other compressed
// formats are reported as UnsupportedCompressed with a diagnostic.
WavFormatStatus decodeWav(const std::uint8_t* data, std::size_t size, Clip& out,
                          std::string& error);

struct Mp3WavInfo {
    int sampleRate = 0;
    int channels = 0;
    std::size_t dataOffset = 0;
    std::size_t dataSize = 0;
};

// Probes a WAVE_FORMAT_MPEGLAYER3 WAV container and its first MPEG frame.
WavFormatStatus probeMp3Wav(const std::uint8_t* data, std::size_t size, Mp3WavInfo& out,
                            std::string& error);

// Pull decoder for MP3-in-WAV streams. Outputs interleaved 48 kHz stereo float
// frames; caller keeps the compressed buffer alive for the stream lifetime.
class Mp3WavStream {
public:
    Mp3WavStream();
    ~Mp3WavStream();
    Mp3WavStream(const Mp3WavStream&) = delete;
    Mp3WavStream& operator=(const Mp3WavStream&) = delete;

    bool open(const std::uint8_t* data, std::size_t size, std::string& error);
    std::size_t decode(std::vector<float>& out, std::size_t maxFrames);
    void rewind();
    bool done() const noexcept;
    const Mp3WavInfo& info() const noexcept;
    int errorCount() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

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
    int activeLoops = 0;
    std::uint64_t played = 0;
    std::uint64_t dropped = 0;
    float peakSample = 0.0f;
    std::size_t musicQueuedFrames = 0;
    std::size_t ambienceQueuedFrames = 0;
};

enum class StreamBus : int { Music = 0, Ambience = 1 };

class Mixer {
public:
    static constexpr int kSampleRate = 48000;
    static constexpr int kChannels = 2;
    static constexpr int kMaxVoices = 16;
    static constexpr int kMaxLoops = 8;
    static constexpr std::size_t kStreamCapacityFrames = 96000;  // 2 s per bus.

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

    // Named persistent loops (engine/ambience): gain and pitch can be updated
    // while playing; clip frames wrap at end.
    bool playLoop(std::string_view name, std::string_view clip, float gain, float pitch,
                  float attenuationDb = 0.0f);
    void setLoopParams(std::string_view name, float gain, float pitch);
    void stopLoop(std::string_view name);

    // Thread-safe streaming ring used by background decoder threads.
    std::size_t pushStream(StreamBus bus, const float* stereoFrames, std::size_t frames);
    void clearStream(StreamBus bus);
    void setStreamGain(StreamBus bus, float gain);
    std::size_t streamQueuedFrames(StreamBus bus) const;

    void setMasterVolume(float volume);
    void setMusicVolume(float volume);
    void setSfxVolume(float volume);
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

    struct LoopVoice {
        std::string name;
        std::size_t clipIndex = 0;
        double cursor = 0.0;  // Source frames (48 kHz), fractional for pitch.
        float gain = 1.0f;
        float pitch = 1.0f;
        bool active = false;
    };

    struct StreamRing {
        std::vector<float> data;
        std::size_t capacityFrames = 0;
        std::size_t readFrame = 0;
        std::size_t writeFrame = 0;
        std::size_t bufferedFrames = 0;
        float gain = 1.0f;
    };

    static bool validBus(StreamBus bus, std::size_t& index);

    mutable std::mutex mutex_;
    std::vector<std::unique_ptr<Clip>> clips_;  // Resampled 48 kHz stereo.
    std::unordered_map<std::string, std::size_t> clipIndex_;
    std::vector<Voice> voices_;
    std::vector<LoopVoice> loops_;
    std::array<StreamRing, 2> streams_;
    Vec3 listenerPos_;
    Vec3 listenerRight_{1.0f, 0.0f, 0.0f};
    float masterVolume_ = 0.8f;
    float musicVolume_ = 1.0f;
    float sfxVolume_ = 1.0f;
    bool muted_ = false;
    bool paused_ = false;
    std::uint64_t played_ = 0;
    std::uint64_t dropped_ = 0;
    float peakSample_ = 0.0f;
};

}  // namespace fldata::audio
