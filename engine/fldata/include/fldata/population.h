#pragma once

#include "fldata/npc.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace fldata {
class Vfs;

namespace population {

struct ZoneFaction {
    std::string faction;
    float weight = 1.0f;
};

struct ZoneEncounter {
    std::string encounter;
    int count = 1;
    float weight = 1.0f;
    std::vector<ZoneFaction> factions;
};

struct Zone {
    std::string nickname;
    std::string shape;
    std::string popType;
    std::string pathLabel;
    std::string usage;
    npc::Vec3 pos{};
    float radius = 0.0f;
    float density = 0.0f;
    float repopTime = 0.0f;
    float reliefTime = 0.0f;
    int maxBattleSize = 0;
    std::string densityRestriction;
    std::vector<ZoneFaction> factions;
    std::vector<ZoneEncounter> encounters;
};

struct ShipGroup {
    int minCount = 0;
    int maxCount = 0;
    std::string shipClass;
    std::string pilotJob;
};

struct NpcArchGroup {
    int minCount = 0;
    int maxCount = 0;
    std::string archetype;
};

struct Formation {
    std::string behavior;
    std::string pilotJob;
    std::string formationByClass;
    std::string arrival;
    float zoneCreationDistance = 0.0f;
    std::vector<ShipGroup> groups;
    std::vector<NpcArchGroup> archGroups;
};

struct Encounter {
    std::string nickname;
    std::vector<Formation> formations;
    std::vector<std::pair<int, float>> permutations;
};

struct NpcShipDef {
    std::string nickname;
    std::string shipArchetype;
    std::string loadout;
    std::vector<std::string> classTags;
    bool unlawful = false;
};

struct FactionDef {
    std::string affiliation;
    std::string legality;
    std::vector<std::string> npcShips;
};

struct ShipClassDef {
    std::string nickname;
    std::vector<std::string> members;
};

struct Stats {
    int zones = 0;
    int populatedZones = 0;
    int encountersDeclared = 0;
    int encountersLoaded = 0;
    int formations = 0;
    int formationTemplates = 0;
    int shipArchetypes = 0;
    int npcShipRefs = 0;
    int unresolvedEncounters = 0;
    int unresolvedFactions = 0;
    int unresolvedShipClasses = 0;
    int unresolvedNpcShips = 0;
    int unresolvedArchetypes = 0;
    int unresolvedFormations = 0;
    std::vector<std::string> unresolvedRefs;
};

struct SystemPopulation {
    std::string systemNick;
    std::vector<Zone> zones;
    std::map<std::string, Encounter> encounters;
    std::map<std::string, NpcShipDef> npcShips;
    std::map<std::string, FactionDef> factions;
    std::map<std::string, ShipClassDef> shipClasses;
    std::map<std::string, std::vector<npc::Vec3>> formationOffsets;
    Stats stats;
};

struct SpawnSpec {
    std::string encounter;
    std::string faction;
    std::string npcShip;
    std::string shipArchetype;
    std::string behavior;
    std::string pilotJob;
    std::string zone;
    std::string formationName;
    int formationSlot = 0;
    int zoneIndex = -1;
    int typeIndex = 0;
    float repopDelay = 8.0f;
    float zoneCreationDistance = 0.0f;
};

struct Rng {
    uint32_t state = 1;
    explicit Rng(uint32_t seed = 1) : state(seed ? seed : 1) {}
    uint32_t next();
    float next01();
};

constexpr float kDespawnDistance = 30000.0f;
constexpr float kZoneActivateMargin = 3000.0f;
constexpr float kZoneDespawnMargin = 6000.0f;

bool loadSystemPopulation(Vfs& vfs, const std::string& systemNick,
                          SystemPopulation& out, std::string* error = nullptr);

// Weighted index for non-negative weights; returns -1 for empty/all-zero input.
int weightedIndex(const std::vector<float>& weights, uint32_t random);

float respawnDelayForZone(const Zone& zone);
int zoneTargetCount(const Zone& zone);
int systemSpawnCap();

// Roll one encounter formation, returning all ships of the chosen formation.
bool rollEncounterSpawn(const SystemPopulation& sys, const Zone& zone, const npc::Catalog& catalog,
                        Rng& rng, std::vector<SpawnSpec>& out);

// Picks one ship spawn (one NPC) from a populated zone.
bool pickSpawn(const SystemPopulation& sys, const Zone& zone, const npc::Catalog& catalog,
               Rng& rng, SpawnSpec& out);

// Runtime populator: fills zones, despawns far NPCs and refills zones around the player.
struct Spawner {
    const SystemPopulation* sys = nullptr;
    Rng rng;
    std::vector<npc::Vec3> tradeHubs;
    int spawnedTotal = 0;
    int despawnedTotal = 0;
    std::string lastEncounter;
    std::string lastFaction;
    std::string lastShip;
    std::string lastZone;

    void reset(const SystemPopulation* population, npc::World& world, const npc::Catalog& catalog,
               uint32_t seed, const std::vector<npc::Vec3>& hubs, const npc::Vec3& playerPos);
    void step(npc::World& world, const npc::Catalog& catalog, const npc::Vec3& playerPos);
    int activePopulation(const npc::World& world) const;
};

}  // namespace population
}  // namespace fldata
