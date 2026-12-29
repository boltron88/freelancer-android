#include "fldata/mission.h"

#include "fldata/ini.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace fldata::mission {
namespace {

float parseFloat(const std::string& s) {
    char* end = nullptr;
    float v = std::strtof(s.c_str(), &end);
    return (end && end != s.c_str()) ? v : 0.0f;
}

long long parseInt(const std::string& s) {
    return std::strtoll(s.c_str(), nullptr, 10);
}

std::string asciiLower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

bool containsCI(const std::string& haystack, const std::string& needle) {
    return asciiLower(haystack).find(asciiLower(needle)) != std::string::npos;
}

}  // namespace

std::vector<RewardRow> parseRewardTable(const std::string& diff2moneyIni) {
    std::vector<RewardRow> rows;
    IniDocument doc = IniDocument::parse(diff2moneyIni);
    for (const auto& sec : doc.sections()) {
        if (asciiLower(sec.name) != "diff2money") continue;
        for (const auto& e : sec.entries) {
            if (asciiLower(e.key) != "diff2money") continue;
            std::string v = e.value;
            // BINI exposes comma-joined typed values; text INI uses "d, money".
            size_t comma = v.find(',');
            if (comma == std::string::npos) continue;
            RewardRow r;
            r.difficulty = parseFloat(v.substr(0, comma));
            r.money = parseInt(v.substr(comma + 1));
            if (r.money > 0) rows.push_back(r);
        }
    }
    std::sort(rows.begin(), rows.end(),
              [](const RewardRow& a, const RewardRow& b) { return a.difficulty < b.difficulty; });
    return rows;
}

std::vector<KillableSolar> parseKillableSolars(const std::string& killablesolarsIni) {
    std::vector<KillableSolar> out;
    IniDocument doc = IniDocument::parse(killablesolarsIni);
    for (const auto& sec : doc.sections()) {
        if (asciiLower(sec.name) != "killablesolar") continue;
        KillableSolar s;
        for (const auto& e : sec.entries) {
            std::string key = asciiLower(e.key);
            if (key == "nickname") {
                s.nickname = e.value;
            } else if (key == "difficulty") {
                std::string v = e.value.substr(0, e.value.find(','));
                s.difficulty = parseFloat(v);
            } else if (key == "string_id") {
                s.stringId = static_cast<int>(parseInt(e.value));
            }
        }
        if (!s.nickname.empty()) out.push_back(s);
    }
    return out;
}

long long moneyForDifficulty(const std::vector<RewardRow>& table, float difficulty) {
    if (table.empty()) return 1800;
    if (difficulty <= table.front().difficulty) return table.front().money;
    if (difficulty >= table.back().difficulty) return table.back().money;
    for (size_t i = 1; i < table.size(); ++i) {
        if (difficulty <= table[i].difficulty) {
            const auto& a = table[i - 1];
            const auto& b = table[i];
            float span = b.difficulty - a.difficulty;
            float t = span > 0.0f ? (difficulty - a.difficulty) / span : 0.0f;
            return static_cast<long long>(std::llround(a.money + t * (b.money - a.money)));
        }
    }
    return table.back().money;
}

std::vector<Offer> generateOffers(const std::vector<RewardRow>& table,
                                  const std::vector<KillableSolar>& solars,
                                  const std::vector<std::string>& destinations,
                                  const std::string& system, int serial, int count) {
    std::vector<Offer> offers;
    if (table.empty() || count <= 0) return offers;

    // Pick early-game sized targets: lowest difficulty entries in the catalog.
    std::vector<KillableSolar> early;
    for (const auto& s : solars) {
        if (s.nickname.rfind("rm_", 0) == 0 && s.nickname.find("fighter") != std::string::npos)
            early.push_back(s);
    }
    if (early.empty()) {
        for (const auto& s : solars) if (s.nickname.rfind("rm_", 0) == 0) early.push_back(s);
    }
    std::sort(early.begin(), early.end(), [](const KillableSolar& a, const KillableSolar& b) {
        return a.difficulty < b.difficulty;
    });
    if (early.size() > 8) early.resize(8);

    auto pickSolar = [&](unsigned seed) -> std::string {
        if (early.empty()) return "Target";
        return early[seed % early.size()].nickname;
    };

    for (int i = 0; i < count; ++i) {
        unsigned seed = static_cast<unsigned>(serial) * 2654435761u + static_cast<unsigned>(i) * 97u;
        Offer o;
        o.id = serial * 10 + i;
        o.targetSystem = system;
        // Keep combat payoff inside the early-game band (difficulty 0..0.4).
        float diff = 0.05f + static_cast<float>((seed >> 3) % 40) / 100.0f;
        if (i == 1 && !destinations.empty()) {
            o.kind = Courier;
            o.targetName = destinations[seed % destinations.size()];
            o.targetBase = o.targetName;
            o.targetCount = 0;
            o.difficulty = 0.02f + static_cast<float>((seed >> 5) % 15) / 100.0f;
            o.reward = moneyForDifficulty(table, o.difficulty);
            o.title = "Courier: " + o.targetName;
            o.description = "Dock at " + o.targetName + " in " + system + ".";
        } else if (i == 2) {
            o.kind = Strike;
            o.targetName = pickSolar(seed);
            o.targetCount = 2;
            o.difficulty = diff + 0.15f;
            o.reward = moneyForDifficulty(table, o.difficulty) * 2;
            o.title = "Strike: " + o.targetName;
            o.description = "Destroy 2 marked " + o.targetName + " ships in " + system + ".";
        } else {
            o.kind = Bounty;
            o.targetName = pickSolar(seed);
            o.targetCount = 1;
            o.difficulty = diff;
            o.reward = moneyForDifficulty(table, o.difficulty);
            o.title = "Bounty: " + o.targetName;
            o.description = "Destroy the marked " + o.targetName + " in " + system + ".";
        }
        offers.push_back(o);
    }
    return offers;
}

bool accept(State& state, const Offer& offer) {
    if (state.active) return false;
    state.active = true;
    state.id = offer.id;
    state.kind = offer.kind;
    state.title = offer.title;
    state.targetName = offer.targetName;
    state.system = offer.targetSystem;
    state.targetBase = offer.targetBase;
    state.targetCount = offer.targetCount;
    state.progress = 0;
    state.reward = offer.reward;
    state.faction = offer.faction;
    return true;
}

bool reportKill(State& state, const std::string& victim) {
    if (!state.active || (state.kind != Bounty && state.kind != Strike)) return false;
    if (!containsCI(victim, state.targetName)) return false;
    if (state.progress < state.targetCount) ++state.progress;
    return true;
}

bool arriveAtBase(State& state, const std::string& base) {
    if (!state.active || state.kind != Courier) return false;
    if (asciiLower(base) != asciiLower(state.targetBase)) return false;
    state.progress = 1;
    return true;
}

bool isComplete(const State& state) {
    if (!state.active) return false;
    if (state.kind == Courier) return state.progress >= 1;
    return state.targetCount > 0 && state.progress >= state.targetCount;
}

void abandon(State& state) {
    state.active = false;
    state.id = 0;
    state.kind = Bounty;
    state.title.clear();
    state.targetName.clear();
    state.system.clear();
    state.targetBase.clear();
    state.targetCount = 0;
    state.progress = 0;
    state.reward = 0;
    state.faction.clear();
}

void clearCompleted(State& state) {
    abandon(state);
    ++state.serial;
}

}  // namespace fldata::mission
