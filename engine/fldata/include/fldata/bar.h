#pragma once

// Freelancer bar NPCs parsed from DATA/MISSIONS/mbases.ini.
//
// Each dock visit selects one resolved rumour per NPC deterministically from
// FNV-1a(base nickname, visit number) xor FNV-1a(npc nickname). No retail text
// is stored in the repository; names, rumours and bribe lines resolve at
// runtime through the resource string tables (NameResolver).

#include <cstdint>

#include "fldata/resource.h"

#include <string>
#include <vector>

namespace fldata {

class Vfs;

namespace bar {

struct BribeOffer {
    std::string faction;
    int idsInfo = 0;
    std::string text;
};

struct BarNpc {
    std::string nickname;
    std::string name;
    std::string affiliation;
    std::string room;
    bool offersMissions = false;
    std::string missionType;
    std::string rumor;
    int rumorId = 0;
    std::vector<BribeOffer> bribes;
};

// Loads bar-room NPCs for a base nickname. Returns false only if mbases.ini
// cannot be read; missing/empty data yields an empty vector.
bool loadBarNpcs(Vfs& vfs, const std::string& baseNickname,
                 const resource::NameResolver& names, unsigned visitNumber,
                 std::vector<BarNpc>& out, std::string* error = nullptr);

// Deterministic FNV-1a helper exposed for tests.
std::uint32_t seedFor(const std::string& baseNickname, unsigned visitNumber);

}  // namespace bar
}  // namespace fldata
