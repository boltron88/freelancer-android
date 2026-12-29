#include "fldata/system.h"

#include "fldata/ini.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <set>
#include <sstream>
#include <unordered_map>

namespace fldata {

namespace {

std::string lowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string normalizeDataPath(const std::string& raw);

std::string normalizeSystemPath(const std::string& raw) {
    std::string rel;
    for (char c : trim(raw)) rel.push_back(c == '\\' ? '/' : c);
    while (!rel.empty() && rel[0] == '/') rel.erase(rel.begin());
    std::string low = lowerAscii(rel);
    if (low.rfind("universe/", 0) == 0) rel = rel.substr(9);
    if (low.rfind("data/", 0) == 0) return normalizeDataPath(rel);
    return normalizeDataPath("UNIVERSE/" + rel);
}

std::string normalizeDataPath(const std::string& raw) {
    std::string s = trim(raw);
    std::string out;
    out.reserve(s.size() + 5);
    for (char c : s) out.push_back(c == '\\' ? '/' : c);
    while (!out.empty() && out[0] == '/') out.erase(out.begin());
    if (out.size() < 5 || lowerAscii(out.substr(0, 5)) != "data/") out = "DATA/" + out;
    std::string collapsed;
    for (char c : out) {
        if (c == '/' && !collapsed.empty() && collapsed.back() == '/') continue;
        collapsed.push_back(c);
    }
    return collapsed;
}

const IniEntry* findEntry(const IniSection& sec, const std::string& key) {
    std::string want = lowerAscii(key);
    for (const IniEntry& e : sec.entries) {
        if (lowerAscii(e.key) == want) return &e;
    }
    return nullptr;
}

std::string entryString(const IniSection& sec, const std::string& key) {
    const IniEntry* e = findEntry(sec, key);
    return e ? trim(e->value) : std::string();
}

bool entryFloats(const IniSection& sec, const std::string& key, float out[3], int count) {
    const IniEntry* e = findEntry(sec, key);
    if (!e) return false;
    std::string text = e->value;
    for (char& c : text) if (c == ',') c = ' ';
    std::istringstream ss(text);
    for (int i = 0; i < count; ++i) {
        if (!(ss >> out[i])) return false;
    }
    return true;
}

bool parseFloat(const IniEntry& e, float& out) {
    char* end = nullptr;
    std::string v = trim(e.value);
    out = std::strtof(v.c_str(), &end);
    return end != v.c_str();
}

bool parseUint(const IniEntry& e, unsigned& out) {
    char* end = nullptr;
    std::string v = trim(e.value);
    unsigned long n = std::strtoul(v.c_str(), &end, 10);
    if (end == v.c_str()) return false;
    out = static_cast<unsigned>(n);
    return true;
}

struct ArchetypeDef {
    std::string type;
    std::string modelRaw;
    std::vector<std::string> materialRaw;
    float solarRadius = 0.0f;
    bool hasRadius = false;
    bool dockable = false;
};

using ArchetypeMap = std::unordered_map<std::string, ArchetypeDef>;

bool loadArchetypeFile(Vfs& vfs, const char* path, const std::string& sectionName,
                       ArchetypeMap& out) {
    std::string bytes, err;
    if (!vfs.readFile(path, bytes, &err)) return false;
    IniDocument doc = IniDocument::parse(bytes);
    std::string wantSec = lowerAscii(sectionName);
    for (const IniSection& sec : doc.sections()) {
        if (lowerAscii(sec.name) != wantSec) continue;
        std::string nickname = entryString(sec, "nickname");
        if (nickname.empty()) continue;
        ArchetypeDef def;
        def.type = entryString(sec, "type");
        def.modelRaw = entryString(sec, "DA_archetype");
        bool hasDockMount = false;
        for (const IniEntry& e : sec.entries) {
            std::string k = lowerAscii(e.key);
            if (k == "material_library") {
                std::string v = trim(e.value);
                if (!v.empty()) def.materialRaw.push_back(v);
            } else if (k == "solar_radius") {
                float r = 0.0f;
                if (parseFloat(e, r)) {
                    def.solarRadius = r;
                    def.hasRadius = true;
                }
            } else if (k == "docking_sphere") {
                std::string v = lowerAscii(trim(e.value));
                std::string kind = trim(v.substr(0, v.find(',')));
                if (kind == "berth" || kind.rfind("moor", 0) == 0) hasDockMount = true;
            }
        }
        def.dockable = lowerAscii(trim(def.type)) == "station" && hasDockMount;
        out[lowerAscii(nickname)] = def;
    }
    return true;
}

void objectModelMatrixRaw(const float pos[3], const float rotDeg[3], float out[16],
                          float rot3[9]) {
    const float d2r = 3.14159265358979323846f / 180.0f;
    float x = rotDeg[0] * d2r, y = rotDeg[1] * d2r, z = rotDeg[2] * d2r;
    float cx = std::cos(x), sx = std::sin(x);
    float cy = std::cos(y), sy = std::sin(y);
    float cz = std::cos(z), sz = std::sin(z);
    // R = Ry * Rx * Rz (row-major, right-handed, +Y up).
    float r00 = cy * cz + sy * sx * sz;
    float r01 = -cy * sz + sy * sx * cz;
    float r02 = sy * cx;
    float r10 = cx * sz;
    float r11 = cx * cz;
    float r12 = -sx;
    float r20 = -sy * cz + cy * sx * sz;
    float r21 = sy * sz + cy * sx * cz;
    float r22 = cy * cx;
    if (rot3) {
        rot3[0] = r00; rot3[1] = r01; rot3[2] = r02;
        rot3[3] = r10; rot3[4] = r11; rot3[5] = r12;
        rot3[6] = r20; rot3[7] = r21; rot3[8] = r22;
    }
    for (int i = 0; i < 16; ++i) out[i] = 0.0f;
    // Column-major: column 0 = (r00, r10, r20), etc.
    out[0] = r00; out[1] = r10; out[2] = r20; out[3] = 0.0f;
    out[4] = r01; out[5] = r11; out[6] = r21; out[7] = 0.0f;
    out[8] = r02; out[9] = r12; out[10] = r22; out[11] = 0.0f;
    out[12] = pos[0]; out[13] = pos[1]; out[14] = pos[2]; out[15] = 1.0f;
}

}  // namespace


bool loadUniverse(Vfs& vfs, UniverseGraph& out, std::string* error) {
    out = UniverseGraph{};
    std::string bytes, err;
    if (!vfs.readFile("DATA/UNIVERSE/universe.ini", bytes, &err)) {
        if (error) *error = err;
        return false;
    }
    IniDocument doc = IniDocument::parse(bytes);
    std::set<std::string> known;
    for (const IniSection& sec : doc.sections()) {
        if (lowerAscii(sec.name) != "system") continue;
        UniverseSystem sys;
        sys.nickname = entryString(sec, "nickname");
        sys.file = entryString(sec, "file");
        sys.idsName = entryString(sec, "strid_name");
        std::string pos = entryString(sec, "pos");
        int x = 0, y = 0;
        if (std::sscanf(pos.c_str(), "%d , %d", &x, &y) == 2 ||
            std::sscanf(pos.c_str(), "%d,%d", &x, &y) == 2) {
            sys.posX = x;
            sys.posY = y;
            sys.hasPos = true;
        }
        std::string visit = lowerAscii(entryString(sec, "visit"));
        sys.visit = visit == "1" || visit == "true";
        if (sys.nickname.empty()) continue;
        known.insert(lowerAscii(sys.nickname));
        out.systems.push_back(std::move(sys));
    }
    std::set<std::pair<std::string, std::string>> seen;
    for (const UniverseSystem& sys : out.systems) {
        std::string path = normalizeSystemPath(sys.file);
        std::string sysBytes;
        if (!vfs.readFile(path, sysBytes)) continue;
        IniDocument sysDoc = IniDocument::parse(sysBytes);
        for (const IniSection& sec : sysDoc.sections()) {
            if (lowerAscii(sec.name) != "object") continue;
            std::string go = entryString(sec, "goto");
            if (go.empty()) continue;
            std::string dest = trim(go.substr(0, go.find(',')));
            if (dest.empty() || lowerAscii(dest) == lowerAscii(sys.nickname)) continue;
            if (known.find(lowerAscii(dest)) == known.end()) continue;
            std::string a = lowerAscii(sys.nickname), b = lowerAscii(dest);
            if (seen.insert({a, b}).second) out.edges.push_back({sys.nickname, dest});
        }
    }
    return true;
}

void projectMapPoint(float x, float z, float centerX, float centerZ, float span,
                     float width, float height, float& outX, float& outY) {
    float s = std::max(span, 1.0f);
    float scale = std::min(width, height) * 0.42f / s;
    outX = width * 0.5f + (x - centerX) * scale;
    outY = height * 0.5f - (z - centerZ) * scale;
}

void objectModelMatrix(const SystemObject& obj, float out[16], float rot3[9]) {
    objectModelMatrixRaw(obj.pos, obj.rotate, out, rot3);
}

bool findSystemFile(Vfs& vfs, const std::string& nickname, std::string& outPath,
                    std::string* error) {
    std::string bytes, err;
    if (!vfs.readFile("DATA/UNIVERSE/universe.ini", bytes, &err)) {
        if (error) *error = "cannot read DATA/UNIVERSE/universe.ini: " + err;
        return false;
    }
    IniDocument doc = IniDocument::parse(bytes);
    std::string want = lowerAscii(nickname);
    for (const IniSection& sec : doc.sections()) {
        if (lowerAscii(sec.name) != "system") continue;
        if (lowerAscii(entryString(sec, "nickname")) != want) continue;
        std::string file = entryString(sec, "file");
        if (file.empty()) {
            if (error) *error = "system " + nickname + " has no file entry";
            return false;
        }
        outPath = normalizeSystemPath(file);
        return true;
    }
    if (error) *error = "system " + nickname + " not found in universe.ini";
    return false;
}

bool loadSystem(Vfs& vfs, const std::string& nickname, SystemDefinition& out,
                std::string* error) {
    out = SystemDefinition{};
    out.nickname = nickname;
    std::string sysPath;
    if (!findSystemFile(vfs, nickname, sysPath, error)) return false;
    out.systemFile = sysPath;
    if (!vfs.exists(sysPath)) {
        if (error) *error = "system file not found: " + sysPath;
        return false;
    }
    std::string sysBytes, err;
    if (!vfs.readFile(sysPath, sysBytes, &err)) {
        if (error) *error = "cannot read " + sysPath + ": " + err;
        return false;
    }
    IniDocument sysDoc = IniDocument::parse(sysBytes);

    ArchetypeMap archetypes;
    loadArchetypeFile(vfs, "DATA/SOLAR/solararch.ini", "Solar", archetypes);
    loadArchetypeFile(vfs, "DATA/SHIPS/shiparch.ini", "Ship", archetypes);

    for (const IniSection& sec : sysDoc.sections()) {
        if (lowerAscii(sec.name) != "object") continue;
        ++out.totalObjectSections;
        SystemObject obj;
        obj.nickname = entryString(sec, "nickname");
        obj.archetype = entryString(sec, "Archetype");
        obj.base = entryString(sec, "base");
        obj.prevRing = entryString(sec, "prev_ring");
        obj.nextRing = entryString(sec, "next_ring");
        obj.tradelaneSpaceName = entryString(sec, "tradelane_space_name");
        {
            std::string raw = entryString(sec, "goto");
            std::vector<std::string> parts;
            std::string cur;
            for (char c : raw) {
                if (c == ',') {
                    parts.push_back(trim(cur));
                    cur.clear();
                } else {
                    cur.push_back(c);
                }
            }
            if (!trim(cur).empty() || !parts.empty()) parts.push_back(trim(cur));
            if (parts.size() > 0) obj.gotoSystem = parts[0];
            if (parts.size() > 1) obj.gotoObject = parts[1];
            if (parts.size() > 2) obj.gotoEffect = parts[2];
        }
        if (const IniEntry* ids = findEntry(sec, "ids_name")) {
            unsigned id = 0;
            if (parseUint(*ids, id)) obj.idsName = static_cast<int>(id);
        }
        if (obj.nickname.empty()) obj.nickname = "(unnamed)";
        bool okPos = entryFloats(sec, "pos", obj.pos, 3);
        obj.hasRotate = entryFloats(sec, "rotate", obj.rotate, 3);
        if (!obj.hasRotate) {
            obj.rotate[0] = obj.rotate[1] = obj.rotate[2] = 0.0f;
        }
        if (!okPos) {
            obj.error = "invalid or missing pos";
        } else if (obj.archetype.empty()) {
            obj.error = "missing Archetype";
        } else {
            auto it = archetypes.find(lowerAscii(obj.archetype));
            if (it == archetypes.end()) {
                obj.error = "archetype not found: " + obj.archetype;
            } else {
                const ArchetypeDef& a = it->second;
                obj.archetypeType = a.type;
                obj.solarRadius = a.solarRadius;
                obj.dockable = a.dockable;
                std::string typeLow = lowerAscii(a.type);
                obj.isJumpGate = typeLow == "jump_gate";
                obj.isJumpHole = typeLow == "jump_hole";
                obj.isTradelaneRing = typeLow == "tradelane_ring";
                if (a.modelRaw.empty()) {
                    obj.error = "archetype has no DA_archetype: " + obj.archetype;
                } else {
                    std::string modelPath = normalizeDataPath(a.modelRaw);
                    if (!vfs.exists(modelPath)) {
                        obj.error = "model not found: " + modelPath;
                    } else {
                        obj.modelPath = modelPath;
                        for (const std::string& raw : a.materialRaw) {
                            std::string mp = normalizeDataPath(raw);
                            if (vfs.exists(mp)) {
                                obj.materialLibraries.push_back(mp);
                            } else {
                                out.failures.push_back(obj.nickname + " (" + obj.archetype +
                                                        "): material library not found: " + mp);
                            }
                        }
                        obj.resolved = true;
                    }
                }
            }
        }
        if (obj.resolved) {
            ++out.resolvedObjects;
        } else {
            out.failures.push_back(obj.nickname + " (" + obj.archetype + "): " + obj.error);
        }
        out.objects.push_back(std::move(obj));
    }
    return true;
}

}  // namespace fldata
