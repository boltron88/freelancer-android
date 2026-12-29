#pragma once

#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace fldata::faction {

constexpr float kRepMin = -1.0f;
constexpr float kRepMax = 1.0f;
constexpr float kFriendlyAbove = 0.6f;
constexpr float kHostileBelow = -0.6f;
constexpr float kPriceRepScale = 0.15f;
constexpr float kTradeRepPerUnit = 0.001f;
constexpr float kBribeDelta = 0.10f;

enum class Attitude { Hostile = -1, Neutral = 0, Friendly = 1 };

struct Faction {
    std::string nickname;
    int idsName = 0;
    int idsShortName = 0;
    int idsInfo = 0;
    std::string legality;
    std::map<std::string, float> events;
    std::map<std::string, float> empathyRate;
    std::map<std::string, float> relations;
};

struct Db {
    std::vector<Faction> factions;
    std::unordered_map<std::string, size_t> index;
    std::string playerFaction;
    std::unordered_map<std::string, std::string> baseFaction;

    const Faction* find(const std::string& nickname) const;
    std::string baseFactionFor(const std::string& baseNickname) const;
    Attitude attitude(float rep) const;
    const char* attitudeName(Attitude a) const;
    float priceMultiplier(float rep) const;
    std::map<std::string, float> startingReputation() const;
    // Direct change to one faction plus empathy propagation from that faction.
    void applyChange(std::map<std::string, float>& rep, const std::string& nickname,
                     float delta) const;
    float applyEvent(std::map<std::string, float>& rep, const std::string& nickname,
                     const std::string& event) const;
    std::vector<std::pair<std::string, float>> sorted(const std::map<std::string, float>& rep) const;
};

Db parseIni(const std::string& initialWorld, const std::string& empathy,
            const std::string& factionProps, const std::string& mbases,
            const std::string& newCharacter);
float clampRep(float rep);
// Bribe cost at a bar: 500 + 500 * (1 - rep), so [500, 1500] credits.
long long bribeCost(float rep);

}  // namespace fldata::faction
