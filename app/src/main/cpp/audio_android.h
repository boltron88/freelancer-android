#pragma once

#include <string>

#include "fldata/audio.h"

namespace fldata {
class Vfs;
}

// Native AAudio output backed by the PCM-only fldata mixer.
class AndroidAudio {
public:
    static void init(fldata::Vfs* vfs, float volume, bool muted);
    static void shutdown();
    static void setPaused(bool paused);
    static void setVolume(float volume);
    static void setMuted(bool muted);
    static void setBusVolumes(float music, float sfx);
    static void setListener(const fldata::audio::Vec3& pos, const fldata::audio::Vec3& right);
    // Updates flight/docked scene music, space ambience, and engine loop.
    static void updateScene(bool docked, const std::string& base,
                            const std::string& systemNick, float throttle);
    static void play(const std::string& nickname, const fldata::audio::Vec3* pos = nullptr,
                     float gain = 1.0f);
    static void logStatus();
};
