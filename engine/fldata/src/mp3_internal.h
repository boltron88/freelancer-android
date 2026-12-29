#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace fldata::audio {

// Decodes a RIFF WAVE data chunk carrying MPEG Layer III frames (format 0x0055)
// into source-rate interleaved float PCM. Used by decodeWav for preloaded clips.
bool decodeMp3WavPcm(const std::uint8_t* data, std::size_t size, std::vector<float>& pcm,
                     int& sampleRate, int& channels, std::string& error);

}  // namespace fldata::audio
