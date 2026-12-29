#pragma once

// NPC patrol + ship weapons for the sandbox systems.
//
// Ship stats, loadouts and weapon values are parsed from the retail
// shiparch/loadouts/weapon_equip/st_equip INI data so the sandbox combat uses
// the shipped numbers instead of hardcoded invented ones.

#include <string>
#include <vector>

namespace fldata {
class Vfs;
}

namespace fldata::npc {

constexpr int kMaxNpcs = 16;
constexpr int kMaxProjectiles = 128;
constexpr int kMaxExplosions = 8;
constexpr int kMaxRoutePoints = 8;
constexpr float kNpcSpeed = 95.0f;
constexpr float kNpcTurnRate = 1.8f;
// Retail guns refire every 0.12-0.25 s, which is lethal with three NPCs on
// one player; keep the shipped damage/speed but slow the volley cadence.
constexpr float kNpcRefireScale = 4.0f;
constexpr float kNpcRespawnSeconds = 8.0f;
constexpr float kNpcHitRadius = 18.0f;
constexpr float kPlayerHitRadius = 14.0f;
constexpr float kNpcObstacleClearance = 160.0f;

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
Vec3 add(const Vec3& a, const Vec3& b);
Vec3 sub(const Vec3& a, const Vec3& b);
Vec3 scale(const Vec3& a, float s);
float dot(const Vec3& a, const Vec3& b);
float length(const Vec3& a);
float distance(const Vec3& a, const Vec3& b);
Vec3 normalize(const Vec3& a);

struct WeaponSpec {
    std::string nickname;
    std::string projectileNickname;
    std::string weaponType;
    float damage = 0.0f;        // Munition.hull_damage
    float refireDelay = 0.25f;  // Gun.refire_delay
    float muzzleVelocity = 600.0f;
    float lifetime = 1.0f;      // Munition.lifetime (range = speed * lifetime)
    float color[3] = {1.0f, 0.25f, 0.12f};
};

struct ShieldSpec {
    std::string nickname;
    float maxCapacity = 0.0f;
    float regenRate = 0.0f;
};

struct ShipSpec {
    std::string nickname;
    float hitPts = 0.0f;
    std::string modelPath;
    std::vector<std::string> materialLibraries;
    ShieldSpec shield;
    WeaponSpec weapon;
    int gunCount = 0;
};

struct Catalog {
    ShipSpec player;
    ShipSpec npcTypes[4];  // fighter, elite, freighter, transport
};

bool loadCatalogFromVfs(Vfs& vfs, Catalog& out, std::string* error = nullptr);
bool parseCatalogText(const std::string& shiparchIni, const std::string& loadoutsIni,
                      const std::string& weaponIni, const std::string& shieldIni,
                      Catalog& out, std::string* error = nullptr);

struct Obstacle {
    Vec3 center;
    float radius = 0.0f;
};

struct Npc {
    bool active = false;
    bool alive = true;
    int typeIndex = 0;
    std::string name;
    std::string faction;
    bool hostile = false;
    Vec3 pos;
    Vec3 forward{0.0f, 0.0f, -1.0f};
    int routeLen = 0;
    Vec3 route[kMaxRoutePoints];
    int waypoint = 0;
    float speed = kNpcSpeed;
    float hull = 0.0f, maxHull = 1.0f;
    float shield = 0.0f, maxShield = 0.0f;
    float shieldRegenDelay = 0.0f;
    float fireCooldown = 0.0f;
    float respawnTimer = 0.0f;
    float respawnDelay = kNpcRespawnSeconds;
    // Population metadata (empty/-1 for the legacy scripted patrol).
    std::string encounter;
    std::string shipArchetype;
    std::string behavior;
    std::string zoneNickname;
    int zoneIndex = -1;
};

struct Projectile {
    bool active = false;
    bool fromPlayer = false;
    int owner = -1;
    Vec3 pos;
    Vec3 vel;
    float life = 0.0f;
    float damage = 0.0f;
    float color[3] = {1.0f, 0.25f, 0.12f};
};

struct Explosion {
    bool active = false;
    Vec3 pos;
    float age = 0.0f;
    float duration = 0.8f;
};

struct World {
    Npc npcs[kMaxNpcs];
    Projectile projectiles[kMaxProjectiles];
    Explosion explosions[kMaxExplosions];
    std::vector<Obstacle> obstacles;
    bool playerRespawnPending = false;
    bool playerDead = false;
    std::string playerDeathKiller;
    std::string playerDeathFaction;

    float playerHull = 0.0f, playerMaxHull = 1.0f;
    float playerShield = 0.0f, playerMaxShield = 0.0f;
    float playerShieldRegenDelay = 0.0f;
    float playerFireCooldown = 0.0f;
    WeaponSpec playerWeapon;
    int playerGuns = 1;

    int playerShots = 0, npcShots = 0;
    int playerHits = 0, npcHits = 0;
    int npcKills = 0, npcRespawns = 0, playerDeaths = 0;

    // Human-readable events emitted by the last step (useful for logs/tests).
    std::vector<std::string> events;
};

// Builds the render transform for a ship model that faces -Z in local space.
void facingMatrices(const Vec3& forward, float model[16], float rot[9]);
void initWorld(World& world, const Catalog& catalog,
               const std::vector<std::vector<Vec3>>& routes,
               const std::vector<Obstacle>& obstacles);
void step(World& world, const Catalog& catalog, float dt, const Vec3& playerPos,
          const Vec3& playerForward, bool fireHeld);
// Restores hull/shield after the death screen finishes. Does not move the player.
void revivePlayer(World& world);
int aliveNpcCount(const World& world);
std::string hudLine(const World& world);

}  // namespace fldata::npc
