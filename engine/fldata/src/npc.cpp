#include "fldata/npc.h"

#include "fldata/ini.h"
#include "fldata/vfs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace fldata::npc {

Vec3 add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 scale(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(const Vec3& a) { return std::sqrt(dot(a, a)); }
float distance(const Vec3& a, const Vec3& b) { return length(sub(a, b)); }
Vec3 normalize(const Vec3& a) {
    float len = length(a);
    if (len < 1e-6f) return {0.0f, 0.0f, -1.0f};
    return scale(a, 1.0f / len);
}

void facingMatrices(const Vec3& forward, float model[16], float rot[9]) {
    Vec3 f = normalize(forward);
    Vec3 right = normalize(Vec3{-f.z, 0.0f, f.x});
    if (std::fabs(f.y) > 0.99f) right = {1.0f, 0.0f, 0.0f};
    Vec3 up{right.y * f.z - right.z * f.y, right.z * f.x - right.x * f.z,
            right.x * f.y - right.y * f.x};
    for (int i = 0; i < 16; ++i) model[i] = 0.0f;
    model[0] = right.x; model[1] = right.y; model[2] = right.z;
    model[4] = up.x;    model[5] = up.y;    model[6] = up.z;
    model[8] = -f.x;    model[9] = -f.y;    model[10] = -f.z;
    model[15] = 1.0f;
    // Row-major inverse/transpose layout used for normal and center rotation.
    rot[0] = right.x; rot[1] = up.x; rot[2] = -f.x;
    rot[3] = right.y; rot[4] = up.y; rot[5] = -f.y;
    rot[6] = right.z; rot[7] = up.z; rot[8] = -f.z;
}

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(std::string_view v) {
    size_t a = 0, b = v.size();
    while (a < b && std::isspace(static_cast<unsigned char>(v[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(v[b - 1]))) --b;
    return std::string(v.substr(a, b - a));
}

// Sections in shiparch/loadouts/equipment are named by their repeated
// "[Ship]" / "[Loadout]" headers; the nickname entry identifies the item.
const IniSection* findByNickname(const IniDocument& doc, std::string_view nickname) {
    std::string want = lower(std::string(nickname));
    for (const IniSection& s : doc.sections()) {
        for (const IniEntry& e : s.entries) {
            if (lower(e.key) == "nickname" && lower(trim(e.value)) == want) return &s;
        }
    }
    return nullptr;
}

bool getString(const IniSection* s, std::string_view key, std::string& out) {
    if (!s) return false;
    std::string want = lower(std::string(key));
    for (const IniEntry& e : s->entries) {
        if (lower(e.key) == want) {
            out = trim(e.value);
            return true;
        }
    }
    return false;
}

bool getFloat(const IniSection* s, std::string_view key, float& out) {
    std::string v;
    if (!getString(s, key, v)) return false;
    char* end = nullptr;
    float f = std::strtof(v.c_str(), &end);
    if (!end || end == v.c_str()) return false;
    out = f;
    return true;
}

void setWeaponColor(const std::string& weaponType, float color[3]) {
    std::string t = lower(weaponType);
    if (t.find("laser") != std::string::npos) {
        color[0] = 2.2f; color[1] = 0.25f; color[2] = 0.12f;  // red NPC laser
    } else if (t.find("particle") != std::string::npos) {
        color[0] = 0.25f; color[1] = 2.0f; color[2] = 1.8f;  // cyan player particle
    } else {
        color[0] = 2.0f; color[1] = 1.2f; color[2] = 0.3f;
    }
}

const IniSection* findEquipmentSection(const IniDocument& doc, const std::string& nickname) {
    return findByNickname(doc, nickname);
}

bool resolveWeapon(const IniSection* gunSection, const IniDocument& weaponDoc,
                   const std::string& gunNick, WeaponSpec& out, std::string* error) {
    if (!gunSection) {
        if (error) *error = "missing gun section for " + gunNick;
        return false;
    }
    out = WeaponSpec{};
    out.nickname = gunNick;
    if (!getFloat(gunSection, "refire_delay", out.refireDelay) ||
        !getFloat(gunSection, "muzzle_velocity", out.muzzleVelocity) ||
        !getString(gunSection, "projectile_archetype", out.projectileNickname)) {
        if (error) *error = "incomplete gun data for " + gunNick;
        return false;
    }
    const IniSection* mun = findEquipmentSection(weaponDoc, out.projectileNickname);
    if (!mun || !getFloat(mun, "hull_damage", out.damage) ||
        !getFloat(mun, "lifetime", out.lifetime)) {
        if (error) *error = "incomplete munition data for " + out.projectileNickname;
        return false;
    }
    getString(mun, "weapon_type", out.weaponType);
    setWeaponColor(out.weaponType, out.color);
    return true;
}

bool resolveShip(const IniDocument& shipDoc, const IniDocument& loadoutDoc,
                 const IniDocument& weaponDoc, const IniDocument& shieldDoc,
                 const std::string& hullNick, const std::string& loadoutNick,
                 ShipSpec& out, std::string* error) {
    out = ShipSpec{};
    out.nickname = hullNick;
    const IniSection* hull = findByNickname(shipDoc, hullNick);
    if (!hull) {
        if (error) *error = "missing shiparch entry " + hullNick;
        return false;
    }
    if (!getFloat(hull, "hit_pts", out.hitPts) ||
        !getString(hull, "DA_archetype", out.modelPath)) {
        if (error) *error = "incomplete shiparch entry " + hullNick;
        return false;
    }
    for (const IniEntry& e : hull->entries) {
        if (lower(e.key) == "material_library") out.materialLibraries.push_back(trim(e.value));
    }
    const IniSection* loadout = findByNickname(loadoutDoc, loadoutNick);
    if (!loadout) {
        if (error) *error = "missing loadout " + loadoutNick;
        return false;
    }
    bool gotShield = false, gotWeapon = false;
    for (const IniEntry& e : loadout->entries) {
        if (lower(e.key) != "equip") continue;
        // Value is "<equipment nickname>, <hardpoint>".
        std::string equip = trim(e.value);
        size_t comma = equip.find(',');
        if (comma != std::string::npos) equip = trim(std::string_view(equip).substr(0, comma));
        const IniSection* item = findEquipmentSection(weaponDoc, equip);
        if (item) {
            std::string proj;
            if (!getString(item, "projectile_archetype", proj)) continue;
            ++out.gunCount;
            if (!gotWeapon) {
                WeaponSpec w;
                if (!resolveWeapon(item, weaponDoc, equip, w, error)) return false;
                out.weapon = w;
                gotWeapon = true;
            }
            continue;
        }
        const IniSection* shield = findEquipmentSection(shieldDoc, equip);
        if (shield && getFloat(shield, "max_capacity", out.shield.maxCapacity)) {
            out.shield.nickname = equip;
            getFloat(shield, "regeneration_rate", out.shield.regenRate);
            gotShield = true;
        }
    }
    if (!gotWeapon) {
        if (error) *error = "loadout has no gun: " + loadoutNick;
        return false;
    }
    if (!gotShield) {
        if (error) *error = "loadout has no shield: " + loadoutNick;
        return false;
    }
    return true;
}

float distPointSegmentSq(const Vec3& p, const Vec3& a, const Vec3& b) {
    Vec3 ab = sub(b, a);
    float denom = dot(ab, ab);
    float t = denom > 1e-6f ? dot(sub(p, a), ab) / denom : 0.0f;
    t = std::max(0.0f, std::min(1.0f, t));
    Vec3 closest = add(a, scale(ab, t));
    Vec3 d = sub(p, closest);
    return dot(d, d);
}

Projectile* freeProjectile(World& world) {
    for (int i = 0; i < kMaxProjectiles; ++i) {
        if (!world.projectiles[i].active) return &world.projectiles[i];
    }
    return nullptr;
}

void spawnExplosion(World& world, const Vec3& pos) {
    for (int i = 0; i < kMaxExplosions; ++i) {
        if (!world.explosions[i].active) {
            world.explosions[i].active = true;
            world.explosions[i].pos = pos;
            world.explosions[i].age = 0.0f;
            return;
        }
    }
}

void applyDamage(float& shield, float& hull, float damage) {
    if (shield > 0.0f) {
        float absorbed = std::min(shield, damage);
        shield -= absorbed;
        damage -= absorbed;
    }
    if (damage > 0.0f) hull = std::max(0.0f, hull - damage);
}

void pushEvent(World& world, const std::string& text) {
    world.events.push_back(text);
    if (world.events.size() > 32) world.events.erase(world.events.begin());
}

}  // namespace

bool parseCatalogText(const std::string& shiparchIni, const std::string& loadoutsIni,
                      const std::string& weaponIni, const std::string& shieldIni,
                      Catalog& out, std::string* error) {
    IniDocument shipDoc = IniDocument::parse(shiparchIni);
    IniDocument loadoutDoc = IniDocument::parse(loadoutsIni);
    IniDocument weaponDoc = IniDocument::parse(weaponIni);
    IniDocument shieldDoc = IniDocument::parse(shieldIni);
    if (!resolveShip(shipDoc, loadoutDoc, weaponDoc, shieldDoc, "bw_fighter",
                     "fc_ou_bw_fighter_loadout01", out.player, error)) {
        return false;
    }
    if (!resolveShip(shipDoc, loadoutDoc, weaponDoc, shieldDoc, "li_fighter",
                     "li_p_li_fighter_loadout01", out.npcTypes[0], error)) {
        return false;
    }
    if (!resolveShip(shipDoc, loadoutDoc, weaponDoc, shieldDoc, "li_elite",
                     "li_n_li_elite_loadout01", out.npcTypes[1], error)) {
        return false;
    }
    std::string ignored;
    if (!resolveShip(shipDoc, loadoutDoc, weaponDoc, shieldDoc, "li_freighter",
                     "co_li_freighter_loadout01", out.npcTypes[2], &ignored)) {
        out.npcTypes[2] = ShipSpec{};
    }
    if (!resolveShip(shipDoc, loadoutDoc, weaponDoc, shieldDoc, "ge_transport",
                     "co_li_freighter_loadout01", out.npcTypes[3], &ignored)) {
        out.npcTypes[3] = ShipSpec{};
    }
    return true;
}

bool loadCatalogFromVfs(Vfs& vfs, Catalog& out, std::string* error) {
    std::string shiparch, loadouts, weapons, shields;
    if (!vfs.readFile("DATA/SHIPS/shiparch.ini", shiparch, error) ||
        !vfs.readFile("DATA/SHIPS/loadouts.ini", loadouts, error) ||
        !vfs.readFile("DATA/EQUIPMENT/weapon_equip.ini", weapons, error) ||
        !vfs.readFile("DATA/EQUIPMENT/st_equip.ini", shields, error)) {
        return false;
    }
    return parseCatalogText(shiparch, loadouts, weapons, shields, out, error);
}

void initWorld(World& world, const Catalog& catalog,
               const std::vector<std::vector<Vec3>>& routes,
               const std::vector<Obstacle>& obstacles) {
    world = World{};
    world.obstacles = obstacles;
    world.playerMaxHull = catalog.player.hitPts;
    world.playerHull = world.playerMaxHull;
    world.playerMaxShield = catalog.player.shield.maxCapacity;
    world.playerShield = world.playerMaxShield;
    world.playerWeapon = catalog.player.weapon;
    world.playerGuns = std::max(1, catalog.player.gunCount);

    const Vec3 formation[3] = {
        {0.0f, 0.0f, 0.0f},
        {160.0f, 35.0f, 120.0f},
        {-120.0f, 70.0f, 150.0f},
    };
    const char* names[3] = {"Patrol Alpha", "Patrol Bravo", "Elite One"};

    for (int i = 0; i < 3; ++i) {
        const int type = i == 2 ? 1 : 0;
        const ShipSpec& spec = catalog.npcTypes[type];
        Npc& n = world.npcs[i];
        n.active = true;
        n.alive = true;
        n.typeIndex = type;
        n.name = names[i];
        // Loadout prefix matches faction_prop.ini npc_ship affiliation.
        n.faction = (type == 1) ? "li_n_grp" : "li_p_grp";
        n.maxHull = spec.hitPts;
        n.hull = n.maxHull;
        n.maxShield = spec.shield.maxCapacity;
        n.shield = n.maxShield;
        n.fireCooldown = 1.0f + 0.25f * static_cast<float>(i);
        n.shieldRegenDelay = 0.0f;
        n.speed = kNpcSpeed;
        n.respawnTimer = 0.0f;
        n.respawnDelay = kNpcRespawnSeconds;

        const std::vector<Vec3>* route = nullptr;
        if (!routes.empty()) {
            size_t index = (type == 1 && routes.size() > 1) ? 1 : 0;
            route = &routes[index];
        }
        if (route) {
            int count = static_cast<int>(std::min<size_t>(route->size(), kMaxRoutePoints));
            n.routeLen = count;
            for (int k = 0; k < count; ++k) {
                n.route[k] = add((*route)[static_cast<size_t>(k)], formation[i]);
            }
        }
        if (n.routeLen >= 2) {
            n.pos = n.route[0];
            n.waypoint = 1;
            n.forward = normalize(sub(n.route[1], n.route[0]));
        } else if (n.routeLen == 1) {
            n.pos = n.route[0];
            n.waypoint = 0;
        } else {
            n.pos = add({0.0f, 250.0f, -23800.0f}, formation[i]);
            n.waypoint = 0;
        }
    }
}

void step(World& world, const Catalog& catalog, float dt, const Vec3& playerPos,
          const Vec3& playerForward, bool fireHeld) {
    world.events.clear();
    if (dt <= 0.0f) return;
    if (dt > 0.1f) dt = 0.1f;
    for (int i = 0; i < kMaxExplosions; ++i) {
        Explosion& e = world.explosions[i];
        if (e.active) {
            e.age += dt;
            if (e.age >= e.duration) e.active = false;
        }
    }
    if (world.playerDead) return;
    world.playerRespawnPending = false;

    // Player shield regeneration (real regen_rate is per second).
    if (world.playerShieldRegenDelay > 0.0f) {
        world.playerShieldRegenDelay -= dt;
    } else if (world.playerShield < world.playerMaxShield) {
        world.playerShield = std::min(world.playerMaxShield,
                                      world.playerShield + catalog.player.shield.regenRate * dt);
    }

    // Player weapons: loadout guns fire in parallel from wing offsets.
    world.playerFireCooldown -= dt;
    if (world.playerFireCooldown < 0.0f) world.playerFireCooldown = 0.0f;
    if (fireHeld && world.playerFireCooldown <= 0.0f) {
        Vec3 fwd = normalize(playerForward);
        // Touch fire has no mouse crosshair: converge on the nearest hostile in
        // a 60-degree forward cone, otherwise shoot straight ahead.
        Vec3 aim = fwd;
        const float shotSpeed = std::max(1.0f, world.playerWeapon.muzzleVelocity);
        auto pickTarget = [&](bool hostileOnly, float& bestDist) {
            for (int i = 0; i < kMaxNpcs; ++i) {
                const Npc& n = world.npcs[i];
                if (!n.active || !n.alive) continue;
                if (hostileOnly && !n.hostile) continue;
                // Lead moving targets along their current velocity so auto-aim meets them.
                Vec3 leadPos = n.pos;
                if (n.routeLen > 0) {
                    for (int it = 0; it < 3; ++it) {
                        float t = length(sub(leadPos, playerPos)) / shotSpeed;
                        leadPos = add(n.pos, scale(n.forward, n.speed * t));
                    }
                }
                Vec3 to = sub(leadPos, playerPos);
                float d = length(to);
                if (d < 1.0f ||
                    d > world.playerWeapon.muzzleVelocity * world.playerWeapon.lifetime + 150.0f) continue;
                if (dot(fwd, normalize(to)) < 0.5f) continue;
                if (d < bestDist) {
                    bestDist = d;
                    aim = normalize(to);
                }
            }
        };
        float bestDist = 1e9f;
        pickTarget(true, bestDist);
        if (bestDist > 1.0e8f) pickTarget(false, bestDist);
        Vec3 up{0.0f, 1.0f, 0.0f};
        if (std::fabs(aim.y) > 0.95f) up = Vec3{0.0f, 0.0f, 1.0f};
        Vec3 right = normalize({aim.y * up.z - aim.z * up.y,
                                aim.z * up.x - aim.x * up.z,
                                aim.x * up.y - aim.y * up.x});
        Vec3 up2 = normalize({right.y * aim.z - right.z * aim.y,
                              right.z * aim.x - right.x * aim.z,
                              right.x * aim.y - right.y * aim.x});
        for (int g = 0; g < world.playerGuns; ++g) {
            Projectile* p = freeProjectile(world);
            if (!p) break;
            float lateral = (static_cast<float>(g) - 0.5f * static_cast<float>(world.playerGuns - 1)) * 5.0f;
            Vec3 dir = normalize(add(add(aim, scale(right, lateral * 0.004f)), scale(up2, lateral * 0.002f)));
            *p = Projectile{};
            p->active = true;
            p->fromPlayer = true;
            p->owner = -1;
            p->pos = add(add(playerPos, scale(aim, 18.0f)), scale(right, lateral));
            p->vel = scale(dir, world.playerWeapon.muzzleVelocity);
            p->life = world.playerWeapon.lifetime;
            p->damage = world.playerWeapon.damage;
            for (int c = 0; c < 3; ++c) p->color[c] = world.playerWeapon.color[c];
            ++world.playerShots;
        }
        world.playerFireCooldown = world.playerWeapon.refireDelay;
        pushEvent(world, "player fire");
    }

    for (int i = 0; i < kMaxNpcs; ++i) {
        Npc& n = world.npcs[i];
        if (!n.active) continue;
        if (!n.alive) {
            n.respawnTimer -= dt;
            if (n.respawnTimer <= 0.0f) {
                n.alive = true;
                n.hull = n.maxHull;
                n.shield = n.maxShield;
                n.shieldRegenDelay = 0.0f;
                n.fireCooldown = 1.0f;
                n.pos = n.routeLen > 0 ? n.route[0] : Vec3{0.0f, 250.0f, -23800.0f};
                n.waypoint = n.routeLen > 1 ? 1 : 0;
                if (n.routeLen >= 2) n.forward = normalize(sub(n.route[1], n.route[0]));
                ++world.npcRespawns;
                pushEvent(world, "npc respawn " + n.name);
            }
            continue;
        }
        if (n.shieldRegenDelay > 0.0f) {
            n.shieldRegenDelay -= dt;
        } else if (n.shield < n.maxShield) {
            n.shield = std::min(n.maxShield,
                                n.shield + catalog.npcTypes[n.typeIndex].shield.regenRate * dt);
        }

        // Patrol: fly toward the current waypoint, advancing on arrival.
        if (n.routeLen > 0) {
            if (n.routeLen == 1) {
                n.forward = normalize(sub(n.route[0], n.pos));
                if (length(sub(n.route[0], n.pos)) > 5.0f) n.pos = add(n.pos, scale(n.forward, n.speed * dt));
            } else {
                if (distance(n.pos, n.route[n.waypoint]) < 140.0f) {
                    if (n.waypoint + 1 >= n.routeLen && n.behavior == "trade") {
                        // Trade convoy finished its leg: dock/despawn at destination, repop later.
                        n.alive = false;
                        n.respawnTimer = n.respawnDelay > 0.0f ? n.respawnDelay : kNpcRespawnSeconds;
                        pushEvent(world, "npc trade arrival " + n.name);
                        continue;
                    }
                    n.waypoint = (n.waypoint + 1) % n.routeLen;
                }
                Vec3 desired = normalize(sub(n.route[n.waypoint], n.pos));
                float playerDist = distance(n.pos, playerPos);
                if (n.hostile && playerDist > 1.0f && playerDist <= 800.0f) {
                    // Player entered engagement range: turn to fight instead of continuing the patrol leg.
                    desired = playerDist < 150.0f
                                  ? normalize(sub(n.pos, playerPos))
                                  : normalize(sub(playerPos, n.pos));
                }
                // Obstacle avoidance: push away from station/planet radii.
                for (const Obstacle& o : world.obstacles) {
                    Vec3 rel = sub(n.pos, o.center);
                    float d = length(rel);
                    float clearance = o.radius + kNpcObstacleClearance;
                    if (d < clearance && d > 1e-3f) {
                        float strength = (clearance - d) / clearance * 2.5f;
                        desired = add(desired, scale(scale(rel, 1.0f / d), strength));
                    }
                }
                Vec3 blended = normalize(add(n.forward, scale(normalize(desired), kNpcTurnRate * dt)));
                n.forward = normalize(blended);
                n.pos = add(n.pos, scale(n.forward, n.speed * dt));
                for (const Obstacle& o : world.obstacles) {
                    Vec3 rel = sub(n.pos, o.center);
                    float d = length(rel);
                    float minD = o.radius + 40.0f;
                    if (d < minD && d > 1e-3f) {
                        n.pos = add(o.center, scale(rel, minD / d));
                    }
                }
            }
        }

        // Weapons: fire when the player is in range and roughly ahead.
        n.fireCooldown -= dt;
        const WeaponSpec& weapon = catalog.npcTypes[n.typeIndex].weapon;
        const float range = weapon.muzzleVelocity * weapon.lifetime;
        Vec3 toPlayer = sub(playerPos, n.pos);
        float dist = length(toPlayer);
        if (n.hostile && dist > 1.0f && dist <= range) {
            Vec3 dir = scale(toPlayer, 1.0f / dist);
            if (dot(n.forward, dir) > 0.35f && n.fireCooldown <= 0.0f) {
                Projectile* p = freeProjectile(world);
                if (p) {
                    *p = Projectile{};
                    p->active = true;
                    p->fromPlayer = false;
                    p->owner = i;
                    p->pos = add(n.pos, scale(n.forward, 22.0f));
                    p->vel = scale(normalize(sub(playerPos, p->pos)), weapon.muzzleVelocity);
                    p->life = weapon.lifetime;
                    p->damage = weapon.damage;
                    for (int c = 0; c < 3; ++c) p->color[c] = weapon.color[c];
                    ++world.npcShots;
                    n.fireCooldown = weapon.refireDelay * kNpcRefireScale;
                    pushEvent(world, "npc fire " + n.name);
                }
            }
        }
    }

    // Projectiles: swept point-vs-sphere collision against ships/player.
    for (int pi = 0; pi < kMaxProjectiles; ++pi) {
        Projectile& p = world.projectiles[pi];
        if (!p.active) continue;
        Vec3 prev = p.pos;
        p.pos = add(p.pos, scale(p.vel, dt));
        p.life -= dt;
        if (p.life <= 0.0f) {
            p.active = false;
            continue;
        }
        if (p.fromPlayer) {
            for (int ni = 0; ni < kMaxNpcs; ++ni) {
                Npc& n = world.npcs[ni];
                if (!n.active || !n.alive) continue;
                if (distPointSegmentSq(n.pos, prev, p.pos) <= kNpcHitRadius * kNpcHitRadius) {
                    applyDamage(n.shield, n.hull, p.damage);
                    if (n.shield > 0.0f || n.hull > 0.0f) n.shieldRegenDelay = 3.0f;
                    ++world.playerHits;
                    p.active = false;
                    char buf[160];
                    std::snprintf(buf, sizeof(buf), "hit %s hull=%.0f shield=%.0f",
                                  n.name.c_str(), n.hull, n.shield);
                    pushEvent(world, buf);
                    if (n.hull <= 0.0f) {
                        n.alive = false;
                        n.hull = 0.0f;
                        n.shield = 0.0f;
                        n.respawnTimer = n.respawnDelay > 0.0f ? n.respawnDelay : kNpcRespawnSeconds;
                        spawnExplosion(world, n.pos);
                        ++world.npcKills;
                        pushEvent(world, "explode " + n.name);
                        pushEvent(world, "kill " + n.name);
                    }
                    break;
                }
            }
        } else {
            if (distPointSegmentSq(playerPos, prev, p.pos) <= kPlayerHitRadius * kPlayerHitRadius) {
                applyDamage(world.playerShield, world.playerHull, p.damage);
                world.playerShieldRegenDelay = 3.0f;
                ++world.npcHits;
                p.active = false;
                char buf[160];
                std::snprintf(buf, sizeof(buf), "player hit hull=%.0f shield=%.0f",
                              world.playerHull, world.playerShield);
                pushEvent(world, buf);
                if (world.playerHull <= 0.0f) {
                    world.playerHull = 0.0f;
                    world.playerShield = 0.0f;
                    ++world.playerDeaths;
                    world.playerDead = true;
                    world.playerRespawnPending = true;
                    if (p.owner >= 0 && p.owner < kMaxNpcs) {
                        const Npc& killer = world.npcs[p.owner];
                        world.playerDeathKiller = killer.name.empty() ? "Unknown" : killer.name;
                        world.playerDeathFaction =
                            killer.faction.empty() ? "Unknown" : killer.faction;
                    } else {
                        world.playerDeathKiller = "Unknown";
                        world.playerDeathFaction = "Unknown";
                    }
                    spawnExplosion(world, playerPos);
                    char deathBuf[220];
                    std::snprintf(deathBuf, sizeof(deathBuf), "player destroyed by %s (%s)",
                                  world.playerDeathKiller.c_str(),
                                  world.playerDeathFaction.c_str());
                    pushEvent(world, deathBuf);
                }
            }
        }
    }
}

void revivePlayer(World& world) {
    world.playerHull = world.playerMaxHull;
    world.playerShield = world.playerMaxShield;
    world.playerShieldRegenDelay = 0.0f;
    world.playerFireCooldown = 0.0f;
    world.playerDead = false;
    world.playerRespawnPending = false;
    for (int i = 0; i < kMaxProjectiles; ++i) world.projectiles[i].active = false;
}

int aliveNpcCount(const World& world) {
    int count = 0;
    for (int i = 0; i < kMaxNpcs; ++i) {
        if (world.npcs[i].active && world.npcs[i].alive) ++count;
    }
    return count;
}

static std::string hudBar(float value, float maxValue) {
    const int cells = 10;
    int fill = maxValue > 0.0f ? static_cast<int>((value / maxValue) * cells + 0.5f) : 0;
    if (fill < 0) fill = 0;
    if (fill > cells) fill = cells;
    std::string bar(static_cast<size_t>(cells), '-');
    for (int i = 0; i < fill; ++i) bar[static_cast<size_t>(i)] = '#';
    return bar;
}

std::string hudLine(const World& world) {
    char buf[320];
    const Npc& n0 = world.npcs[0];
    const Npc& n1 = world.npcs[1];
    const Npc& n2 = world.npcs[2];
    const std::string hullBar = hudBar(world.playerHull, world.playerMaxHull);
    const std::string shieldBar = hudBar(world.playerShield, world.playerMaxShield);
    std::snprintf(buf, sizeof(buf),
                  "HULL [%s] %.0f/%.0f  SHIELD [%s] %.0f/%.0f | NPCs %d/%d | kills %d shots P%d N%d | hits P%d N%d",
                  hullBar.c_str(), world.playerHull, world.playerMaxHull,
                  shieldBar.c_str(), world.playerShield, world.playerMaxShield,
                  aliveNpcCount(world), kMaxNpcs, world.npcKills, world.playerShots,
                  world.npcShots, world.playerHits, world.npcHits);
    std::string line(buf);
    char detail[256];
    std::snprintf(detail, sizeof(detail), "\nAlpha %s H%.0f S%.0f | Bravo %s H%.0f S%.0f | Elite %s H%.0f S%.0f",
                  n0.alive ? "up" : "down", n0.hull, n0.shield,
                  n1.alive ? "up" : "down", n1.hull, n1.shield,
                  n2.alive ? "up" : "down", n2.hull, n2.shield);
    line += detail;
    return line;
}

}  // namespace fldata::npc
