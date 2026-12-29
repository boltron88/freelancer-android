#include "audio_android.h"

#include <aaudio/AAudio.h>
#include <android/log.h>

#include "fldata/vfs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <mutex>
#include <string>
#include <unordered_map>

#define AUDIO_TAG "FLAUDIO"
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, AUDIO_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, AUDIO_TAG, __VA_ARGS__)

namespace {

constexpr int kSampleRate = 48000;
constexpr int kChannels = 2;

std::string normalizePath(std::string p) {
    for (char& c : p) {
        if (c == '\\') c = '/';
    }
    std::transform(p.begin(), p.end(), p.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return p;
}

struct AudioState {
    std::mutex mutex;
    fldata::audio::Mixer mixer;
    fldata::audio::SoundConfig config;
    std::unordered_map<std::string, std::string> failedLoads;
    fldata::Vfs* vfs = nullptr;
    AAudioStream* stream = nullptr;
    bool initialized = false;
    bool paused = false;
    bool muted = false;
    float volume = 0.8f;
    unsigned long long playedEvents = 0;
    unsigned long long missingEvents = 0;
};

AudioState& state() {
    static AudioState s;
    return s;
}

aaudio_data_callback_result_t dataCallback(AAudioStream*, void*, void* audioData, int32_t frames) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.mixer.render(static_cast<float*>(audioData), frames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void errorCallback(AAudioStream*, void*, aaudio_result_t error) {
    ALOGW("audio: AAudio stream error %d (%s)", static_cast<int>(error),
          AAudio_convertResultToText(error));
}

bool openStreamLocked() {
    auto& s = state();
    AAudioStreamBuilder* builder = nullptr;
    aaudio_result_t res = AAudio_createStreamBuilder(&builder);
    if (res != AAUDIO_OK || !builder) {
        ALOGW("audio: AAudio_createStreamBuilder failed %d", static_cast<int>(res));
        return false;
    }
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(builder, kChannels);
    AAudioStreamBuilder_setSampleRate(builder, kSampleRate);
    AAudioStreamBuilder_setDataCallback(builder, dataCallback, nullptr);
    AAudioStreamBuilder_setErrorCallback(builder, errorCallback, nullptr);
    res = AAudioStreamBuilder_openStream(builder, &s.stream);
    if (res != AAUDIO_OK || !s.stream) {
        ALOGW("audio: low-latency open failed %d (%s), retrying normal", static_cast<int>(res),
              AAudio_convertResultToText(res));
        s.stream = nullptr;
        AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_NONE);
        res = AAudioStreamBuilder_openStream(builder, &s.stream);
    }
    AAudioStreamBuilder_delete(builder);
    if (res != AAUDIO_OK || !s.stream) {
        ALOGW("audio: AAudio open failed %d (%s)", static_cast<int>(res),
              AAudio_convertResultToText(res));
        s.stream = nullptr;
        return false;
    }
    ALOGI("audio: AAudio stream open rate=%d channels=%d format=%d state=%d",
          AAudioStream_getSampleRate(s.stream), AAudioStream_getChannelCount(s.stream),
          AAudioStream_getFormat(s.stream), AAudioStream_getState(s.stream));
    if (s.paused) return true;
    res = AAudioStream_requestStart(s.stream);
    if (res != AAUDIO_OK) {
        ALOGW("audio: AAudio requestStart failed %d (%s)", static_cast<int>(res),
              AAudio_convertResultToText(res));
        return false;
    }
    ALOGI("audio: AAudio stream started state=%d", AAudioStream_getState(s.stream));
    return true;
}

void closeStreamLocked() {
    auto& s = state();
    if (!s.stream) return;
    AAudioStream_requestStop(s.stream);
    AAudioStream_close(s.stream);
    s.stream = nullptr;
}

bool loadClipLocked(const std::string& nickname, const std::string& virtualPath) {
    auto& s = state();
    if (!s.vfs) return false;
    if (s.mixer.hasClip(nickname)) return true;
    auto bad = s.failedLoads.find(nickname);
    if (bad != s.failedLoads.end()) return false;
    std::string bytes;
    std::string error;
    if (!s.vfs->readFile(virtualPath, bytes, &error)) {
        s.failedLoads[nickname] = "read: " + error;
        ALOGW("audio: clip %s missing (%s): %s", nickname.c_str(), virtualPath.c_str(),
              error.c_str());
        return false;
    }
    if (!s.mixer.loadClip(nickname, reinterpret_cast<const std::uint8_t*>(bytes.data()),
                          bytes.size(), error)) {
        s.failedLoads[nickname] = "decode: " + error;
        ALOGW("audio: clip %s skipped: %s", nickname.c_str(), error.c_str());
        return false;
    }
    const fldata::audio::Clip* clip = s.mixer.clipInfo(nickname);
    ALOGI("audio: clip %s loaded %s (%d Hz, %d ch, %d bit, %zu samples)",
          nickname.c_str(), virtualPath.c_str(), clip ? clip->sampleRate : 0,
          clip ? clip->channels : 0, clip ? clip->bitsPerSample : 0,
          clip ? clip->samples.size() : 0);
    return true;
}

bool ensureClipLocked(const std::string& nickname) {
    auto& s = state();
    if (s.mixer.hasClip(nickname)) return true;
    const fldata::audio::SoundDef* def = s.config.find(nickname);
    if (!def) return false;
    return loadClipLocked(nickname, "DATA/" + normalizePath(def->file));
}

}  // namespace

void AndroidAudio::init(fldata::Vfs* vfs, float volume, bool muted) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.stream) closeStreamLocked();
    s.mixer.clear();
    s.config = fldata::audio::SoundConfig{};
    s.failedLoads.clear();
    s.vfs = vfs;
    s.volume = std::clamp(volume, 0.0f, 1.0f);
    s.muted = muted;
    s.mixer.setMasterVolume(s.volume);
    s.mixer.setMuted(s.muted);
    s.mixer.setPaused(s.paused);
    s.initialized = true;
    s.playedEvents = 0;
    s.missingEvents = 0;

    if (!vfs || vfs->empty()) {
        ALOGW("audio: no imported data tree, audio disabled");
        return;
    }
    const char* configs[] = {
        "DATA/AUDIO/interface_sounds.ini",
        "DATA/AUDIO/engine_sounds.ini",
        "DATA/AUDIO/sounds.ini",
    };
    for (const char* path : configs) {
        std::string text;
        std::string error;
        if (!vfs->readFile(path, text, &error)) {
            ALOGW("audio: config %s missing: %s", path, error.c_str());
            continue;
        }
        const size_t before = s.config.size();
        s.config.parseIni(text);
        ALOGI("audio: parsed %s entries=%zu", path, s.config.size() - before);
    }

    const char* preload[] = {
        "fire_laser1", "fire_laser2", "ui_gain_level",
        "ui_use_shield_battery_success", "ui_use_nanobots_success",
        "ui_effects_test", "tl_ring_whoosh",
    };
    size_t loaded = 0;
    for (const char* nick : preload) {
        if (ensureClipLocked(nick)) ++loaded;
    }
    if (loadClipLocked("ui_click", "DATA/AUDIO/2pop01.wav")) ++loaded;
    // MPEG-Layer-III WAVs are intentionally reported once as unsupported diagnostics.
    ensureClipLocked("hud_button_select");
    ensureClipLocked("engine_playership");
    ALOGI("audio: config entries=%zu preloaded=%zu supported_clips=%zu",
          s.config.size(), loaded, s.mixer.clipCount());
    openStreamLocked();
}

void AndroidAudio::shutdown() {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    ALOGI("audio: shutdown events=%llu missing=%llu skipped=%llu",
          s.playedEvents, s.missingEvents,
          static_cast<unsigned long long>(s.mixer.stats().dropped));
    closeStreamLocked();
    s.initialized = false;
    s.vfs = nullptr;
}

void AndroidAudio::setPaused(bool paused) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.paused = paused;
    s.mixer.setPaused(paused);
    if (!s.stream) return;
    const aaudio_result_t res = paused ? AAudioStream_requestPause(s.stream)
                                       : AAudioStream_requestStart(s.stream);
    ALOGI("audio: %s res=%d state=%d", paused ? "paused" : "resumed", static_cast<int>(res),
          AAudioStream_getState(s.stream));
}

void AndroidAudio::setVolume(float volume) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.volume = std::clamp(volume, 0.0f, 1.0f);
    s.mixer.setMasterVolume(s.volume);
    ALOGI("audio: volume=%.2f", s.volume);
}

void AndroidAudio::setMuted(bool muted) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.muted = muted;
    s.mixer.setMuted(muted);
    ALOGI("audio: muted=%d", muted ? 1 : 0);
}

void AndroidAudio::setListener(const fldata::audio::Vec3& pos, const fldata::audio::Vec3& right) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.mixer.setListener(pos, right);
}

void AndroidAudio::play(const std::string& nickname, const fldata::audio::Vec3* pos, float gain) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (!s.initialized) return;
    if (!s.mixer.hasClip(nickname) && !ensureClipLocked(nickname)) {
        ++s.missingEvents;
        return;
    }
    const fldata::audio::SoundDef* def = s.config.find(nickname);
    const float attenuation = def ? def->attenuation : 0.0f;
    const float minRange = def ? def->rangeMin : 0.0f;
    const float maxRange = def ? def->rangeMax : 0.0f;
    if (s.mixer.play(nickname, pos, gain, minRange, maxRange, attenuation)) {
        ++s.playedEvents;
    } else {
        ++s.missingEvents;
    }
}

void AndroidAudio::logStatus() {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    const auto stats = s.mixer.stats();
    ALOGI("audio: status stream=%d state=%d volume=%.2f muted=%d clips=%zu active=%d "
          "playedEvents=%llu missingEvents=%llu dropped=%llu peak=%.3f",
          s.stream ? 1 : 0, s.stream ? AAudioStream_getState(s.stream) : -1, s.volume,
          s.muted ? 1 : 0, s.mixer.clipCount(), stats.activeVoices, s.playedEvents,
          s.missingEvents, static_cast<unsigned long long>(stats.dropped), stats.peakSample);
}
