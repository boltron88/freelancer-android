#include "fldata/audio.h"

#include "fldata/ini.h"
#include "mp3_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace fldata::audio {
namespace {

std::uint16_t readU16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

std::uint32_t readU32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::string formatHex(std::uint16_t v) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%04x", static_cast<unsigned>(v));
    return buf;
}

}  // namespace

WavFormatStatus decodeWav(const std::uint8_t* data, std::size_t size, Clip& out,
                          std::string& error) {
    out = Clip{};
    error.clear();
    if (!data || size < 12) {
        error = "WAV: truncated header";
        return WavFormatStatus::Invalid;
    }
    if (std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "WAVE", 4) != 0) {
        error = "WAV: not a RIFF/WAVE file";
        return WavFormatStatus::Invalid;
    }

    int formatTag = -1;
    int channels = 0;
    std::uint32_t sampleRate = 0;
    int blockAlign = 0;
    int bits = 0;
    std::size_t dataOffset = 0;
    std::size_t dataSize = 0;
    bool haveFmt = false;
    bool haveData = false;

    std::size_t pos = 12;
    while (pos + 8 <= size) {
        const std::uint8_t* id = data + pos;
        const std::uint32_t chunkSize = readU32(data + pos + 4);
        const std::size_t chunkData = pos + 8;
        if (chunkSize > size - chunkData) {
            error = "WAV: truncated chunk payload";
            return WavFormatStatus::Invalid;
        }
        if (std::memcmp(id, "fmt ", 4) == 0) {
            if (chunkSize < 16) {
                error = "WAV: short fmt chunk";
                return WavFormatStatus::Invalid;
            }
            formatTag = readU16(data + chunkData);
            channels = readU16(data + chunkData + 2);
            sampleRate = readU32(data + chunkData + 4);
            blockAlign = readU16(data + chunkData + 12);
            bits = readU16(data + chunkData + 14);
            if (formatTag == 0xFFFE && chunkSize >= 40) {
                // WAVE_FORMAT_EXTENSIBLE: first two bytes of SubFormat GUID.
                formatTag = readU16(data + chunkData + 24);
            }
            haveFmt = true;
        } else if (std::memcmp(id, "data", 4) == 0) {
            dataOffset = chunkData;
            dataSize = chunkSize;
            haveData = true;
        }
        std::size_t advance = chunkSize + (chunkSize & 1u);
        if (advance < chunkSize || advance > size - chunkData) {
            // Missing padding byte at the very end is tolerated if chunk itself fit.
            pos = size;
            break;
        }
        pos = chunkData + advance;
    }

    if (!haveFmt) {
        error = "WAV: missing fmt chunk";
        return WavFormatStatus::Invalid;
    }
    if (formatTag == 0x0055) {
        if (!haveData || dataSize == 0) {
            error = "WAV: missing or empty MPEG Layer III data chunk";
            return WavFormatStatus::Invalid;
        }
        std::vector<float> pcm;
        int decodedRate = 0;
        int decodedChannels = 0;
        if (!decodeMp3WavPcm(data, size, pcm, decodedRate, decodedChannels, error)) {
            return WavFormatStatus::Invalid;
        }
        out.samples = std::move(pcm);
        out.sampleRate = decodedRate;
        out.channels = decodedChannels;
        out.bitsPerSample = bits;
        out.formatTag = formatTag;
        return WavFormatStatus::Ok;
    }
    if (formatTag != 1) {
        error = "WAV: unsupported format " + formatHex(static_cast<std::uint16_t>(formatTag));
        return WavFormatStatus::UnsupportedCompressed;
    }
    if (channels < 1 || channels > 2) {
        error = "WAV: unsupported channel count";
        return WavFormatStatus::Invalid;
    }
    if (sampleRate == 0 || sampleRate > 192000) {
        error = "WAV: invalid sample rate";
        return WavFormatStatus::Invalid;
    }
    if (bits != 8 && bits != 16 && bits != 24 && bits != 32) {
        error = "WAV: unsupported bit depth";
        return WavFormatStatus::Invalid;
    }
    const int bytesPerSample = bits / 8;
    if (blockAlign != channels * bytesPerSample) {
        error = "WAV: invalid block alignment";
        return WavFormatStatus::Invalid;
    }
    if (!haveData) {
        error = "WAV: missing data chunk";
        return WavFormatStatus::Invalid;
    }
    if (dataSize == 0) {
        error = "WAV: empty data chunk";
        return WavFormatStatus::Invalid;
    }
    if (dataSize % static_cast<std::size_t>(blockAlign) != 0) {
        error = "WAV: data size not aligned to frame size";
        return WavFormatStatus::Invalid;
    }
    const std::size_t totalSamples = dataSize / static_cast<std::size_t>(bytesPerSample);
    const std::size_t frames = totalSamples / static_cast<std::size_t>(channels);
    if (frames == 0 || frames > static_cast<std::size_t>(sampleRate) * 120u) {
        error = "WAV: duration out of range";
        return WavFormatStatus::Invalid;
    }

    out.samples.resize(totalSamples);
    out.sampleRate = static_cast<int>(sampleRate);
    out.channels = channels;
    out.bitsPerSample = bits;
    out.formatTag = formatTag;
    const std::uint8_t* src = data + dataOffset;
    for (std::size_t i = 0; i < totalSamples; ++i) {
        float v = 0.0f;
        if (bits == 8) {
            v = (static_cast<int>(src[i]) - 128) / 128.0f;
        } else if (bits == 16) {
            const std::uint16_t raw = readU16(src + i * 2);
            const std::int16_t s = static_cast<std::int16_t>(raw);
            v = s / 32768.0f;
        } else if (bits == 24) {
            const std::uint8_t* p = src + i * 3;
            std::int32_t s = static_cast<std::int32_t>(p[0]) |
                             (static_cast<std::int32_t>(p[1]) << 8) |
                             (static_cast<std::int32_t>(p[2]) << 16);
            if (s & 0x800000) s |= ~0xFFFFFF;
            v = static_cast<float>(s) / 8388608.0f;
        } else {
            const std::uint32_t raw = readU32(src + i * 4);
            const std::int32_t s = static_cast<std::int32_t>(raw);
            v = static_cast<float>(s) / 2147483648.0f;
        }
        out.samples[i] = std::max(-1.0f, std::min(1.0f, v));
    }
    return WavFormatStatus::Ok;
}

void SoundConfig::parseIni(std::string_view text) {
    auto doc = IniDocument::parse(text);
    for (const auto& section : doc.sections()) {
        SoundDef def;
        bool hasNick = false;
        bool hasFile = false;
        for (const auto& entry : section.entries) {
            if (entry.key == "nickname") {
                def.nickname = entry.value;
                hasNick = true;
            } else if (entry.key == "file") {
                def.file = entry.value;
                hasFile = true;
            } else if (entry.key == "attenuation") {
                try {
                    def.attenuation = std::stof(entry.value);
                } catch (...) {
                }
            } else if (entry.key == "range") {
                auto comma = entry.value.find(',');
                if (comma != std::string::npos) {
                    try {
                        def.rangeMin = std::stof(entry.value.substr(0, comma));
                        def.rangeMax = std::stof(entry.value.substr(comma + 1));
                        def.hasRange = def.rangeMax > def.rangeMin;
                    } catch (...) {
                    }
                }
            }
        }
        if (!hasNick || !hasFile || def.nickname.empty() || def.file.empty()) continue;
        if (index_.find(def.nickname) != index_.end()) continue;
        index_[def.nickname] = defs_.size();
        defs_.push_back(std::move(def));
    }
}

const SoundDef* SoundConfig::find(std::string_view nickname) const {
    auto it = index_.find(std::string(nickname));
    return it == index_.end() ? nullptr : &defs_[it->second];
}

bool Mixer::loadClip(const std::string& name, const std::uint8_t* data, std::size_t size,
                     std::string& error) {
    Clip source;
    const WavFormatStatus status = decodeWav(data, size, source, error);
    if (status != WavFormatStatus::Ok) return false;

    auto resampled = std::make_unique<Clip>();
    resampled->sampleRate = kSampleRate;
    resampled->channels = kChannels;
    resampled->bitsPerSample = 32;
    resampled->formatTag = 1;
    const std::size_t srcFrames = source.samples.size() / static_cast<std::size_t>(source.channels);
    const double ratio = static_cast<double>(source.sampleRate) / kSampleRate;
    const std::size_t outFrames =
        std::max<std::size_t>(1, static_cast<std::size_t>(srcFrames / ratio));
    resampled->samples.resize(outFrames * kChannels);
    for (std::size_t i = 0; i < outFrames; ++i) {
        const double srcPos = static_cast<double>(i) * ratio;
        const std::size_t i0 = std::min(srcFrames - 1, static_cast<std::size_t>(srcPos));
        const std::size_t i1 = std::min(srcFrames - 1, i0 + 1);
        const float frac = static_cast<float>(srcPos - static_cast<double>(i0));
        float l0, l1, r0, r1;
        if (source.channels == 1) {
            l0 = r0 = source.samples[i0];
            l1 = r1 = source.samples[i1];
        } else {
            l0 = source.samples[i0 * 2];
            r0 = source.samples[i0 * 2 + 1];
            l1 = source.samples[i1 * 2];
            r1 = source.samples[i1 * 2 + 1];
        }
        resampled->samples[i * 2] = l0 + (l1 - l0) * frac;
        resampled->samples[i * 2 + 1] = r0 + (r1 - r0) * frac;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = clipIndex_.find(name);
    if (it != clipIndex_.end()) {
        clips_[it->second] = std::move(resampled);
    } else {
        clipIndex_[name] = clips_.size();
        clips_.push_back(std::move(resampled));
    }
    return true;
}

bool Mixer::hasClip(std::string_view name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return clipIndex_.find(std::string(name)) != clipIndex_.end();
}

std::size_t Mixer::clipCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return clips_.size();
}

const Clip* Mixer::clipInfo(std::string_view name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = clipIndex_.find(std::string(name));
    if (it == clipIndex_.end() || it->second >= clips_.size()) return nullptr;
    return clips_[it->second].get();
}

void Mixer::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    clips_.clear();
    clipIndex_.clear();
    voices_.clear();
    loops_.clear();
    for (auto& ring : streams_) ring = StreamRing{};
    played_ = 0;
    dropped_ = 0;
    peakSample_ = 0.0f;
}

bool Mixer::play(std::string_view name, const Vec3* pos, float gain, float rangeMin,
                 float rangeMax, float attenuationDb) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = clipIndex_.find(std::string(name));
    if (it == clipIndex_.end()) return false;
    float left = gain;
    float right = gain;
    if (pos) {
        const float dx = pos->x - listenerPos_.x;
        const float dy = pos->y - listenerPos_.y;
        const float dz = pos->z - listenerPos_.z;
        const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        float att = 1.0f;
        if (rangeMax > rangeMin) {
            if (dist >= rangeMax) {
                att = 0.0f;
            } else if (dist > rangeMin) {
                const float t = (dist - rangeMin) / (rangeMax - rangeMin);
                att = 1.0f - t;
            }
        } else if (dist > 1.0f) {
            att = 1.0f / dist;
        }
        att *= std::pow(10.0f, attenuationDb / 20.0f);
        float pan = 0.0f;
        if (dist > 0.001f) {
            pan = (dx * listenerRight_.x + dy * listenerRight_.y + dz * listenerRight_.z) / dist;
            pan = std::max(-1.0f, std::min(1.0f, pan));
        }
        left *= att * (pan > 0.0f ? 1.0f - pan : 1.0f);
        right *= att * (pan < 0.0f ? 1.0f + pan : 1.0f);
    }
    if (voices_.size() < static_cast<std::size_t>(kMaxVoices)) voices_.resize(kMaxVoices);
    for (auto& voice : voices_) {
        if (voice.active) continue;
        voice.clipIndex = it->second;
        voice.cursor = 0;
        voice.leftGain = left;
        voice.rightGain = right;
        voice.active = true;
        ++played_;
        return true;
    }
    ++dropped_;
    return false;
}

void Mixer::setListener(const Vec3& pos, const Vec3& right) {
    std::lock_guard<std::mutex> lock(mutex_);
    listenerPos_ = pos;
    listenerRight_ = right;
}

bool Mixer::playLoop(std::string_view name, std::string_view clip, float gain, float pitch,
                     float attenuationDb) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = clipIndex_.find(std::string(clip));
    if (it == clipIndex_.end()) return false;
    const float g = gain * std::pow(10.0f, attenuationDb / 20.0f);
    const float p = std::max(0.25f, std::min(4.0f, pitch));
    for (auto& loop : loops_) {
        if (!loop.active || loop.name != name) continue;
        if (loop.clipIndex != it->second) {
            loop.clipIndex = it->second;
            loop.cursor = 0.0;
        }
        loop.gain = g;
        loop.pitch = p;
        return true;
    }
    for (auto& loop : loops_) {
        if (loop.active) continue;
        loop.name = std::string(name);
        loop.clipIndex = it->second;
        loop.cursor = 0.0;
        loop.gain = g;
        loop.pitch = p;
        loop.active = true;
        return true;
    }
    if (loops_.size() < static_cast<std::size_t>(kMaxLoops)) {
        LoopVoice loop;
        loop.name = std::string(name);
        loop.clipIndex = it->second;
        loop.gain = g;
        loop.pitch = p;
        loop.active = true;
        loops_.push_back(std::move(loop));
        return true;
    }
    return false;
}

void Mixer::setLoopParams(std::string_view name, float gain, float pitch) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& loop : loops_) {
        if (!loop.active || loop.name != name) continue;
        loop.gain = gain;
        loop.pitch = std::max(0.25f, std::min(4.0f, pitch));
    }
}

void Mixer::stopLoop(std::string_view name) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& loop : loops_) {
        if (loop.active && loop.name == name) loop.active = false;
    }
}

bool Mixer::validBus(StreamBus bus, std::size_t& index) {
    const int value = static_cast<int>(bus);
    if (value < 0 || value >= 2) return false;
    index = static_cast<std::size_t>(value);
    return true;
}

std::size_t Mixer::pushStream(StreamBus bus, const float* stereoFrames, std::size_t frames) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t index = 0;
    if (!validBus(bus, index) || !stereoFrames || frames == 0) return 0;
    StreamRing& ring = streams_[index];
    if (ring.data.empty()) {
        ring.capacityFrames = kStreamCapacityFrames;
        ring.data.assign(ring.capacityFrames * kChannels, 0.0f);
    }
    const std::size_t freeFrames = ring.capacityFrames - ring.bufferedFrames;
    const std::size_t take = std::min(frames, freeFrames);
    if (take == 0) return 0;
    const std::size_t first = std::min(take, ring.capacityFrames - ring.writeFrame);
    std::memcpy(ring.data.data() + ring.writeFrame * kChannels, stereoFrames,
                first * kChannels * sizeof(float));
    if (take > first) {
        std::memcpy(ring.data.data(), stereoFrames + first * kChannels,
                    (take - first) * kChannels * sizeof(float));
    }
    ring.writeFrame = (ring.writeFrame + take) % ring.capacityFrames;
    ring.bufferedFrames += take;
    return take;
}

void Mixer::clearStream(StreamBus bus) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t index = 0;
    if (!validBus(bus, index)) return;
    StreamRing& ring = streams_[index];
    ring.readFrame = 0;
    ring.writeFrame = 0;
    ring.bufferedFrames = 0;
}

void Mixer::setStreamGain(StreamBus bus, float gain) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t index = 0;
    if (!validBus(bus, index)) return;
    streams_[index].gain = std::max(0.0f, std::min(4.0f, gain));
}

std::size_t Mixer::streamQueuedFrames(StreamBus bus) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t index = 0;
    if (!validBus(bus, index)) return 0;
    return streams_[index].bufferedFrames;
}

void Mixer::setMasterVolume(float volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    masterVolume_ = std::max(0.0f, std::min(1.0f, volume));
}

void Mixer::setMusicVolume(float volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    musicVolume_ = std::max(0.0f, std::min(1.0f, volume));
}

void Mixer::setSfxVolume(float volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    sfxVolume_ = std::max(0.0f, std::min(1.0f, volume));
}

void Mixer::setMuted(bool muted) {
    std::lock_guard<std::mutex> lock(mutex_);
    muted_ = muted;
}

void Mixer::setPaused(bool paused) {
    std::lock_guard<std::mutex> lock(mutex_);
    paused_ = paused;
}

float Mixer::masterVolume() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return masterVolume_;
}

bool Mixer::muted() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return muted_;
}

bool Mixer::paused() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return paused_;
}

void Mixer::render(float* out, int frames) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!out || frames <= 0) return;
    const std::size_t frameCount = static_cast<std::size_t>(frames);
    const std::size_t totalValues = frameCount * kChannels;
    std::fill(out, out + totalValues, 0.0f);

    for (auto& voice : voices_) {
        if (!voice.active) continue;
        const Clip& clip = *clips_[voice.clipIndex];
        const std::size_t clipFrames = clip.samples.size() / kChannels;
        if (paused_ || muted_) {
            voice.cursor += frameCount;
            if (voice.cursor >= clipFrames) voice.active = false;
            continue;
        }
        for (int i = 0; i < frames; ++i) {
            if (voice.cursor >= clipFrames) {
                voice.active = false;
                break;
            }
            out[i * 2] += clip.samples[voice.cursor * 2] * voice.leftGain * masterVolume_ * sfxVolume_;
            out[i * 2 + 1] += clip.samples[voice.cursor * 2 + 1] * voice.rightGain * masterVolume_ * sfxVolume_;
            ++voice.cursor;
        }
    }
    if (paused_) {
        peakSample_ = 0.0f;
        return;
    }
    const bool silent = muted_;

    for (auto& loop : loops_) {
        if (!loop.active) continue;
        const Clip& clip = *clips_[loop.clipIndex];
        const std::size_t clipFrames = clip.samples.size() / kChannels;
        if (clipFrames == 0) {
            loop.active = false;
            continue;
        }
        const float gain = loop.gain * masterVolume_ * sfxVolume_;
        for (int i = 0; i < frames; ++i) {
            if (loop.cursor >= static_cast<double>(clipFrames)) {
                loop.cursor = std::fmod(loop.cursor, static_cast<double>(clipFrames));
            }
            const std::size_t i0 = static_cast<std::size_t>(loop.cursor);
            const std::size_t i1 = (i0 + 1) % clipFrames;
            const float frac =
                static_cast<float>(loop.cursor - static_cast<double>(i0));
            const float l0 = clip.samples[i0 * 2];
            const float r0 = clip.samples[i0 * 2 + 1];
            const float l1 = clip.samples[i1 * 2];
            const float r1 = clip.samples[i1 * 2 + 1];
            if (!silent) {
                out[i * 2] += (l0 + (l1 - l0) * frac) * gain;
                out[i * 2 + 1] += (r0 + (r1 - r0) * frac) * gain;
            }
            loop.cursor += loop.pitch;
        }
    }

    for (std::size_t busIndex = 0; busIndex < streams_.size(); ++busIndex) {
        auto& ring = streams_[busIndex];
        if (ring.bufferedFrames == 0 || ring.data.empty()) continue;
        const std::size_t available = std::min(frameCount, ring.bufferedFrames);
        if (!silent) {
            const float gain = ring.gain * masterVolume_ * (busIndex == 0 ? musicVolume_ : sfxVolume_);
            std::size_t read = ring.readFrame;
            std::size_t outFrame = 0;
            std::size_t remaining = available;
            while (remaining > 0) {
                const std::size_t chunk = std::min(remaining, ring.capacityFrames - read);
                for (std::size_t i = 0; i < chunk; ++i) {
                    const std::size_t dst = (outFrame + i) * kChannels;
                    const std::size_t src = (read + i) * kChannels;
                    out[dst] += ring.data[src] * gain;
                    out[dst + 1] += ring.data[src + 1] * gain;
                }
                read = (read + chunk) % ring.capacityFrames;
                outFrame += chunk;
                remaining -= chunk;
            }
        }
        ring.readFrame = (ring.readFrame + available) % ring.capacityFrames;
        ring.bufferedFrames -= available;
    }

    float peak = 0.0f;
    for (std::size_t i = 0; i < totalValues; ++i) {
        out[i] = std::max(-1.0f, std::min(1.0f, out[i]));
        peak = std::max(peak, std::fabs(out[i]));
    }
    peakSample_ = peak;
}

MixerStats Mixer::stats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    MixerStats stats;
    for (const auto& voice : voices_) {
        if (voice.active) ++stats.activeVoices;
    }
    for (const auto& loop : loops_) {
        if (loop.active) ++stats.activeLoops;
    }
    stats.played = played_;
    stats.dropped = dropped_;
    stats.peakSample = peakSample_;
    if (!streams_[0].data.empty()) stats.musicQueuedFrames = streams_[0].bufferedFrames;
    if (!streams_[1].data.empty()) stats.ambienceQueuedFrames = streams_[1].bufferedFrames;
    return stats;
}

}  // namespace fldata::audio
