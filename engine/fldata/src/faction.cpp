#include "fldata/faction.h"

#include "fldata/ini.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>

namespace fldata::faction {
namespace {

std::string lowerAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

std::string trim(std::string s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.erase(s.begin());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
    return s;
}

bool parsePair(const std::string& text, std::string& first, float& second) {
    size_t comma = text.find(',');
    if (comma == std::string::npos) return false;
    first = lowerAscii(trim(text.substr(0, comma)));
    std::string rhs = trim(text.substr(comma + 1));
    char* end = nullptr;
    const float value = std::strtof(rhs.c_str(), &end);
    if (first.empty() || end == rhs.c_str()) return false;
    second = value;
    return true;
}

std::string sectionValue(const IniSection& sec, const char* key) {
    for (const auto& e : sec.entries) {
        if (lowerAscii(e.key) == key) return trim(e.value);
    }
    return {};
}

}  // namespace

float clampRep(float rep) {
    if (!std::isfinite(rep)) return 0.0f;
    return std::max(kRepMin, std::min(kRepMax, rep));
}

long long bribeCost(float rep) {
    return 500 + std::llround(500.0f * (1.0f - clampRep(rep)));
}

const Faction* Db::find(const std::string& nickname) const {
    auto it = index.find(lowerAscii(nickname));
    return it == index.end() ? nullptr : &factions[it->second];
}

std::string Db::baseFactionFor(const std::string& baseNickname) const {
    auto it = baseFaction.find(lowerAscii(baseNickname));
    return it == baseFaction.end() ? std::string() : it->second;
}

Attitude Db::attitude(float rep) const {
    if (!std::isfinite(rep)) return Attitude::Neutral;
    if (rep >= kFriendlyAbove) return Attitude::Friendly;
    if (rep <= kHostileBelow) return Attitude::Hostile;
    return Attitude::Neutral;
}

const char* Db::attitudeName(Attitude a) const {
    switch (a) {
        case Attitude::Friendly: return "FRIENDLY";
        case Attitude::Hostile: return "HOSTILE";
        default: return "NEUTRAL";
    }
}

float Db::priceMultiplier(float rep) const {
    const float r = clampRep(rep);
    return std::max(0.85f, std::min(1.15f, 1.0f - kPriceRepScale * r));
}

std::map<std::string, float> Db::startingReputation() const {
    std::map<std::string, float> out;
    for (const auto& f : factions) out[lowerAscii(f.nickname)] = 0.0f;
    const Faction* start = find(playerFaction);
    if (!start) return out;
    for (const auto& entry : start->relations) {
        auto target = index.find(entry.first);
        if (target != index.end()) out[lowerAscii(factions[target->second].nickname)] = clampRep(entry.second);
    }
    return out;
}

void Db::applyChange(std::map<std::string, float>& rep, const std::string& nickname, float delta) const {
    if (!std::isfinite(delta) || delta == 0.0f) return;
    const Faction* f = find(nickname);
    if (!f) return;
    const std::string target = lowerAscii(f->nickname);
    auto& direct = rep[target];
    direct = clampRep(direct + delta);
    for (const auto& e : f->empathyRate) {
        if (e.first == target) continue;
        auto it = index.find(e.first);
        if (it == index.end()) continue;
        const std::string other = lowerAscii(factions[it->second].nickname);
        auto& slot = rep[other];
        slot = clampRep(slot + delta * e.second);
    }
}

float Db::applyEvent(std::map<std::string, float>& rep, const std::string& nickname,
                     const std::string& event) const {
    const Faction* f = find(nickname);
    if (!f) return 0.0f;
    auto it = f->events.find(lowerAscii(event));
    if (it == f->events.end()) return 0.0f;
    applyChange(rep, f->nickname, it->second);
    return it->second;
}

std::vector<std::pair<std::string, float>> Db::sorted(const std::map<std::string, float>& rep) const {
    std::vector<std::pair<std::string, float>> out;
    out.reserve(factions.size());
    for (const auto& f : factions) {
        auto it = rep.find(lowerAscii(f.nickname));
        out.emplace_back(f.nickname, it == rep.end() ? 0.0f : clampRep(it->second));
    }
    return out;
}

Db parseIni(const std::string& initialWorld, const std::string& empathy,
            const std::string& factionProps, const std::string& mbases,
            const std::string& newCharacter) {
    Db db;
    if (!initialWorld.empty()) {
        IniDocument doc = IniDocument::parse(initialWorld);
        for (const auto& sec : doc.sections()) {
            const std::string section = lowerAscii(sec.name);
            if (section != "group" && section != "house") continue;
            Faction f;
            f.nickname = sectionValue(sec, "nickname");
            if (f.nickname.empty()) continue;
            f.idsName = std::atoi(sectionValue(sec, "ids_name").c_str());
            f.idsShortName = std::atoi(sectionValue(sec, "ids_short_name").c_str());
            f.idsInfo = std::atoi(sectionValue(sec, "ids_info").c_str());
            for (const auto& e : sec.entries) {
                if (lowerAscii(e.key) != "rep") continue;
                std::string target;
                float value = 0.0f;
                // initialworld order is value, group
                size_t comma = e.value.find(',');
                if (comma == std::string::npos) continue;
                char* end = nullptr;
                value = std::strtof(trim(e.value.substr(0, comma)).c_str(), &end);
                target = lowerAscii(trim(e.value.substr(comma + 1)));
                if (end == nullptr || target.empty()) continue;
                f.relations[target] = value;
            }
            db.index[lowerAscii(f.nickname)] = db.factions.size();
            db.factions.push_back(std::move(f));
        }
    }
    if (!empathy.empty()) {
        IniDocument doc = IniDocument::parse(empathy);
        for (const auto& sec : doc.sections()) {
            const std::string nick = sectionValue(sec, "group");
            Faction* f = const_cast<Faction*>(db.find(nick));
            if (!f) continue;
            for (const auto& e : sec.entries) {
                const std::string key = lowerAscii(e.key);
                std::string first;
                float value = 0.0f;
                if (key == "event" && parsePair(e.value, first, value)) {
                    f->events[first] = value;
                } else if (key == "empathy_rate" && parsePair(e.value, first, value)) {
                    f->empathyRate[first] = value;
                }
            }
        }
    }
    if (!factionProps.empty()) {
        IniDocument doc = IniDocument::parse(factionProps);
        for (const auto& sec : doc.sections()) {
            const std::string nick = sectionValue(sec, "affiliation");
            Faction* f = const_cast<Faction*>(db.find(nick));
            if (f) f->legality = lowerAscii(sectionValue(sec, "legality"));
        }
    }
    if (!mbases.empty()) {
        IniDocument doc = IniDocument::parse(mbases);
        for (const auto& sec : doc.sections()) {
            if (lowerAscii(sec.name) != "mbase") continue;
            const std::string base = lowerAscii(sectionValue(sec, "nickname"));
            const std::string faction = lowerAscii(sectionValue(sec, "local_faction"));
            if (!base.empty() && !faction.empty()) db.baseFaction[base] = faction;
        }
    }
    if (!newCharacter.empty()) {
        IniDocument doc = IniDocument::parse(newCharacter);
        for (const auto& sec : doc.sections()) {
            if (lowerAscii(sec.name) != "faction") continue;
            const std::string group = lowerAscii(sectionValue(sec, "rep_group"));
            if (!group.empty()) db.playerFaction = group;
        }
    }
    if (db.playerFaction.empty()) db.playerFaction = "co_ic_grp";
    return db;
}

}  // namespace fldata::faction
