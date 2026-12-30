#include "fldata/settings.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

namespace fldata::settings {

namespace {

float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

bool parseFloat(const std::string& text, float& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    float v = std::strtof(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' || !std::isfinite(v)) return false;
    out = v;
    return true;
}

bool parseBool(const std::string& text, bool& out) {
    if (text == "1" || text == "true" || text == "yes") {
        out = true;
        return true;
    }
    if (text == "0" || text == "false" || text == "no") {
        out = false;
        return true;
    }
    return false;
}

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

std::string fmt(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.4f", static_cast<double>(v));
    return buf;
}

} // namespace

Settings defaults() {
    Settings s;
    // Safe defaults: full resolution, MSAA off, all HUD/star density normal.
    const float xs = 0.86f;
    s.buttons[kBtnFire] = {xs, 0.72f, 0.13f};
    s.buttons[kBtnTarget] = {xs, 0.57f, 0.11f};
    s.buttons[kBtnMap] = {xs, 0.44f, 0.10f};
    s.buttons[kBtnDock] = {xs, 0.32f, 0.10f};
    return s;
}

void applyHandedness(Settings& s, bool leftHanded) {
    s.leftHanded = leftHanded;
    const float xs = leftHanded ? 0.14f : 0.86f;
    s.buttons[kBtnFire] = {xs, 0.72f, 0.13f};
    s.buttons[kBtnTarget] = {xs, 0.57f, 0.11f};
    s.buttons[kBtnMap] = {xs, 0.44f, 0.10f};
    s.buttons[kBtnDock] = {xs, 0.32f, 0.10f};
    s.layoutCustom = false;
}

std::string serialize(const Settings& s) {
    std::ostringstream out;
    out << "version=" << kCurrentVersion << "\n";
    out << "master_volume=" << fmt(s.masterVolume) << "\n";
    out << "music_volume=" << fmt(s.musicVolume) << "\n";
    out << "sfx_volume=" << fmt(s.sfxVolume) << "\n";
    out << "muted=" << (s.muted ? 1 : 0) << "\n";
    out << "render_scale=" << fmt(s.renderScale) << "\n";
    out << "msaa=" << (s.msaa ? 1 : 0) << "\n";
    out << "star_density=" << fmt(s.starDensity) << "\n";
    out << "hud_scale=" << fmt(s.hudScale) << "\n";
    out << "invert_y=" << (s.invertY ? 1 : 0) << "\n";
    out << "touch_sensitivity=" << fmt(s.touchSensitivity) << "\n";
    out << "aim_assist=" << fmt(s.aimAssist) << "\n";
    out << "left_handed=" << (s.leftHanded ? 1 : 0) << "\n";
    out << "layout_custom=" << (s.layoutCustom ? 1 : 0) << "\n";
    for (int i = 0; i < kTouchButtonCount; ++i) {
        out << "btn" << i << "_x=" << fmt(s.buttons[i].x) << "\n";
        out << "btn" << i << "_y=" << fmt(s.buttons[i].y) << "\n";
        out << "btn" << i << "_size=" << fmt(s.buttons[i].size) << "\n";
    }
    return out.str();
}

LoadResult parse(const std::string& text) {
    LoadResult result;
    result.value = defaults();
    Settings& s = result.value;
    std::map<std::string, std::string> kv;
    bool sawVersion = false;
    int version = 0;
    std::istringstream in(text);
    std::string line;
    bool malformed = false;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            malformed = true;
            continue;
        }
        std::string key = trim(line.substr(0, eq));
        std::string value = trim(line.substr(eq + 1));
        if (key.empty()) {
            malformed = true;
            continue;
        }
        kv[key] = value;
    }
    if (kv.count("version")) {
        float v = 0.0f;
        if (!parseFloat(kv["version"], v) || v < 0.0f || std::floor(v) != v) {
            result.reset = true;
            result.notice = "Settings file corrupt - loaded safe defaults";
            result.value = defaults();
            return result;
        }
        sawVersion = true;
        version = static_cast<int>(v);
    }
    if (version > kCurrentVersion) {
        result.reset = true;
        result.notice = "Settings from newer version - loaded safe defaults";
        result.value = defaults();
        return result;
    }
    // Version 0 (pre-release / legacy names) migrates in place on next save.
    if (!sawVersion && !kv.empty()) {
        result.notice = "Settings migrated from version 0";
    } else if (sawVersion && version < kCurrentVersion) {
        result.notice = "Settings migrated to version " + std::to_string(kCurrentVersion);
    }
    if (malformed) {
        result.reset = true;
        result.notice = "Settings file corrupt - loaded safe defaults";
        result.value = defaults();
        return result;
    }
    auto getf = [&](const char* key, const char* legacy, float& dst, float lo, float hi) {
        const std::string* src = nullptr;
        if (kv.count(key)) src = &kv[key];
        else if (legacy && kv.count(legacy)) src = &kv[legacy];
        if (!src) return;
        float v = 0.0f;
        if (!parseFloat(*src, v)) {
            result.reset = true;
            return;
        }
        float c = clampf(v, lo, hi);
        if (c != v) result.notice = "Settings out of range - values clamped";
        dst = c;
    };
    auto getb = [&](const char* key, bool& dst) {
        auto it = kv.find(key);
        if (it == kv.end()) return;
        bool v = false;
        if (!parseBool(it->second, v)) {
            result.reset = true;
            return;
        }
        dst = v;
    };
    getf("master_volume", "volume", s.masterVolume, 0.0f, 1.0f);
    getf("music_volume", nullptr, s.musicVolume, 0.0f, 1.0f);
    getf("sfx_volume", nullptr, s.sfxVolume, 0.0f, 1.0f);
    getb("muted", s.muted);
    getf("render_scale", "graphics_scale", s.renderScale, 0.5f, 1.0f);
    getb("msaa", s.msaa);
    getf("star_density", "starfield_density", s.starDensity, 0.0f, 1.0f);
    getf("hud_scale", nullptr, s.hudScale, 0.5f, 1.5f);
    getb("invert_y", s.invertY);
    getf("touch_sensitivity", nullptr, s.touchSensitivity, 0.25f, 2.0f);
    getf("aim_assist", nullptr, s.aimAssist, 0.0f, 1.0f);
    getb("left_handed", s.leftHanded);
    getb("layout_custom", s.layoutCustom);
    bool anyButton = false;
    for (int i = 0; i < kTouchButtonCount; ++i) {
        std::string base = "btn" + std::to_string(i);
        float x = s.buttons[i].x, y = s.buttons[i].y, sz = s.buttons[i].size;
        bool had = kv.count(base + "_x") || kv.count(base + "_y") || kv.count(base + "_size");
        if (!had) continue;
        anyButton = true;
        getf((base + "_x").c_str(), nullptr, x, 0.0f, 1.0f);
        getf((base + "_y").c_str(), nullptr, y, 0.0f, 1.0f);
        getf((base + "_size").c_str(), nullptr, sz, 0.05f, 0.30f);
        s.buttons[i] = {x, y, sz};
    }
    if (result.reset) {
        // Any unparseable value: discard the whole file rather than half-apply it.
        result.value = defaults();
        result.notice = "Settings file corrupt - loaded safe defaults";
        return result;
    }
    if (!anyButton && s.leftHanded) applyHandedness(s, true);
    s.version = kCurrentVersion;
    return result;
}

LoadResult loadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        LoadResult result;
        result.value = defaults();
        return result;
    }
    std::ostringstream buf;
    buf << in.rdbuf();
    LoadResult result = parse(buf.str());
    if (result.reset) {
        std::rename(path.c_str(), (path + ".bad").c_str());
        saveFile(path, result.value);
    } else if (!result.notice.empty()) {
        saveFile(path, result.value);
    }
    return result;
}

bool saveFile(const std::string& path, const Settings& s) {
    std::string data = serialize(s);
    std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.flush();
        if (!out) return false;
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(tmp.c_str());
        return false;
    }
    return true;
}

bool resetFile(const std::string& path) {
    return saveFile(path, defaults());
}

} // namespace fldata::settings
