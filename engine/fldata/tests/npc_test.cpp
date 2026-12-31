#include "fldata/npc.h"

#include <cassert>
#include <cmath>
#include <string>

using namespace fldata;

static const char* kShiparch = R"(
[Ship]
nickname = bw_fighter
hit_pts = 1800
DA_archetype = ships\border_world\bw_fighter\bw_fighter.cmp
material_library = ships\border_world\bw_ships.mat

[Ship]
nickname = li_fighter
hit_pts = 1300
DA_archetype = ships\liberty\li_fighter\li_fighter.cmp
material_library = ships\liberty\li_ships.mat

[Ship]
nickname = li_elite
hit_pts = 1600
DA_archetype = ships\liberty\li_elite\li_elite.cmp
material_library = ships\liberty\li_ships.mat
)";

static const char* kLoadouts = R"(
[Loadout]
nickname = fc_ou_bw_fighter_loadout01
equip = fc_ou_gun02_mark01, HpWeapon01
equip = fc_ou_gun02_mark01, HpWeapon02
equip = npc_shield03_mark03, HpShield01

[Loadout]
nickname = li_p_li_fighter_loadout01
equip = li_gun01_mark02, HpWeapon01
equip = npc_shield01_mark02, HpShield01

[Loadout]
nickname = li_n_li_elite_loadout01
equip = li_gun01_mark03, HpWeapon01
equip = npc_shield01_mark03, HpShield01
)";

static const char* kWeapons = R"(
[Gun]
nickname = fc_ou_gun02_mark01
refire_delay = 0.25
muzzle_velocity = 600
projectile_archetype = fc_ou_gun02_mark01_ammo

[Munition]
nickname = fc_ou_gun02_mark01_ammo
hull_damage = 113.8
lifetime = 1
weapon_type = W_Particle01

[Gun]
nickname = li_gun01_mark02
refire_delay = 0.12
muzzle_velocity = 750
projectile_archetype = li_gun01_mark02_ammo

[Munition]
nickname = li_gun01_mark02_ammo
hull_damage = 20.4
lifetime = 0.8
weapon_type = W_Laser01

[Gun]
nickname = li_gun01_mark03
refire_delay = 0.12
muzzle_velocity = 750
projectile_archetype = li_gun01_mark03_ammo

[Munition]
nickname = li_gun01_mark03_ammo
hull_damage = 25.4
lifetime = 0.8
weapon_type = W_Laser01
)";

static const char* kShields = R"(
[ShieldGenerator]
nickname = npc_shield03_mark03
max_capacity = 1124
regeneration_rate = 1

[ShieldGenerator]
nickname = npc_shield01_mark02
max_capacity = 821
regeneration_rate = 1

[ShieldGenerator]
nickname = npc_shield01_mark03
max_capacity = 1124
regeneration_rate = 1
)";

static npc::Catalog makeCatalog() {
    npc::Catalog c;
    std::string err;
    assert(npc::parseCatalogText(kShiparch, kLoadouts, kWeapons, kShields, c, &err));
    return c;
}

int main() {
    {
        npc::Catalog c = makeCatalog();
        assert(c.player.nickname == "bw_fighter");
        assert(std::fabs(c.player.hitPts - 1800.0f) < 0.01f);
        assert(c.player.modelPath == "ships\\border_world\\bw_fighter\\bw_fighter.cmp");
        assert(c.player.gunCount == 2);
        assert(std::fabs(c.player.weapon.damage - 113.8f) < 0.01f);
        assert(c.player.weapon.weaponType == "W_Particle01");
        assert(c.player.weapon.color[2] > c.player.weapon.color[0]);  // particle = cyan
        assert(std::fabs(c.player.shield.maxCapacity - 1124.0f) < 0.01f);
        assert(c.npcTypes[0].nickname == "li_fighter");
        assert(c.npcTypes[0].gunCount == 1);
        assert(std::fabs(c.npcTypes[0].weapon.damage - 20.4f) < 0.01f);
        assert(c.npcTypes[0].weapon.color[0] > c.npcTypes[0].weapon.color[2]);  // laser = red
        assert(c.npcTypes[1].nickname == "li_elite");
        assert(c.npcTypes[1].hitPts == 1600.0f);
        assert(c.npcTypes[1].shield.maxCapacity == 1124.0f);
    }

    // Patrol movement and NPC damage to the player.
    {
        npc::Catalog c = makeCatalog();
        npc::World w;
        std::vector<std::vector<npc::Vec3>> routes = {
            {{0, 0, 0}, {2000, 0, 0}},
            {{0, 500, 0}, {2000, 500, 0}},
        };
        npc::initWorld(w, c, routes, {});
        assert(npc::aliveNpcCount(w) == 3);
        assert(w.playerHull == 1800.0f);
        assert(w.playerShield == 1124.0f);
        float startX = w.npcs[0].pos.x;
        npc::Vec3 player{0, 0, 300};
        for (int i = 0; i < 240; ++i) {
            npc::step(w, c, 1.0f / 120.0f, player, {0, 0, 1}, false);
        }
        // Npc 0 faces +X initially; it patrols forward.
        assert(w.npcs[0].pos.x > startX + 50.0f);
        // A second check with the NPC facing the player: place player on route.
        npc::World w2;
        std::vector<std::vector<npc::Vec3>> face = {
            {{0, 0, 0}, {0, 0, 2000}},
            {{0, 50, 0}, {0, 50, 2000}},
        };
        npc::initWorld(w2, c, face, {});
        assert(w2.npcs[0].faction == "li_p_grp");
        assert(w2.npcs[2].faction == "li_n_grp");
        assert(!w2.npcs[0].hostile);
        w2.npcs[0].speed = 0.0f;
        w2.npcs[1].speed = 0.0f;
        w2.npcs[2].speed = 0.0f;
        npc::Vec3 p{0, 0, 300};
        for (int i = 0; i < 480; ++i) {
            npc::step(w2, c, 1.0f / 120.0f, p, {0, 0, 1}, false);
        }
        // Friendly/neutral factions never open fire.
        assert(w2.npcShots == 0);
        assert(w2.playerShield == w2.playerMaxShield && w2.playerHull == w2.playerMaxHull);
        for (int i = 0; i < npc::kMaxNpcs; ++i) w2.npcs[i].hostile = true;
        for (int i = 0; i < 480; ++i) {
            npc::step(w2, c, 1.0f / 120.0f, p, {0, 0, 1}, false);
        }
        assert(w2.npcShots > 0);
        assert(w2.npcHits > 0);
        assert(w2.playerShield < w2.playerMaxShield || w2.playerHull < w2.playerMaxHull);
    }

    // Player fire kills a stalled NPC, then the NPC respawns.
    {
        npc::Catalog c = makeCatalog();
        npc::World w;
        std::vector<std::vector<npc::Vec3>> routes = {
            {{0, 0, 0}, {0, 0, 2000}},
            {{0, 100, 0}, {0, 100, 2000}},
        };
        npc::initWorld(w, c, routes, {});
        for (int i = 0; i < npc::kMaxNpcs; ++i) w.npcs[i].speed = 0.0f;
        // Aim at the first NPC only (others are offset enough to be out of the way).
        npc::Vec3 p{0, 0, 300};
        bool sawKillEvent = false;
        for (int i = 0; i < 1440 && w.npcKills == 0; ++i) {  // up to 12 s
            npc::step(w, c, 1.0f / 120.0f, p, {0, 0, -1}, true);
            for (const auto& e : w.events) {
                if (e.find("kill") != std::string::npos) sawKillEvent = true;
            }
        }
        assert(w.playerShots > 0);
        assert(w.playerHits > 0);
        assert(w.npcKills >= 1);
        assert(sawKillEvent);
        assert(npc::aliveNpcCount(w) < npc::kMaxNpcs);
        bool sawExplosion = false;
        for (int i = 0; i < npc::kMaxExplosions; ++i) sawExplosion = sawExplosion || w.explosions[i].active;
        assert(sawExplosion);
        int killsBefore = w.npcKills;
        for (int i = 0; i < 1200; ++i) {
            npc::step(w, c, 1.0f / 120.0f, p, {0, 0, -1}, false);
        }
        assert(w.npcRespawns >= 1);
        assert(npc::aliveNpcCount(w) >= 1);
        assert(w.npcKills >= killsBefore);
    }

    // Auto-aim leads a fast crossing target instead of shooting at its old position.
    {
        npc::Catalog c = makeCatalog();
        npc::World w;
        npc::initWorld(w, c, {{}, {}}, {});
        for (int i = 0; i < npc::kMaxNpcs; ++i) w.npcs[i].active = false;
        npc::Npc& n = w.npcs[0];
        n = npc::Npc{};
        n.active = true;
        n.alive = true;
        n.pos = {0, 0, -500};
        n.forward = {1, 0, 0};
        n.routeLen = 2;
        n.route[0] = {0, 0, -500};
        n.route[1] = {5000, 0, -500};
        n.waypoint = 1;
        n.speed = 150.0f;
        n.hull = n.maxHull = 5000.0f;
        for (int i = 0; i < 240 && w.playerHits == 0; ++i) {
            npc::step(w, c, 1.0f / 120.0f, {0, 0, 0}, {0, 0, -1}, true);
        }
        assert(w.playerHits > 0);
    }

    // Auto-aim prefers a hostile target in the cone over a closer friendly.
    {
        npc::Catalog c = makeCatalog();
        npc::World w;
        npc::initWorld(w, c, {{}, {}}, {});
        for (int i = 0; i < npc::kMaxNpcs; ++i) w.npcs[i].active = false;
        npc::Npc& friendly = w.npcs[0];
        friendly = npc::Npc{};
        friendly.active = true;
        friendly.alive = true;
        friendly.pos = {68, 0, -188};
        friendly.hull = friendly.maxHull = 5000.0f;
        npc::Npc& hostile = w.npcs[1];
        hostile = npc::Npc{};
        hostile.active = true;
        hostile.alive = true;
        hostile.hostile = true;
        hostile.pos = {0, 0, -500};
        hostile.hull = hostile.maxHull = 10.0f;
        for (int i = 0; i < 240 && w.npcKills == 0; ++i) {
            npc::step(w, c, 1.0f / 120.0f, {0, 0, 0}, {0, 0, -1}, true);
        }
        assert(w.npcKills >= 1);
        assert(friendly.hull == 5000.0f);
    }

    // Obstacle avoidance keeps the patrol out of a station-sized sphere.
    {
        npc::Catalog c = makeCatalog();
        npc::World w;
        std::vector<std::vector<npc::Vec3>> routes = {
            {{-600, 0, 0}, {600, 0, 0}},
            {{-600, 150, 0}, {600, 150, 0}},
        };
        std::vector<npc::Obstacle> obs = {{{0, 0, 0}, 250.0f}};
        npc::initWorld(w, c, routes, obs);
        float minDist = 1e9f;
        for (int i = 0; i < 2400; ++i) {
            npc::step(w, c, 1.0f / 120.0f, {0, 0, 5000}, {0, 0, -1}, false);
            for (int n = 0; n < npc::kMaxNpcs; ++n) {
                if (!w.npcs[n].active) continue;
                minDist = std::min(minDist, npc::length(w.npcs[n].pos));
            }
        }
        assert(minDist > 250.0f);
    }

    // Player death requests a respawn and restores hull/shield.
    {
        npc::Catalog c = makeCatalog();
        npc::World w;
        std::vector<std::vector<npc::Vec3>> routes = {
            {{0, 0, 0}, {0, 0, 2000}},
            {{0, 100, 0}, {0, 100, 2000}},
        };
        npc::initWorld(w, c, routes, {});
        for (int i = 0; i < npc::kMaxNpcs; ++i) {
            w.npcs[i].speed = 0.0f;
            w.npcs[i].hostile = true;
        }
        w.playerHull = 1.0f;
        w.playerShield = 0.0f;
        bool sawDeath = false;
        for (int i = 0; i < 360 && w.playerDeaths == 0; ++i) {
            npc::step(w, c, 1.0f / 120.0f, {0, 0, 300}, {0, 0, -1}, false);
            if (w.playerRespawnPending) sawDeath = true;
        }
        assert(w.playerDeaths == 1);
        assert(sawDeath);
        assert(w.playerDead);
        assert(w.playerRespawnPending);
        assert(w.playerHull == 0.0f);
        assert(!w.playerDeathKiller.empty() && !w.playerDeathFaction.empty());
        int deaths = w.playerDeaths;
        npc::step(w, c, 1.0f / 120.0f, {0, 0, 300}, {0, 0, -1}, false);
        assert(w.playerDeaths == deaths);
        npc::revivePlayer(w);
        assert(!w.playerDead && !w.playerRespawnPending);
        assert(w.playerHull == w.playerMaxHull);
        assert(w.playerShield == w.playerMaxShield);
    }

    // HUD line exposes HULL/SHIELD/NPC/kills.
    {
        npc::Catalog c = makeCatalog();
        npc::World w;
        npc::initWorld(w, c, {{{0, 0, 0}, {2000, 0, 0}}}, {});
        std::string line = npc::hudLine(w);
        assert(line.find("HULL") != std::string::npos);
        assert(line.find("SHIELD") != std::string::npos);
        assert(line.find("NPC") != std::string::npos);
        assert(line.find("1800") != std::string::npos);
        assert(line.find("1124") != std::string::npos);
    }
    // Model facing matrix maps local -Z to travel direction for arbitrary headings,
    // and stepped NPCs move along their forward vector (smooth turn per frame).
    {
        const fldata::npc::Vec3 dirs[] = {{0, 0, -1}, {1, 0, 0}, {0.6f, 0.2f, -0.8f}, {0, 1, 0}};
        for (const auto& d : dirs) {
            auto f = fldata::npc::normalize(d);
            float model[16], rot[9];
            fldata::npc::facingMatrices(f, model, rot);
            float px = model[0] * 0 + model[4] * 0 + model[8] * -1;
            float py = model[1] * 0 + model[5] * 0 + model[9] * -1;
            float pz = model[2] * 0 + model[6] * 0 + model[10] * -1;
            float dl = std::sqrt((px - f.x) * (px - f.x) + (py - f.y) * (py - f.y) + (pz - f.z) * (pz - f.z));
            assert(dl < 1e-4f);
            float rx = rot[0] * 0 + rot[1] * 0 + rot[2] * -1;
            float ry = rot[3] * 0 + rot[4] * 0 + rot[5] * -1;
            float rz = rot[6] * 0 + rot[7] * 0 + rot[8] * -1;
            assert(std::fabs(rx - f.x) < 1e-4f && std::fabs(ry - f.y) < 1e-4f &&
                   std::fabs(rz - f.z) < 1e-4f);
        }
        fldata::npc::Catalog c = makeCatalog();
        fldata::npc::World w;
        std::vector<std::vector<fldata::npc::Vec3>> routes = {{{0, 0, 0}, {2000, 0, 0}}};
        fldata::npc::initWorld(w, c, routes, {});
        fldata::npc::Vec3 before = w.npcs[0].pos;
        fldata::npc::step(w, c, 1.0f / 60.0f, {0, 0, 0}, {0, 0, -1}, false);
        fldata::npc::Vec3 delta = fldata::npc::sub(w.npcs[0].pos, before);
        float dl = fldata::npc::length(delta);
        assert(dl > 0.0f);
        fldata::npc::Vec3 moveDir = fldata::npc::scale(delta, 1.0f / dl);
        float align = fldata::npc::dot(moveDir, w.npcs[0].forward);
        assert(align > 0.9999f);
    }
    return 0;
}
