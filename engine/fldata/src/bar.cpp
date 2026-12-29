#include "fldata/bar.h"

#include "fldata/ini.h"
#include "fldata/vfs.h"

#include <cstdlib>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>

namespace fldata::bar {
namespace {

std::string lowerAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

std::string trimCopy(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' ||
                     s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

std::vector<std::string> splitComma(const std::string& s) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= s.size()) {
        size_t comma = s.find(',', start);
        if (comma == std::string::npos) {
            out.push_back(trimCopy(s.substr(start)));
            break;
        }
        out.push_back(trimCopy(s.substr(start, comma - start)));
        start = comma + 1;
    }
    return out;
}

int lastInt(const std::vector<std::string>& parts) {
    if (parts.empty()) return 0;
    return std::atoi(parts.back().c_str());
}

uint32_t fnv1a(const std::string& s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) {
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

struct FactionMeta {
    bool offersMissions = false;
    std::string missionType;
    std::unordered_set<std::string> npcs;
};

std::string sectionValue(const IniSection& sec, const char* key) {
    for (const auto& e : sec.entries) {
        if (lowerAscii(e.key) == key) return trimCopy(e.value);
    }
    return {};
}

}  // namespace

std::uint32_t seedFor(const std::string& baseNickname, unsigned visitNumber) {
    uint32_t h = fnv1a(lowerAscii(baseNickname));
    h ^= visitNumber * 16777619u;
    h *= 16777619u;
    return h;
}

bool loadBarNpcs(Vfs& vfs, const std::string& baseNickname,
                 const resource::NameResolver& names, unsigned visitNumber,
                 std::vector<BarNpc>& out, std::string* error) {
    out.clear();
    if (baseNickname.empty()) return true;
    std::string bytes;
    std::string readError;
    if (!vfs.readFile("DATA/MISSIONS/mbases.ini", bytes, &readError)) {
        if (error) *error = "cannot read DATA/MISSIONS/mbases.ini: " + readError;
        return false;
    }
    IniDocument doc = IniDocument::parse(bytes);
    const std::string targetBase = lowerAscii(baseNickname);
    std::string currentBase;
    std::unordered_map<std::string, FactionMeta> factions;
    std::unordered_set<std::string> allowed;
    bool inTarget = false;

    for (const auto& sec : doc.sections()) {
        const std::string type = lowerAscii(sec.name);
        if (type == "mbase") {
            currentBase = lowerAscii(sectionValue(sec, "nickname"));
            inTarget = currentBase == targetBase;
            if (inTarget) {
                factions.clear();
                allowed.clear();
            }
            continue;
        }
        if (!inTarget) continue;
        if (type == "basefaction") {
            FactionMeta meta;
            meta.offersMissions = !sectionValue(sec, "offers_missions").empty() ||
                                  sectionValue(sec, "offers_missions") == "1";
            // offers_missions is a bare key in BINI/INI; also treat presence as true.
            for (const auto& e : sec.entries) {
                std::string key = lowerAscii(e.key);
                if (key == "offers_missions") meta.offersMissions = true;
                if (key == "mission_type") meta.missionType = trimCopy(e.value);
                if (key == "npc") {
                    std::string npc = lowerAscii(trimCopy(e.value));
                    if (!npc.empty()) {
                        meta.npcs.insert(npc);
                        allowed.insert(npc);
                    }
                }
            }
            std::string fac = lowerAscii(sectionValue(sec, "faction"));
            if (!fac.empty()) factions[fac] = std::move(meta);
            continue;
        }
        if (type != "gf_npc") continue;
        BarNpc npc;
        npc.nickname = sectionValue(sec, "nickname");
        std::string nickLower = lowerAscii(npc.nickname);
        if (nickLower.empty() || !allowed.count(nickLower)) continue;
        npc.room = sectionValue(sec, "room");
        if (lowerAscii(npc.room) != "bar") continue;
        std::string ind = sectionValue(sec, "individual_name");
        int idsName = ind.empty() ? 0 : std::atoi(ind.c_str());
        npc.name = names.resolveName(idsName, npc.nickname);
        npc.affiliation = sectionValue(sec, "affiliation");
        std::string mission = sectionValue(sec, "misn");
        auto fit = factions.find(lowerAscii(npc.affiliation));
        if (fit != factions.end()) {
            npc.offersMissions = fit->second.offersMissions;
            npc.missionType = fit->second.missionType;
        }
        if (npc.missionType.empty() && !mission.empty()) npc.missionType = mission;

        std::vector<int> rumorIds;
        for (const auto& e : sec.entries) {
            std::string key = lowerAscii(e.key);
            if (key == "bribe") {
                auto parts = splitComma(e.value);
                if (parts.size() < 2) continue;
                BribeOffer offer;
                offer.faction = parts[0];
                offer.idsInfo = lastInt(parts);
                offer.text = offer.idsInfo > 0 ? names.resolveName(offer.idsInfo, {}) : std::string();
                npc.bribes.push_back(std::move(offer));
            } else if (key == "rumor" || key == "rumor_type2") {
                auto parts = splitComma(e.value);
                int id = lastInt(parts);
                if (id <= 0) continue;
                if (!names.resolveInfocard(id, {}).empty()) rumorIds.push_back(id);
            }
        }
        if (!rumorIds.empty()) {
            uint32_t h = seedFor(baseNickname, visitNumber) ^ fnv1a(nickLower);
            size_t idx = static_cast<size_t>(h % rumorIds.size());
            npc.rumorId = rumorIds[idx];
            npc.rumor = names.resolveInfocard(npc.rumorId, {});
        }
        out.push_back(std::move(npc));
    }
    return true;
}

}  // namespace bar
