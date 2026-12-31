#include "fldata/npc.h"
#include "fldata/population.h"
#include "fldata/vfs.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace fldata;

static int failures = 0;
#define assert(cond)                                                             \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

static void writeFile(const std::filesystem::path& p, const std::string& text) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream out(p);
    out << text;
}

static const char* kShipClasses =
    "[ShipClass]\nnickname = sc_fighters\nmember = class_fighter\n"
    "[ShipClass]\nnickname = sc_freighters\nmember = class_freighter\n"
    "[ShipClass]\nnickname = sc_transports\nmember = class_transport\n";

static const char* kNpcShips =
    "[NPCShipArch]\nnickname = ns_fighter\nship_archetype = li_fighter\n"
    "loadout = x\nnpc_class = lawful, class_fighter\n"
    "[NPCShipArch]\nnickname = ns_freighter\nship_archetype = li_freighter\n"
    "loadout = x\nnpc_class = lawful, class_freighter\n"
    "[NPCShipArch]\nnickname = ns_transport\nship_archetype = ge_transport\n"
    "loadout = x\nnpc_class = lawful, class_transport\n"
    "[NPCShipArch]\nnickname = ns_elite\nship_archetype = li_elite\n"
    "loadout = x\nnpc_class = lawful, class_fighter\n";

static const char* kFactionProps =
    "[FactionProps]\naffiliation = li_p_grp\nlegality = lawful\nnpc_ship = ns_fighter\n"
    "[FactionProps]\naffiliation = li_c_grp\nlegality = lawful\n"
    "npc_ship = ns_freighter\nnpc_ship = ns_transport\n";

static const char* kEncounterWar =
    "[EncounterFormation]\nship_by_class = 1, 1, sc_fighters\n"
    "formation_by_class = fighters\nbehavior = wander\n"
    "arrival = all, -tradelane\nzone_creation_distance = 800\n";

static const char* kEncounterTrade =
    "[EncounterFormation]\nship_by_class = 1, 1, sc_transports\n"
    "formation_by_class = fighters\nbehavior = trade\n"
    "arrival = all\nzone_creation_distance = 800\n"
    "[EncounterFormation]\nship_by_npc_arch = 1, 1, li_elite\n"
    "behavior = patrol_path\nzone_creation_distance = 0\n";

static const char* kSystemIni =
    "[EncounterParameters]\nnickname = enc_war\n"
    "filename = missions\\encounters\\enc_war.ini\n"
    "[EncounterParameters]\nnickname = enc_trade\n"
    "filename = missions\\encounters\\enc_trade.ini\n"
    "[EncounterParameters]\nnickname = enc_missing\n"
    "filename = missions\\encounters\\enc_missing.ini\n"
    "[zone]\nnickname = zone_alpha\npos = 0, 0, 0\nsize = 3000\n"
    "encounter = enc_war, 1, 1\nfaction_weight = li_p_grp, 1\n"
    "density = 12\nmax_battle_size = 8\nrepop_time = 5\n"
    "path_label = patrolA, 1\ndensity_restriction = low\n"
    "[zone]\nnickname = zone_beta\npos = 50000, 0, 0\nsize = 2000\n"
    "encounter = enc_trade, 1, 1\nfaction_weight = li_c_grp, 1\n"
    "density = 0.4\nmax_battle_size = 0\nrepop_time = 0\n";

static const char* kFormations =
    "[Formation]\nnickname = fighter_basic\npos = 0, 0, 0\npos = -50, 0, 10\n"
    "[Formation]\nnickname = transport_liberty\npos = 0, 0, 0\npos = 40, 0, 20\n";

static npc::Catalog testCatalog() {
    npc::Catalog cat;
    cat.npcTypes[0].nickname = "li_fighter";
    cat.npcTypes[1].nickname = "li_elite";
    cat.npcTypes[2].nickname = "li_freighter";
    cat.npcTypes[3].nickname = "ge_transport";
    return cat;
}

int main() {
    namespace fs = std::filesystem;
    fs::path root = fs::temp_directory_path() / "fldata_population_test";
    fs::remove_all(root);
    writeFile(root / "DATA/MISSIONS/shipclasses.ini", kShipClasses);
    writeFile(root / "DATA/MISSIONS/npcships.ini", kNpcShips);
    writeFile(root / "DATA/MISSIONS/faction_prop.ini", kFactionProps);
    writeFile(root / "DATA/MISSIONS/formations.ini", kFormations);
    writeFile(root / "DATA/MISSIONS/ENCOUNTERS/enc_war.ini", kEncounterWar);
    writeFile(root / "DATA/MISSIONS/ENCOUNTERS/enc_trade.ini", kEncounterTrade);
    writeFile(root / "DATA/UNIVERSE/SYSTEMS/Sys01/Sys01.ini", kSystemIni);

    Vfs vfs(root.string());
    population::SystemPopulation sys;
    std::string err;
    assert(population::loadSystemPopulation(vfs, "Sys01", sys, &err));
    assert(sys.zones.size() == 2);
    assert(sys.encounters.size() == 2);
    assert(sys.stats.encountersLoaded == 2);
    assert(sys.stats.unresolvedEncounters == 1);
    bool listedMissing = false;
    for (const auto& ref : sys.stats.unresolvedRefs) {
        if (ref.find("enc_missing") != std::string::npos) listedMissing = true;
    }
    assert(listedMissing);
    assert(!sys.stats.unresolvedRefs.empty());
    assert(sys.stats.formationTemplates == 2);
    assert(sys.zones[0].densityRestriction == "low");
    assert(sys.zones[0].reliefTime == 0.0f);  // absent in fixture
    assert(sys.zones[0].pathLabel == "patrolA, 1");
    assert(population::systemSpawnCap() == 16);
    assert(population::systemSpawnCap() == npc::kMaxNpcs);

    // Density soft cap and max_battle_size.
    assert(population::zoneTargetCount(sys.zones[0]) == 8);
    population::Zone small = sys.zones[0];
    small.density = 0.4f;
    small.maxBattleSize = 0;
    assert(population::zoneTargetCount(small) == 1);
    small.density = 3.4f;
    assert(population::zoneTargetCount(small) == 3);
    small.maxBattleSize = 2;
    assert(population::zoneTargetCount(small) == 2);

    assert(population::respawnDelayForZone(sys.zones[0]) == 5.0f);
    assert(population::respawnDelayForZone(sys.zones[1]) == npc::kNpcRespawnSeconds);

    assert(population::weightedIndex({}, 0) == -1);
    assert(population::weightedIndex({0.0f, 0.0f}, 1) == -1);
    assert(population::weightedIndex({1.0f, 3.0f}, 0) == 0);
    assert(population::weightedIndex({1.0f, 3.0f}, 99) == 0);
    assert(population::weightedIndex({1.0f, 3.0f}, 250) == 0);
    assert(population::weightedIndex({1.0f, 3.0f}, 260) == 0);
    assert(population::weightedIndex({1.0f, 3.0f}, 2147483648u) == 1);
    assert(population::weightedIndex({0.0f, 0.0f}, 1) == -1);

    // Deterministic encounter/formation roll.
    npc::Catalog cat = testCatalog();
    population::Rng r1(12345), r2(12345);
    std::vector<population::SpawnSpec> a, b;
    assert(population::rollEncounterSpawn(sys, sys.zones[1], cat, r1, a));
    assert(population::rollEncounterSpawn(sys, sys.zones[1], cat, r2, b));
    assert(!a.empty() && a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i) {
        assert(a[i].faction == b[i].faction);
        assert(a[i].encounter == b[i].encounter);
        assert(a[i].shipArchetype == b[i].shipArchetype);
    }
    // Zone beta only has enc_trade (transport or ship_by_npc_arch patrol).
    bool sawTransportOrElite = false;
    for (const auto& s : a) {
        if (s.typeIndex == 3 || s.typeIndex == 1) sawTransportOrElite = true;
        assert(s.repopDelay == npc::kNpcRespawnSeconds);
        if (s.behavior == "wander") assert(s.formationName == "fighter_basic");
    }
    assert(sawTransportOrElite);

    // Repeat until trade formation comes up; verify type mapping & creation distance.
    bool sawTrade = false, sawArch = false;
    population::Rng r3(7);
    for (int i = 0; i < 100 && (!sawTrade || !sawArch); ++i) {
        std::vector<population::SpawnSpec> specs;
        assert(population::rollEncounterSpawn(sys, sys.zones[1], cat, r3, specs));
        for (const auto& s : specs) {
            if (s.behavior == "trade") {
                sawTrade = true;
                assert(s.typeIndex == 3);
                assert(s.zoneCreationDistance == 800.0f);
            }
            if (s.behavior == "patrol_path") {
                sawArch = true;
                assert(s.typeIndex == 1);
                assert(s.shipArchetype == "li_elite");
            }
        }
    }
    assert(sawTrade && sawArch);

    // Spawner: fills near player, respects zone_creation_distance and global cap.
    npc::World world;
    std::vector<std::vector<npc::Vec3>> routes = {{{0, 0, 0}, {1000, 0, 0},
                                                   {0, 0, 1000}, {-1000, 0, 0}}};
    npc::initWorld(world, cat, routes, {});
    population::Spawner sp;
    npc::Vec3 player{0.0f, 0.0f, 0.0f};
    sp.reset(&sys, world, cat, 42, {{800.0f, 0.0f, 0.0f}}, player);
    int active = sp.activePopulation(world);
    assert(active > 0);
    assert(active <= population::systemSpawnCap());
    for (const auto& n : world.npcs) {
        if (!n.active || n.zoneIndex < 0) continue;
        assert(n.zoneNickname == "zone_alpha");
        assert(n.typeIndex >= 0 && n.typeIndex <= 3);
        if (n.encounter == "enc_trade") {
            assert(npc::distance(n.pos, player) >= 800.0f);
        }
    }

    // Campaign ships use zoneIndex -2; the spawner must count them toward the
    // cap instead of spinning when only one free slot remains.
    for (int i = 0; i < npc::kMaxNpcs; ++i) {
        world.npcs[i] = npc::Npc{};
        world.npcs[i].active = true;
        world.npcs[i].alive = true;
        world.npcs[i].zoneIndex = -2;
    }
    world.npcs[0] = npc::Npc{};
    sp.step(world, cat, player);
    assert(sp.activePopulation(world) == 1);

    // Global cap across zones: move player between zones and ensure never > 16.
    npc::Vec3 beta{50000.0f, 0.0f, 0.0f};
    sp.step(world, cat, beta);
    assert(sp.activePopulation(world) <= population::systemSpawnCap());

    // Despawn when player leaves; population count falls.
    int before = sp.activePopulation(world);
    sp.step(world, cat, {200000.0f, 0.0f, 0.0f});
    assert(sp.activePopulation(world) == 0);
    assert(sp.despawnedTotal >= before);

    // Far trade hubs must not spawn traffic beyond reach and churn the cap.
    sp.reset(&sys, world, cat, 42,
             {{500000.0f, 0.0f, 0.0f}, {600000.0f, 0.0f, 0.0f}}, beta);
    int spawnedAfterReset = sp.spawnedTotal;
    assert(spawnedAfterReset > 0);
    sp.step(world, cat, beta);
    assert(sp.spawnedTotal == spawnedAfterReset);
    assert(sp.despawnedTotal == 0);

    // Respawn timing honours repop_time.
    sp.reset(&sys, world, cat, 42, {{800.0f, 0.0f, 0.0f}}, player);
    int idx = -1;
    for (int i = 0; i < npc::kMaxNpcs; ++i) {
        if (world.npcs[i].active && world.npcs[i].zoneIndex >= 0) { idx = i; break; }
    }
    assert(idx >= 0);
    npc::Npc& victim = world.npcs[idx];
    float delay = victim.respawnDelay;
    assert(delay > 0.0f);
    victim.alive = false;
    victim.respawnTimer = delay;
    npc::step(world, cat, 0.1f, player, {0, 0, -1}, false);
    assert(!victim.alive);
    for (int i = 0; i < 60; ++i) npc::step(world, cat, 0.1f, player, {0, 0, -1}, false);
    assert(victim.alive);

    // Trade arrival despawn/repop path: trade NPC at last route waypoint.
    npc::Npc& trader = world.npcs[idx];
    trader.encounter = "enc_trade";
    trader.behavior = "trade";
    trader.routeLen = 2;
    trader.route[0] = {0, 0, 0};
    trader.route[1] = {100, 0, 0};
    trader.pos = {99, 0, 0};
    trader.waypoint = 1;
    trader.alive = true;
    trader.respawnDelay = 5.0f;
    npc::step(world, cat, 0.1f, player, {0, 0, -1}, false);
    assert(!trader.alive);
    assert(trader.respawnTimer > 0.0f);

    fs::remove_all(root);
    if (failures) {
        std::fprintf(stderr, "population_test: %d failure(s)\n", failures);
        return 1;
    }
    std::cout << "population_test: OK\n";
    return 0;
}
