#include "fldata/audio.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace fldata::audio;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

void put16(std::vector<std::uint8_t>& b, std::uint16_t v) {
    b.push_back(static_cast<std::uint8_t>(v & 0xff));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}

void put32(std::vector<std::uint8_t>& b, std::uint32_t v) {
    b.push_back(static_cast<std::uint8_t>(v & 0xff));
    b.push_back(static_cast<std::uint8_t>((v >> 8) & 0xff));
    b.push_back(static_cast<std::uint8_t>((v >> 16) & 0xff));
    b.push_back(static_cast<std::uint8_t>((v >> 24) & 0xff));
}

void putTag(std::vector<std::uint8_t>& b, const char* tag) {
    b.insert(b.end(), tag, tag + 4);
}

std::vector<std::uint8_t> wav(std::uint16_t format, std::uint16_t channels,
                              std::uint32_t rate, std::uint16_t bits,
                              const std::vector<std::uint8_t>& data) {
    std::vector<std::uint8_t> b;
    putTag(b, "RIFF");
    put32(b, static_cast<std::uint32_t>(36 + data.size()));
    putTag(b, "WAVE");
    putTag(b, "fmt ");
    put32(b, 16);
    put16(b, format);
    put16(b, channels);
    put32(b, rate);
    const std::uint16_t block = static_cast<std::uint16_t>(channels * (bits / 8));
    put32(b, rate * block);
    put16(b, block);
    put16(b, bits);
    putTag(b, "data");
    put32(b, static_cast<std::uint32_t>(data.size()));
    b.insert(b.end(), data.begin(), data.end());
    return b;
}

std::vector<std::uint8_t> pcm16Mono(std::uint32_t rate, int frames, std::int16_t value) {
    std::vector<std::uint8_t> d;
    for (int i = 0; i < frames; ++i) put16(d, static_cast<std::uint16_t>(value));
    return wav(1, 1, rate, 16, d);
}

void testDecode() {
    Clip out;
    std::string err;
    // 16-bit mono
    auto mono = pcm16Mono(22050, 4, 16384);
    CHECK(decodeWav(mono.data(), mono.size(), out, err) == WavFormatStatus::Ok);
    CHECK(out.sampleRate == 22050 && out.channels == 1 && out.bitsPerSample == 16);
    CHECK(out.samples.size() == 4);
    CHECK(std::fabs(out.samples[0] - 0.5f) < 1e-4f);

    // 8-bit unsigned mono at 8000 Hz
    std::vector<std::uint8_t> d8 = {128, 255, 0};
    auto pcm8 = wav(1, 1, 8000, 8, d8);
    CHECK(decodeWav(pcm8.data(), pcm8.size(), out, err) == WavFormatStatus::Ok);
    CHECK(out.bitsPerSample == 8 && out.samples.size() == 3);
    CHECK(std::fabs(out.samples[0]) < 1e-6f);
    CHECK(out.samples[1] > 0.9f);

    // 16-bit stereo: channels kept interleaved
    std::vector<std::uint8_t> ds;
    put16(ds, 32767);
    put16(ds, static_cast<std::uint16_t>(-32768));
    put16(ds, 0);
    put16(ds, 16384);
    auto stereo = wav(1, 2, 22050, 16, ds);
    CHECK(decodeWav(stereo.data(), stereo.size(), out, err) == WavFormatStatus::Ok);
    CHECK(out.channels == 2 && out.samples.size() == 4);
    CHECK(out.samples[0] > 0.99f && out.samples[1] <= -0.99f);

    // Extra chunk before data and odd-size padding are skipped.
    auto extra = pcm16Mono(22050, 2, 0);
    std::vector<std::uint8_t> withExtra;
    putTag(withExtra, "RIFF");
    put32(withExtra, 60);
    putTag(withExtra, "WAVE");
    putTag(withExtra, "JUNK");
    put32(withExtra, 3);
    withExtra.insert(withExtra.end(), {1, 2, 3, 0});
    withExtra.insert(withExtra.end(), extra.begin() + 12, extra.end());
    CHECK(decodeWav(withExtra.data(), withExtra.size(), out, err) == WavFormatStatus::Ok);
    CHECK(out.samples.size() == 2);
}

void testMalformed() {
    Clip out;
    std::string err;
    CHECK(decodeWav(nullptr, 0, out, err) == WavFormatStatus::Invalid);
    CHECK(err.find("truncated") != std::string::npos);

    const std::uint8_t junk[8] = {'N', 'O', 'P', 'E', 0, 0, 0, 0};
    CHECK(decodeWav(junk, sizeof(junk), out, err) == WavFormatStatus::Invalid);

    auto good = pcm16Mono(22050, 2, 1000);
    // Compressed MPEG Layer III WAV (retail format 0x0055) with garbage payload
    // fails clearly instead of crashing.
    std::vector<std::uint8_t> data = {1, 2, 3, 4};
    auto mp3 = wav(0x0055, 1, 22050, 0, data);
    CHECK(decodeWav(mp3.data(), mp3.size(), out, err) == WavFormatStatus::Invalid);
    CHECK(err.find("MPEG Layer III") != std::string::npos);
    // Other compressed formats stay UnsupportedCompressed.
    auto adpcm = wav(0x0002, 1, 22050, 4, data);
    CHECK(decodeWav(adpcm.data(), adpcm.size(), out, err) ==
          WavFormatStatus::UnsupportedCompressed);
    CHECK(err.find("0x0002") != std::string::npos);

    // Truncated header
    CHECK(decodeWav(good.data(), 10, out, err) == WavFormatStatus::Invalid);
    // Truncated chunk payload
    auto truncated = good;
    truncated.resize(truncated.size() - 1);
    CHECK(decodeWav(truncated.data(), truncated.size(), out, err) == WavFormatStatus::Invalid);
    // Overflowing chunk size must not read past buffer
    auto overflow = good;
    overflow[16] = 0xff;
    overflow[17] = 0xff;
    overflow[18] = 0xff;
    overflow[19] = 0xff;
    CHECK(decodeWav(overflow.data(), overflow.size(), out, err) == WavFormatStatus::Invalid);
    // Missing data chunk
    auto noData = good;
    std::memcpy(noData.data() + 36, "junk", 4);
    CHECK(decodeWav(noData.data(), noData.size(), out, err) == WavFormatStatus::Invalid);
    // Bad channels / rate / block alignment
    std::vector<std::uint8_t> d16 = {0, 0};
    CHECK(decodeWav(wav(1, 0, 22050, 16, d16).data(), wav(1, 0, 22050, 16, d16).size(), out, err) ==
          WavFormatStatus::Invalid);
    auto badAlign = wav(1, 1, 22050, 16, d16);
    badAlign[32] = 4;
    CHECK(decodeWav(badAlign.data(), badAlign.size(), out, err) == WavFormatStatus::Invalid);
    // Unaligned data length
    auto unaligned = wav(1, 1, 22050, 16, {0, 0, 1});
    CHECK(decodeWav(unaligned.data(), unaligned.size(), out, err) == WavFormatStatus::Invalid);
    // Unsupported bit depth
    auto badBits = wav(1, 1, 22050, 4, d16);
    CHECK(decodeWav(badBits.data(), badBits.size(), out, err) == WavFormatStatus::Invalid);
}

void testSoundConfig() {
    const char* ini =
        "[Sound]\n"
        "nickname = fire_laser1\n"
        "file = audio\\sounds\\weapons\\fire_laser1.wav\n"
        "attenuation = -3\n"
        "range = 30, 500\n"
        "\n"
        "[Sound]\n"
        "nickname = bad_entry\n"
        "file =\n"
        "\n"
        "[Sound]\n"
        "nickname = ui_open\n"
        "file = audio\\sounds\\ui\\ui_open_tcd.wav\n";
    SoundConfig cfg;
    cfg.parseIni(ini);
    CHECK(cfg.size() == 2);
    const SoundDef* d = cfg.find("fire_laser1");
    CHECK(d != nullptr);
    if (d) {
        CHECK(d->file.find("fire_laser1.wav") != std::string::npos);
        CHECK(std::fabs(d->attenuation + 3.0f) < 1e-4f);
        CHECK(d->hasRange && d->rangeMin == 30.0f && d->rangeMax == 500.0f);
    }
    CHECK(cfg.find("missing") == nullptr);
    CHECK(cfg.find("bad_entry") == nullptr);
}

void testMixer() {
    Mixer m;
    CHECK(Mixer::kSampleRate == 48000 && Mixer::kChannels == 2);
    // 22050 Hz mono is resampled to 48 kHz stereo.
    auto mono = pcm16Mono(22050, 2205, 12000);
    std::string err;
    CHECK(m.loadClip("shot", mono.data(), mono.size(), err));
    CHECK(m.hasClip("shot"));
    CHECK(m.clipCount() == 1);

    m.setMasterVolume(1.0f);
    CHECK(std::fabs(m.masterVolume() - 1.0f) < 1e-6f);
    CHECK(m.play("shot", nullptr, 1.0f, 0.0f, 0.0f, 0.0f));
    CHECK(!m.play("missing", nullptr, 1.0f, 0.0f, 0.0f, 0.0f));
    std::vector<float> buf(2 * 512);
    m.render(buf.data(), 512);
    float peak = 0.0f;
    for (float s : buf) peak = std::max(peak, std::fabs(s));
    CHECK(peak > 0.3f);
    CHECK(m.stats().played == 1);
    // Rendering again after clip ends produces silence and deactivates voice.
    for (int i = 0; i < 10; ++i) m.render(buf.data(), 512);
    CHECK(m.stats().activeVoices == 0);

    // Positional: far outside range is silent; right side biases right channel.
    m.setListener({0, 0, 0}, {1, 0, 0});
    const Vec3 center{0, 0, 0}, nearRight{50, 0, 0}, farAway{200, 0, 0};
    CHECK(m.play("shot", &center, 1.0f, 0.0f, 100.0f, 0.0f));
    CHECK(m.play("shot", &nearRight, 1.0f, 0.0f, 100.0f, 0.0f));
    CHECK(m.play("shot", &farAway, 1.0f, 0.0f, 100.0f, 0.0f));
    m.render(buf.data(), 64);
    CHECK(std::fabs(buf[0]) > 0.1f);
    // Test right bias in isolation
    Mixer pos;
    CHECK(pos.loadClip("shot", mono.data(), mono.size(), err));
    pos.setMasterVolume(1.0f);
    pos.setListener({0, 0, 0}, {1, 0, 0});
    const Vec3 right{10, 0, 0};
    pos.play("shot", &right, 1.0f, 0.0f, 100.0f, 0.0f);
    pos.render(buf.data(), 64);
    float leftPeak = 0.0f, rightPeak = 0.0f;
    for (int i = 0; i < 64; ++i) {
        leftPeak = std::max(leftPeak, std::fabs(buf[i * 2]));
        rightPeak = std::max(rightPeak, std::fabs(buf[i * 2 + 1]));
    }
    CHECK(rightPeak > leftPeak * 2.0f);

    // Mute and pause produce silence.
    Mixer muted;
    CHECK(muted.loadClip("shot", mono.data(), mono.size(), err));
    muted.play("shot", nullptr, 1.0f, 0.0f, 0.0f, 0.0f);
    muted.setMuted(true);
    muted.render(buf.data(), 64);
    float mp = 0.0f;
    for (int i = 0; i < 64 * 2; ++i) mp = std::max(mp, std::fabs(buf[i]));
    CHECK(mp == 0.0f);
    for (int i = 0; i < 10; ++i) muted.render(buf.data(), 512);
    CHECK(muted.stats().activeVoices == 0);
    muted.setMuted(false);
    muted.play("shot", nullptr, 1.0f, 0.0f, 0.0f, 0.0f);
    muted.setPaused(true);
    muted.render(buf.data(), 64);
    CHECK(muted.paused());
    mp = 0.0f;
    for (int i = 0; i < 64 * 2; ++i) mp = std::max(mp, std::fabs(buf[i]));
    CHECK(mp == 0.0f);

    // Bounds: bad clip rejected without crashing.
    CHECK(!m.loadClip("bad", nullptr, 0, err));

    // Voice pool overflow drops gracefully.
    Mixer pool;
    CHECK(pool.loadClip("shot", mono.data(), mono.size(), err));
    int accepted = 0;
    for (int i = 0; i < Mixer::kMaxVoices + 2; ++i) {
        if (pool.play("shot", nullptr, 1.0f, 0.0f, 0.0f, 0.0f)) ++accepted;
    }
    CHECK(accepted == Mixer::kMaxVoices);
    CHECK(pool.stats().dropped == 2);
}

std::vector<std::uint8_t> readFixture() {
    const std::string path = std::string(FLDATA_TEST_FIXTURE_DIR) + "/sine440_0.5s_mp3.wav";
    std::ifstream in(path, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>());
}

void testMp3Decode() {
    auto bytes = readFixture();
    CHECK(bytes.size() > 1000);
    if (bytes.empty()) return;
    Clip out;
    std::string err;
    CHECK(decodeWav(bytes.data(), bytes.size(), out, err) == WavFormatStatus::Ok);
    CHECK(out.formatTag == 0x0055);
    CHECK(out.channels == 2 && out.sampleRate == 22050);
    CHECK(out.samples.size() > 9000 * 2 && out.samples.size() < 13000 * 2);
    float peak = 0.0f;
    for (float s : out.samples) peak = std::max(peak, std::fabs(s));
    CHECK(peak > 0.1f && peak <= 1.0f);

    Mp3WavInfo info;
    CHECK(probeMp3Wav(bytes.data(), bytes.size(), info, err) == WavFormatStatus::Ok);
    CHECK(info.sampleRate == 22050 && info.channels == 2 && info.dataSize > 1000);
    // Truncated WAV container and garbage frame payload reject cleanly.
    CHECK(probeMp3Wav(bytes.data(), 32, info, err) != WavFormatStatus::Ok);
    auto garbage = wav(0x0055, 2, 22050, 0, {0xde, 0xad, 0xbe, 0xef, 1, 2, 3, 4});
    CHECK(!Mp3WavStream().open(garbage.data(), garbage.size(), err));

    // Streaming decode at 48 kHz stereo, arbitrary chunk size, then rewind.
    Mp3WavStream stream;
    CHECK(stream.open(bytes.data(), bytes.size(), err));
    std::vector<float> chunk;
    std::size_t frames = 0;
    while (true) {
        const std::size_t got = stream.decode(chunk, 512);
        if (got == 0) break;
        CHECK(got <= 512);
        frames += got;
        if (frames > 60000) break;
    }
    CHECK(frames > 18000 && frames < 30000);
    CHECK(stream.done());
    CHECK(stream.errorCount() == 0);
    CHECK(stream.info().sampleRate == 22050 && stream.info().channels == 2);
    stream.rewind();
    CHECK(!stream.done());
    const std::size_t first = stream.decode(chunk, 512);
    CHECK(first == 512);
    float streamPeak = 0.0f;
    for (int i = 0; i < 12; ++i) {
        if (i > 0) stream.decode(chunk, 512);
        for (float s : chunk) streamPeak = std::max(streamPeak, std::fabs(s));
    }
    CHECK(streamPeak > 0.05f);
}

void testLoopsAndStreams() {
    auto bytes = readFixture();
    std::string err;
    Mixer m;
    CHECK(m.loadClip("tone", bytes.data(), bytes.size(), err));
    m.setMasterVolume(1.0f);
    std::vector<float> buf(2 * 4096);

    CHECK(m.playLoop("engine", "tone", 1.0f, 1.0f, 0.0f));
    CHECK(m.stats().activeLoops == 1);
    m.render(buf.data(), 4096);
    float peak = 0.0f;
    for (float s : buf) peak = std::max(peak, std::fabs(s));
    CHECK(peak > 0.05f);
    // Pitch and gain updates apply; stop removes the loop.
    m.setLoopParams("engine", 0.25f, 1.5f);
    m.render(buf.data(), 4096);
    float quietPeak = 0.0f;
    for (float s : buf) quietPeak = std::max(quietPeak, std::fabs(s));
    CHECK(quietPeak > 0.01f && quietPeak < peak);
    m.stopLoop("engine");
    CHECK(m.stats().activeLoops == 0);
    CHECK(!m.playLoop("engine", "missing", 1.0f, 1.0f, 0.0f));

    // Streaming rings: pause freezes consumption, mute drains silently.
    std::vector<float> stereo(2 * 1000);
    for (std::size_t i = 0; i < 1000; ++i) {
        stereo[i * 2] = 0.5f;
        stereo[i * 2 + 1] = -0.5f;
    }
    CHECK(m.pushStream(StreamBus::Music, stereo.data(), 1000) == 1000);
    CHECK(m.stats().musicQueuedFrames == 1000);
    m.setPaused(true);
    m.render(buf.data(), 256);
    CHECK(m.stats().musicQueuedFrames == 1000);
    m.setPaused(false);
    m.setStreamGain(StreamBus::Music, 1.0f);
    m.render(buf.data(), 256);
    CHECK(m.stats().musicQueuedFrames == 744);
    CHECK(std::fabs(buf[0]) > 0.1f && std::fabs(buf[1]) > 0.1f);
    m.setMuted(true);
    m.render(buf.data(), 256);
    float mutedPeak = 0.0f;
    for (std::size_t i = 0; i < 256 * 2; ++i) {
        mutedPeak = std::max(mutedPeak, std::fabs(buf[i]));
    }
    CHECK(mutedPeak == 0.0f);
    CHECK(m.stats().musicQueuedFrames == 488);
    m.setMuted(false);
    m.clearStream(StreamBus::Music);
    CHECK(m.stats().musicQueuedFrames == 0);
    m.clear();
}

}  // namespace

int main() {
    testDecode();
    testMalformed();
    testMp3Decode();
    testLoopsAndStreams();
    testSoundConfig();
    testMixer();
    if (failures) {
        std::fprintf(stderr, "%d audio test(s) failed\n", failures);
        return 1;
    }
    std::printf("audio_test: all checks passed\n");
    return 0;
}
