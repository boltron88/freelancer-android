#include "fldata/audio.h"
#include "mp3_internal.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wshadow"
#endif
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#include "minimp3.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace fldata::audio {
namespace {

constexpr std::uint16_t kMp3FormatTag = 0x0055;

std::uint16_t readU16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

std::uint32_t readU32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

struct WavChunk {
    int formatTag = 0;
    int channels = 0;
    int sampleRate = 0;
    std::size_t dataOffset = 0;
    std::size_t dataSize = 0;
};

// Parses RIFF/WAVE chunk layout and keeps the fmt + data payload bounds.
bool parseWavChunks(const std::uint8_t* data, std::size_t size, WavChunk& out,
                    std::string& error) {
    if (!data || size < 12 || std::memcmp(data, "RIFF", 4) != 0 ||
        std::memcmp(data + 8, "WAVE", 4) != 0) {
        error = "WAV: missing RIFF/WAVE header";
        return false;
    }
    bool haveFmt = false;
    bool haveData = false;
    std::size_t pos = 12;
    while (pos + 8 <= size) {
        const std::uint8_t* id = data + pos;
        const std::uint32_t chunkSize = readU32(data + pos + 4);
        const std::size_t chunkData = pos + 8;
        if (chunkSize > size - chunkData) {
            error = "WAV: truncated chunk payload";
            return false;
        }
        if (std::memcmp(id, "fmt ", 4) == 0) {
            if (chunkSize < 16) {
                error = "WAV: short fmt chunk";
                return false;
            }
            out.formatTag = readU16(data + chunkData);
            out.channels = readU16(data + chunkData + 2);
            out.sampleRate = static_cast<int>(readU32(data + chunkData + 4));
            if (out.formatTag == 0xFFFE && chunkSize >= 40) {
                out.formatTag = readU16(data + chunkData + 24);
            }
            haveFmt = true;
        } else if (std::memcmp(id, "data", 4) == 0) {
            out.dataOffset = chunkData;
            out.dataSize = chunkSize;
            haveData = true;
            break;
        }
        const std::size_t advance = chunkSize + (chunkSize & 1u);
        if (advance < chunkSize || advance > size - chunkData) break;
        pos = chunkData + advance;
    }
    if (!haveFmt) {
        error = "WAV: missing fmt chunk";
        return false;
    }
    if (out.formatTag != kMp3FormatTag) {
        error = "WAV: fmt is not MPEG Layer III (0x0055)";
        return false;
    }
    if (out.channels < 1 || out.channels > 2) {
        error = "WAV: unsupported MP3 channel count";
        return false;
    }
    if (out.sampleRate < 8000 || out.sampleRate > 96000) {
        error = "WAV: invalid MP3 sample rate";
        return false;
    }
    if (!haveData || out.dataSize == 0) {
        error = "WAV: missing or empty data chunk";
        return false;
    }
    return true;
}

}  // namespace

struct Mp3WavStream::Impl {
    const std::uint8_t* data = nullptr;
    WavChunk chunk;
    Mp3WavInfo info;
    mp3dec_t dec{};
    std::size_t pos = 0;
    std::vector<float> sourceFrames;  // Interleaved stereo source-rate frames.
    double resampleCursor = 0.0;
    std::vector<float> pending;  // Interleaved stereo 48 kHz frames awaiting copy-out.
    bool done = false;
    int errors = 0;
    bool opened = false;
};

WavFormatStatus probeMp3Wav(const std::uint8_t* data, std::size_t size, Mp3WavInfo& out,
                            std::string& error) {
    WavChunk chunk;
    if (!parseWavChunks(data, size, chunk, error)) {
        return WavFormatStatus::Invalid;
    }
    if (chunk.dataOffset > size || chunk.dataSize > size - chunk.dataOffset) {
        error = "WAV: MP3 data chunk exceeds file bounds";
        return WavFormatStatus::Invalid;
    }
    mp3dec_t dec;
    mp3dec_init(&dec);
    mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    mp3dec_frame_info_t frame{};
    const int samples = mp3dec_decode_frame(&dec, data + chunk.dataOffset,
                                            static_cast<int>(std::min<std::size_t>(
                                                chunk.dataSize, 0x7FFFFFFFu)),
                                            pcm, &frame);
    if (samples <= 0 || frame.frame_bytes <= 0 || frame.channels < 1 || frame.channels > 2 ||
        frame.hz < 8000 || frame.hz > 96000) {
        error = "WAV: no valid MPEG Layer III frame in data chunk";
        return WavFormatStatus::Invalid;
    }
    out.sampleRate = frame.hz;
    out.channels = frame.channels;
    out.dataOffset = chunk.dataOffset;
    out.dataSize = chunk.dataSize;
    return WavFormatStatus::Ok;
}

Mp3WavStream::Mp3WavStream() = default;
Mp3WavStream::~Mp3WavStream() = default;

bool Mp3WavStream::open(const std::uint8_t* data, std::size_t size, std::string& error) {
    if (!impl_) impl_ = std::make_unique<Impl>();
    Impl& s = *impl_;
    s = Impl{};
    Mp3WavInfo info;
    if (probeMp3Wav(data, size, info, error) != WavFormatStatus::Ok) return false;
    s.data = data;
    s.info = info;
    s.chunk.formatTag = kMp3FormatTag;
    s.chunk.channels = info.channels;
    s.chunk.sampleRate = info.sampleRate;
    s.chunk.dataOffset = info.dataOffset;
    s.chunk.dataSize = info.dataSize;
    mp3dec_init(&s.dec);
    s.pos = info.dataOffset;
    s.opened = true;
    s.done = false;
    s.errors = 0;
    return true;
}

void Mp3WavStream::rewind() {
    if (!impl_ || !impl_->opened) return;
    Impl& s = *impl_;
    mp3dec_init(&s.dec);
    s.pos = s.info.dataOffset;
    s.sourceFrames.clear();
    s.resampleCursor = 0.0;
    s.pending.clear();
    s.done = false;
    s.errors = 0;
}

std::size_t Mp3WavStream::decode(std::vector<float>& out, std::size_t maxFrames) {
    out.clear();
    if (!impl_ || !impl_->opened || maxFrames == 0) return 0;
    Impl& s = *impl_;
    const std::size_t dataEnd = s.info.dataOffset + s.info.dataSize;
    const double step = static_cast<double>(s.info.sampleRate) / Mixer::kSampleRate;
    mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    std::vector<float> frameStereo;

    auto resampleAvailable = [&]() {
        const std::size_t totalFrames = s.sourceFrames.size() / 2;
        while (s.resampleCursor + 1.0 < static_cast<double>(totalFrames) &&
               s.pending.size() / 2 < maxFrames) {
            const std::size_t i0 = static_cast<std::size_t>(s.resampleCursor);
            const float frac = static_cast<float>(s.resampleCursor - static_cast<double>(i0));
            const float l0 = s.sourceFrames[i0 * 2];
            const float r0 = s.sourceFrames[i0 * 2 + 1];
            const float l1 = s.sourceFrames[(i0 + 1) * 2];
            const float r1 = s.sourceFrames[(i0 + 1) * 2 + 1];
            s.pending.push_back(l0 + (l1 - l0) * frac);
            s.pending.push_back(r0 + (r1 - r0) * frac);
            s.resampleCursor += step;
        }
        const std::size_t drop =
            std::min<std::size_t>(static_cast<std::size_t>(s.resampleCursor),
                                  totalFrames > 0 ? totalFrames - 1 : 0);
        if (drop > 0) {
            s.sourceFrames.erase(s.sourceFrames.begin(),
                                 s.sourceFrames.begin() + static_cast<std::ptrdiff_t>(drop * 2));
            s.resampleCursor -= static_cast<double>(drop);
        }
    };

    while (s.pending.size() / 2 < maxFrames && !s.done) {
        if (s.pos >= dataEnd) {
            s.done = true;
            break;
        }
        const std::size_t remaining = dataEnd - s.pos;
        const int decodeBytes = static_cast<int>(std::min<std::size_t>(remaining, 0x7FFFFFFFu));
        mp3dec_frame_info_t frame{};
        const int samples =
            mp3dec_decode_frame(&s.dec, s.data + s.pos, decodeBytes, pcm, &frame);
        if (frame.frame_bytes <= 0 || static_cast<std::size_t>(frame.frame_bytes) > remaining) {
            s.done = true;
            ++s.errors;
            break;
        }
        s.pos += static_cast<std::size_t>(frame.frame_bytes);
        if (samples <= 0) {
            ++s.errors;
            continue;
        }
        if (frame.hz != s.info.sampleRate || frame.channels != s.info.channels) {
            ++s.errors;
            continue;
        }
        frameStereo.resize(static_cast<std::size_t>(samples) * 2);
        if (frame.channels == 1) {
            for (int i = 0; i < samples; ++i) {
                const float v = static_cast<float>(pcm[i]) / 32768.0f;
                frameStereo[static_cast<std::size_t>(i) * 2] = v;
                frameStereo[static_cast<std::size_t>(i) * 2 + 1] = v;
            }
        } else {
            for (int i = 0; i < samples * 2; ++i) {
                frameStereo[static_cast<std::size_t>(i)] =
                    static_cast<float>(pcm[i]) / 32768.0f;
            }
        }
        s.sourceFrames.insert(s.sourceFrames.end(), frameStereo.begin(), frameStereo.end());
        resampleAvailable();
    }
    resampleAvailable();

    const std::size_t availableFrames = s.pending.size() / 2;
    const std::size_t take = std::min(maxFrames, availableFrames);
    out.assign(s.pending.begin(), s.pending.begin() + static_cast<std::ptrdiff_t>(take * 2));
    s.pending.erase(s.pending.begin(), s.pending.begin() + static_cast<std::ptrdiff_t>(take * 2));
    return take;
}

bool Mp3WavStream::done() const noexcept {
    return !impl_ || impl_->done;
}

const Mp3WavInfo& Mp3WavStream::info() const noexcept {
    static const Mp3WavInfo empty{};
    return impl_ ? impl_->info : empty;
}

int Mp3WavStream::errorCount() const noexcept {
    return impl_ ? impl_->errors : 0;
}

bool decodeMp3WavPcm(const std::uint8_t* data, std::size_t size, std::vector<float>& pcm,
                     int& sampleRate, int& channels, std::string& error) {
    WavChunk chunk;
    if (!parseWavChunks(data, size, chunk, error)) return false;
    if (chunk.dataOffset > size || chunk.dataSize > size - chunk.dataOffset) {
        error = "WAV: MP3 data chunk exceeds file bounds";
        return false;
    }
    const std::size_t dataEnd = chunk.dataOffset + chunk.dataSize;
    std::size_t pos = chunk.dataOffset;
    mp3dec_t dec;
    mp3dec_init(&dec);
    mp3d_sample_t framePcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    pcm.clear();
    pcm.reserve(chunk.dataSize * 8);
    int outRate = 0;
    int outChannels = 0;
    std::uint64_t totalFrames = 0;
    int framesSeen = 0;
    while (pos < dataEnd) {
        const std::size_t remaining = dataEnd - pos;
        mp3dec_frame_info_t frame{};
        const int samples = mp3dec_decode_frame(
            &dec, data + pos, static_cast<int>(std::min<std::size_t>(remaining, 0x7FFFFFFFu)),
            framePcm, &frame);
        if (frame.frame_bytes <= 0 || static_cast<std::size_t>(frame.frame_bytes) > remaining) {
            break;
        }
        pos += static_cast<std::size_t>(frame.frame_bytes);
        if (samples <= 0) continue;
        if (framesSeen == 0) {
            outRate = frame.hz;
            outChannels = frame.channels;
            if (outRate < 8000 || outRate > 96000 || outChannels < 1 || outChannels > 2) {
                error = "WAV: invalid MPEG Layer III stream parameters";
                return false;
            }
        } else if (frame.hz != outRate || frame.channels != outChannels) {
            continue;
        }
        ++framesSeen;
        totalFrames += static_cast<std::uint64_t>(samples);
        const std::uint64_t maxFrames =
            static_cast<std::uint64_t>(outRate) * 120u;
        if (totalFrames > maxFrames) {
            error = "WAV: duration out of range";
            return false;
        }
        const std::size_t values = static_cast<std::size_t>(samples) * outChannels;
        const std::size_t base = pcm.size();
        pcm.resize(base + values);
        for (std::size_t i = 0; i < values; ++i) {
            pcm[base + i] = std::max(-1.0f, static_cast<float>(framePcm[i]) / 32768.0f);
        }
    }
    if (framesSeen == 0 || pcm.empty()) {
        error = "WAV: no decodable MPEG Layer III frames";
        return false;
    }
    sampleRate = outRate;
    channels = outChannels;
    return true;
}

}  // namespace fldata::audio
