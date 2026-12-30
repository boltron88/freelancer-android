#pragma once

#include <array>
#include <string>

namespace fldata::settings {

constexpr int kCurrentVersion = 1;
constexpr int kTouchButtonCount = 4;
// 0 = FIRE, 1 = TARGET, 2 = MAP, 3 = DOCK.
constexpr int kBtnFire = 0;
constexpr int kBtnTarget = 1;
constexpr int kBtnMap = 2;
constexpr int kBtnDock = 3;

struct TouchButton {
    float x = 0.5f;     // normalized screen center X
    float y = 0.5f;     // normalized screen center Y
    float size = 0.12f; // fraction of min(screen w, h)
};

struct Settings {
    int version = kCurrentVersion;
    float masterVolume = 0.8f;
    float musicVolume = 0.8f;
    float sfxVolume = 0.8f;
    bool muted = false;
    float renderScale = 1.0f; // 0.5..1.0
    bool msaa = false;        // 2x when supported
    float starDensity = 1.0f; // 0..1
    float hudScale = 1.0f;    // 0.5..1.5
    bool invertY = false;
    float touchSensitivity = 1.0f; // 0.25..2.0
    float aimAssist = 0.35f;       // 0..1
    bool leftHanded = false;
    bool layoutCustom = false;
    std::array<TouchButton, kTouchButtonCount> buttons;
};

struct LoadResult {
    Settings value;
    bool reset = false;       // bad file replaced by defaults in memory
    std::string notice;       // non-empty when repaired/migrated/reset
};

Settings defaults();
void applyHandedness(Settings& s, bool leftHanded);
std::string serialize(const Settings& s);
// Parses versioned key=value settings. Bad/unsupported input returns safe defaults.
LoadResult parse(const std::string& text);
// Missing file is not an error (returns defaults, reset=false). Corrupt file is
// backed up to <path>.bad and replaced with defaults on disk.
LoadResult loadFile(const std::string& path);
bool saveFile(const std::string& path, const Settings& s);
// Writes defaults to path without touching saves or any other file.
bool resetFile(const std::string& path);

} // namespace fldata::settings
