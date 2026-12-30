#include "fldata/settings.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <cstdlib>
#include <filesystem>
#include <string>

using namespace fldata::settings;

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

int main() {
    Settings d = defaults();
    assert(!d.msaa && near(d.renderScale, 1.0f) && near(d.starDensity, 1.0f));
    assert(near(d.masterVolume, 0.8f) && !d.invertY);

    // Round trip all fields.
    Settings s = d;
    s.masterVolume = 0.42f;
    s.musicVolume = 0.31f;
    s.sfxVolume = 0.64f;
    s.muted = true;
    s.renderScale = 0.75f;
    s.msaa = true;
    s.starDensity = 0.4f;
    s.hudScale = 1.25f;
    s.invertY = true;
    s.touchSensitivity = 1.5f;
    s.aimAssist = 0.9f;
    s.leftHanded = true;
    s.layoutCustom = true;
    s.buttons[kBtnFire] = {0.25f, 0.65f, 0.17f};
    LoadResult r = parse(serialize(s));
    assert(r.notice.empty() && !r.reset);
    assert(r.value.muted && r.value.msaa && r.value.invertY && r.value.leftHanded);
    assert(r.value.layoutCustom);
    assert(near(r.value.masterVolume, 0.42f));
    assert(near(r.value.musicVolume, 0.31f));
    assert(near(r.value.sfxVolume, 0.64f));
    assert(near(r.value.renderScale, 0.75f));
    assert(near(r.value.starDensity, 0.4f));
    assert(near(r.value.hudScale, 1.25f));
    assert(near(r.value.touchSensitivity, 1.5f));
    assert(near(r.value.aimAssist, 0.9f));
    assert(near(r.value.buttons[kBtnFire].x, 0.25f));
    assert(near(r.value.buttons[kBtnFire].size, 0.17f));

    // Version 0 legacy key names migrate and are accepted.
    LoadResult legacy = parse("volume=0.3\nmuted=1\ngraphics_scale=0.5\nstarfield_density=0.2\n");
    assert(!legacy.reset);
    assert(legacy.notice.find("migrated") != std::string::npos);
    assert(near(legacy.value.masterVolume, 0.3f));
    assert(legacy.value.muted);
    assert(near(legacy.value.renderScale, 0.5f));
    assert(near(legacy.value.starDensity, 0.2f));
    assert(legacy.value.version == kCurrentVersion);

    // Out-of-range values clamp safely with a notice, never black screen.
    LoadResult clamp = parse("version=1\nrender_scale=0.01\nmsaa=1\nstar_density=5\nhud_scale=-3\n");
    assert(!clamp.reset);
    assert(near(clamp.value.renderScale, 0.5f));
    assert(near(clamp.value.starDensity, 1.0f));
    assert(near(clamp.value.hudScale, 0.5f));
    assert(!clamp.notice.empty());

    // Corrupt input resets to defaults, never leaves partial values.
    LoadResult bad = parse("version=1\nrender_scale=abc\n");
    assert(bad.reset);
    assert(near(bad.value.renderScale, 1.0f) && !bad.value.msaa);
    assert(!bad.notice.empty());
    LoadResult newer = parse("version=99\nrender_scale=0.5\n");
    assert(newer.reset && near(newer.value.renderScale, 1.0f));

    // File load/save: corrupt file backed up, save file untouched.
    const char* tmpDir = std::getenv("TMPDIR");
    const std::string dir = std::string(tmpDir && *tmpDir ? tmpDir : "/tmp") + "/fldata-settings-test";
    std::filesystem::create_directories(dir);
    const std::string path = dir + "/settings_test.txt";
    const std::string save = dir + "/settings_test_save.txt";
    { std::ofstream o(path); o << "version=1\nmaster_volume=notnum\n"; }
    { std::ofstream o(save); o << "save-data\n"; }
    LoadResult fileRes = loadFile(path);
    assert(fileRes.reset && near(fileRes.value.masterVolume, 0.8f));
    { std::ifstream in(path); std::string t((std::istreambuf_iterator<char>(in)),
                                             std::istreambuf_iterator<char>());
      assert(t.find("version=1") != std::string::npos && t.find("master_volume=0.8000") != std::string::npos); }
    { std::ifstream in(path + ".bad"); assert(in.good()); }
    assert(saveFile(path, s));
    LoadResult reload = loadFile(path);
    assert(!reload.reset && near(reload.value.masterVolume, 0.42f));
    assert(resetFile(path));
    LoadResult afterReset = loadFile(path);
    assert(!afterReset.reset && near(afterReset.value.masterVolume, 0.8f) && !afterReset.value.msaa);
    { std::ifstream in(save); std::string t((std::istreambuf_iterator<char>(in)),
                                             std::istreambuf_iterator<char>());
      assert(t == "save-data\n"); }
    std::remove(path.c_str());
    std::remove((path + ".bad").c_str());
    std::remove(save.c_str());
    std::puts("settings_test OK");
    return 0;
}
