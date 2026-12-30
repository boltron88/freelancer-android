#include "audio_android.h"

#include <aaudio/AAudio.h>
#include <android/log.h>

#include "fldata/ini.h"
#include "fldata/vfs.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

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

std::string lowerCopy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string upperCopy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

std::string trimCopy(std::string_view v) {
    std::size_t b = 0;
    std::size_t e = v.size();
    while (b < e && std::isspace(static_cast<unsigned char>(v[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(v[e - 1]))) --e;
    return std::string(v.substr(b, e - b));
}

bool iEquals(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
               return std::tolower(x) == std::tolower(y);
           });
}

struct StreamTrack {
    std::string name;
    std::string data;
    std::unique_ptr<fldata::audio::Mp3WavStream> decoder;
    std::thread thread;
    std::atomic<bool> stop{false};
    std::atomic<unsigned long long> frames{0};
    std::atomic<int> errors{0};
};

struct AudioState {
    std::mutex mutex;
    fldata::audio::Mixer mixer;
    fldata::audio::SoundConfig config;
    fldata::audio::SoundConfig musicConfig;
    fldata::audio::SoundConfig ambienceConfig;
    std::unordered_map<std::string, std::string> failedLoads;
    std::unique_ptr<StreamTrack> musicStream;
    std::unique_ptr<StreamTrack> ambienceStream;
    std::string musicName;
    std::string ambienceName;
    std::string sceneKey;
    float engineAtten = 1.0f;
    float engineGain = 0.0f;
    float enginePitch = 1.0f;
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

bool readIniLocked(AudioState& s, const std::string& path, fldata::IniDocument& doc) {
    std::string text;
    std::string error;
    if (!s.vfs || !s.vfs->readFile(path, text, &error)) return false;
    doc = fldata::IniDocument::parse(text);
    return true;
}

std::string resolveBaseMusicLocked(AudioState& s, const std::string& systemNick,
                                   const std::string& base) {
    if (base.empty()) return "";
    const std::string systemDir = "DATA/UNIVERSE/SYSTEMS/" + upperCopy(systemNick) + "/";
    const std::string basePath = systemDir + "BASES/" + lowerCopy(base) + ".ini";
    fldata::IniDocument baseDoc;
    if (!readIniLocked(s, basePath, baseDoc)) {
        ALOGW("audio: base ini missing %s", basePath.c_str());
        return "";
    }
    std::string startRoom;
    if (auto v = baseDoc.getString("BaseInfo", "start_room")) startRoom = trimCopy(*v);
    if (startRoom.empty()) {
        for (const auto& sec : baseDoc.sections()) {
            for (const auto& e : sec.entries) {
                if (iEquals(e.key, "start_room")) {
                    startRoom = trimCopy(e.value);
                    break;
                }
            }
            if (!startRoom.empty()) break;
        }
    }
    std::vector<std::string> roomFiles;
    for (const auto& sec : baseDoc.sections()) {
        if (!iEquals(sec.name, "Room")) continue;
        std::string nick;
        std::string file;
        for (const auto& e : sec.entries) {
            if (iEquals(e.key, "nickname")) nick = trimCopy(e.value);
            if (iEquals(e.key, "file")) file = trimCopy(e.value);
        }
        if (file.empty()) continue;
        if (!startRoom.empty() && iEquals(nick, startRoom)) {
            roomFiles.insert(roomFiles.begin(), file);
        } else {
            roomFiles.push_back(file);
        }
    }
    // Prefer the base's start room; some start rooms (e.g. Manhattan Deck) carry
    // only ambience, so fall back to another room's music for docked BGM.
    for (const std::string& roomFile : roomFiles) {
        fldata::IniDocument roomDoc;
        if (!readIniLocked(s, "DATA/" + normalizePath(roomFile), roomDoc)) continue;
        auto music = roomDoc.getString("Room_Sound", "music");
        if (!music) continue;
        std::string value(*music);
        const std::size_t comma = value.find(',');
        if (comma != std::string::npos) value.erase(comma);
        value = trimCopy(value);
        if (!value.empty() && s.musicConfig.find(value)) return value;
    }
    return "";
}

void resolveFlightMusicLocked(AudioState& s, const std::string& systemNick, std::string& music,
                              std::string& ambience) {
    music.clear();
    ambience.clear();
    const std::string path = "DATA/UNIVERSE/SYSTEMS/" + upperCopy(systemNick) + "/" +
                             lowerCopy(systemNick) + ".ini";
    fldata::IniDocument doc;
    if (readIniLocked(s, path, doc)) {
        if (auto v = doc.getString("Music", "space")) music = trimCopy(*v);
        for (const auto& sec : doc.sections()) {
            if (!iEquals(sec.name, "zone")) continue;
            for (const auto& e : sec.entries) {
                if (!iEquals(e.key, "music")) continue;
                const std::string value = trimCopy(e.value);
                if (!value.empty() && s.ambienceConfig.find(value)) {
                    ambience = value;
                    break;
                }
            }
            if (!ambience.empty()) break;
        }
    } else {
        ALOGW("audio: system ini missing %s", path.c_str());
    }
    if (!music.empty() && !s.musicConfig.find(music)) {
        ALOGW("audio: system space music '%s' not in music.ini", music.c_str());
        music.clear();
    }
    if (music.empty() && s.musicConfig.find("music_li_space")) music = "music_li_space";
    if (ambience.empty() && s.ambienceConfig.find("zone_field_debris")) {
        ambience = "zone_field_debris";
    }
}

void stopStreamLocked(AudioState& s, std::unique_ptr<StreamTrack>& slot,
                      fldata::audio::StreamBus bus) {
    if (slot) {
        slot->stop.store(true);
        if (slot->thread.joinable()) slot->thread.join();
        slot.reset();
    }
    s.mixer.clearStream(bus);
}

bool startStreamLocked(AudioState& s, std::unique_ptr<StreamTrack>& slot,
                       fldata::audio::StreamBus bus, const char* label,
                       const std::string& nickname, const fldata::audio::SoundConfig& cfg,
                       float gainMultiplier) {
    if (nickname.empty() || !s.vfs) return false;
    const fldata::audio::SoundDef* def = cfg.find(nickname);
    if (!def) {
        ALOGW("audio: %s track '%s' not configured", label, nickname.c_str());
        return false;
    }
    auto track = std::make_unique<StreamTrack>();
    track->name = nickname;
    const std::string path = "DATA/" + normalizePath(def->file);
    std::string error;
    if (!s.vfs->readFile(path, track->data, &error)) {
        ALOGW("audio: %s track %s read failed %s: %s", label, nickname.c_str(), path.c_str(),
              error.c_str());
        return false;
    }
    track->decoder = std::make_unique<fldata::audio::Mp3WavStream>();
    if (!track->decoder->open(reinterpret_cast<const std::uint8_t*>(track->data.data()),
                              track->data.size(), error)) {
        ALOGW("audio: %s track %s decode open failed: %s", label, nickname.c_str(),
              error.c_str());
        return false;
    }
    const float gain =
        std::clamp(std::pow(10.0f, def->attenuation / 20.0f) * gainMultiplier, 0.0f, 1.0f);
    s.mixer.setStreamGain(bus, gain);
    StreamTrack* raw = track.get();
    track->thread = std::thread([&s, raw, bus]() {
        std::vector<float> out;
        while (!raw->stop.load()) {
            const std::size_t got = raw->decoder->decode(out, 4096);
            if (got == 0) {
                if (raw->decoder->done()) {
                    raw->errors.store(raw->decoder->errorCount());
                    raw->decoder->rewind();
                    continue;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue;
            }
            raw->frames.fetch_add(got);
            std::size_t offset = 0;
            while (offset < got && !raw->stop.load()) {
                const std::size_t pushed =
                    s.mixer.pushStream(bus, out.data() + offset * 2, got - offset);
                offset += pushed;
                if (pushed == 0) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
            }
        }
    });
    ALOGI("audio: %s track=%s file=%s bytes=%zu srcRate=%d channels=%d queuedGain=%.2f "
          "plugin=minimp3",
          label, nickname.c_str(), path.c_str(), track->data.size(),
          track->decoder->info().sampleRate, track->decoder->info().channels, gain);
    slot = std::move(track);
    return true;
}

}  // namespace

void AndroidAudio::init(fldata::Vfs* vfs, float volume, bool muted) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.stream) closeStreamLocked();
    stopStreamLocked(s, s.musicStream, fldata::audio::StreamBus::Music);
    stopStreamLocked(s, s.ambienceStream, fldata::audio::StreamBus::Ambience);
    s.mixer.clear();
    s.config = fldata::audio::SoundConfig{};
    s.musicConfig = fldata::audio::SoundConfig{};
    s.ambienceConfig = fldata::audio::SoundConfig{};
    s.musicName.clear();
    s.ambienceName.clear();
    s.sceneKey.clear();
    s.engineAtten = 1.0f;
    s.engineGain = 0.0f;
    s.enginePitch = 1.0f;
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
    struct ExtraConfig {
        const char* path;
        const char* label;
        fldata::audio::SoundConfig* dst;
    };
    const ExtraConfig extras[] = {
        {"DATA/AUDIO/music.ini", "music", &s.musicConfig},
        {"DATA/AUDIO/ambience_sounds.ini", "ambience", &s.ambienceConfig},
        {"DATA/AUDIO/gf_sounds.ini", "ambience", &s.ambienceConfig},
    };
    for (const ExtraConfig& extra : extras) {
        std::string text;
        std::string error;
        if (!vfs->readFile(extra.path, text, &error)) {
            ALOGW("audio: config %s missing: %s", extra.path, error.c_str());
            continue;
        }
        const size_t before = extra.dst->size();
        extra.dst->parseIni(text);
        ALOGI("audio: parsed %s entries=%zu", extra.path, extra.dst->size() - before);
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
    // Retail MPEG-Layer-III clips now decode through vendored minimp3.
    ensureClipLocked("hud_button_select");
    ensureClipLocked("engine_playership");
    ALOGI("audio: config entries=%zu music=%zu ambience=%zu preloaded=%zu clips=%zu",
          s.config.size(), s.musicConfig.size(), s.ambienceConfig.size(), loaded,
          s.mixer.clipCount());
    openStreamLocked();
}

void AndroidAudio::shutdown() {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    ALOGI("audio: shutdown events=%llu missing=%llu skipped=%llu musicFrames=%llu "
          "ambienceFrames=%llu",
          s.playedEvents, s.missingEvents,
          static_cast<unsigned long long>(s.mixer.stats().dropped),
          s.musicStream ? s.musicStream->frames.load() : 0ULL,
          s.ambienceStream ? s.ambienceStream->frames.load() : 0ULL);
    stopStreamLocked(s, s.musicStream, fldata::audio::StreamBus::Music);
    stopStreamLocked(s, s.ambienceStream, fldata::audio::StreamBus::Ambience);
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

void AndroidAudio::setBusVolumes(float music, float sfx) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.mixer.setMusicVolume(music);
    s.mixer.setSfxVolume(sfx);
    ALOGI("audio: music=%.2f sfx=%.2f", music, sfx);
}

void AndroidAudio::setListener(const fldata::audio::Vec3& pos, const fldata::audio::Vec3& right) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.mixer.setListener(pos, right);
}

void AndroidAudio::updateScene(bool docked, const std::string& base,
                               const std::string& systemNick, float throttle) {
    auto& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (!s.initialized || !s.vfs) return;
    std::string key;
    key.reserve(systemNick.size() + base.size() + 8);
    key.push_back(docked ? '1' : '0');
    key.push_back(':');
    key += systemNick;
    key.push_back(':');
    if (docked) key += base;
    if (key != s.sceneKey) {
        std::string desiredMusic;
        std::string desiredAmbience;
        if (docked) {
            desiredMusic = resolveBaseMusicLocked(s, systemNick, base);
        } else {
            resolveFlightMusicLocked(s, systemNick, desiredMusic, desiredAmbience);
        }
        ALOGI("audio: scene %s system=%s base=%s music=%s ambience=%s",
              docked ? "docked" : "flight", systemNick.c_str(), base.c_str(),
              desiredMusic.c_str(), desiredAmbience.c_str());
        if (desiredMusic != s.musicName) {
            ALOGI("audio: music switch (hard cut) %s -> %s", s.musicName.c_str(),
                  desiredMusic.c_str());
            stopStreamLocked(s, s.musicStream, fldata::audio::StreamBus::Music);
            s.musicName = desiredMusic;
            if (!desiredMusic.empty()) {
                startStreamLocked(s, s.musicStream, fldata::audio::StreamBus::Music, "music",
                                  desiredMusic, s.musicConfig, 1.0f);
            }
        }
        if (desiredAmbience != s.ambienceName) {
            ALOGI("audio: ambience switch (hard cut) %s -> %s", s.ambienceName.c_str(),
                  desiredAmbience.c_str());
            stopStreamLocked(s, s.ambienceStream, fldata::audio::StreamBus::Ambience);
            s.ambienceName = desiredAmbience;
            if (!desiredAmbience.empty()) {
                startStreamLocked(s, s.ambienceStream, fldata::audio::StreamBus::Ambience,
                                  "ambience", desiredAmbience, s.ambienceConfig, 1.0f);
            }
        }
        if (docked) {
            s.mixer.stopLoop("engine");
            s.engineGain = 0.0f;
            s.enginePitch = 1.0f;
            s.engineAtten = 1.0f;
        } else {
            const fldata::audio::SoundDef* def = s.config.find("engine_li_fighter_loop");
            if (def) {
                s.engineAtten = std::pow(10.0f, def->attenuation / 20.0f);
                if (ensureClipLocked("engine_li_fighter_loop")) {
                    s.mixer.playLoop("engine", "engine_li_fighter_loop", 1.0f, 1.0f,
                                     def->attenuation);
                }
            } else {
                ALOGW("audio: engine loop definition missing");
            }
        }
        s.sceneKey = key;
    }
    if (!docked) {
        const float t = std::clamp(throttle, 0.0f, 1.0f);
        s.engineGain = s.engineAtten * (0.12f + 0.38f * t);
        s.enginePitch = 0.75f + 0.65f * t;
        s.mixer.setLoopParams("engine", s.engineGain, s.enginePitch);
    }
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
    const std::string music = s.musicName.empty() ? "-" : s.musicName;
    const std::string ambience = s.ambienceName.empty() ? "-" : s.ambienceName;
    ALOGI("audio: status stream=%d state=%d volume=%.2f muted=%d clips=%zu active=%d loops=%d "
          "playedEvents=%llu missingEvents=%llu dropped=%llu peak=%.3f "
          "music=%s musicQueued=%zu musicFrames=%llu musicErrors=%d "
          "ambience=%s ambienceQueued=%zu ambienceFrames=%llu ambienceErrors=%d "
          "engineGain=%.2f enginePitch=%.2f scene=%s",
          s.stream ? 1 : 0, s.stream ? AAudioStream_getState(s.stream) : -1, s.volume,
          s.muted ? 1 : 0, s.mixer.clipCount(), stats.activeVoices, stats.activeLoops,
          s.playedEvents, s.missingEvents,
          static_cast<unsigned long long>(stats.dropped), stats.peakSample, music.c_str(),
          stats.musicQueuedFrames,
          s.musicStream ? s.musicStream->frames.load() : 0ULL,
          s.musicStream ? s.musicStream->errors.load() : 0, ambience.c_str(),
          stats.ambienceQueuedFrames,
          s.ambienceStream ? s.ambienceStream->frames.load() : 0ULL,
          s.ambienceStream ? s.ambienceStream->errors.load() : 0, s.engineGain, s.enginePitch,
          s.sceneKey.c_str());
}
