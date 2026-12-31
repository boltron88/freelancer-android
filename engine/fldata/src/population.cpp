#include "fldata/population.h"

#include "fldata/ini.h"
#include "fldata/vfs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <set>
#include <utility>

namespace fldata::population {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::vector<std::string> splitCsv(const std::string& s) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= s.size()) {
        size_t comma = s.find(',', start);
        if (comma == std::string::npos) comma = s.size();
        out.push_back(trim(s.substr(start, comma - start)));
        start = comma + 1;
    }
    return out;
}

float toFloat(const std::string& s, float fallback = 0.0f) {
    char* end = nullptr;
    std::string t = trim(s);
    if (t.empty()) return fallback;
    float v = std::strtof(t.c_str(), &end);
    return end == t.c_str() ? fallback : v;
}

int toInt(const std::string& s, int fallback = 0) {
    char* end = nullptr;
    std::string t = trim(s);
    if (t.empty()) return fallback;
    long v = std::strtol(t.c_str(), &end, 10);
    return end == t.c_str() ? fallback : static_cast<int>(v);
}

bool readIni(Vfs& vfs, const std::string& path, IniDocument& doc) {
    std::string text;
    if (!vfs.readFile(path, text, nullptr)) return false;
    doc = IniDocument::parse(text);
    return true;
}

void parseShipClasses(IniDocument& doc, SystemPopulation& out) {
    for (const IniSection& sec : doc.sections()) {
        if (lower(sec.name) != "shipclass") continue;
        ShipClassDef def;
        for (const IniEntry& e : sec.entries) {
            std::string key = lower(e.key);
            if (key == "nickname") def.nickname = trim(e.value);
            else if (key == "member") def.members.push_back(lower(trim(e.value)));
        }
        if (!def.nickname.empty()) out.shipClasses[lower(def.nickname)] = std::move(def);
    }
}

void parseNpcShips(IniDocument& doc, SystemPopulation& out) {
    for (const IniSection& sec : doc.sections()) {
        if (lower(sec.name) != "npcshiparch") continue;
        NpcShipDef def;
        for (const IniEntry& e : sec.entries) {
            std::string key = lower(e.key);
            if (key == "nickname") def.nickname = trim(e.value);
            else if (key == "ship_archetype") def.shipArchetype = trim(e.value);
            else if (key == "loadout") def.loadout = trim(e.value);
            else if (key == "npc_class") {
                auto tokens = splitCsv(e.value);
                for (size_t i = 0; i < tokens.size(); ++i) {
                    std::string tag = lower(tokens[i]);
                    if (i == 0) def.unlawful = (tag == "unlawful");
                    if (!tag.empty()) def.classTags.push_back(tag);
                }
            }
        }
        if (!def.nickname.empty()) out.npcShips[lower(def.nickname)] = std::move(def);
    }
}

void parseFactionProps(IniDocument& doc, SystemPopulation& out) {
    for (const IniSection& sec : doc.sections()) {
        if (lower(sec.name) != "factionprops") continue;
        FactionDef def;
        for (const IniEntry& e : sec.entries) {
            std::string key = lower(e.key);
            if (key == "affiliation") def.affiliation = trim(e.value);
            else if (key == "legality") def.legality = trim(e.value);
            else if (key == "npc_ship") {
                std::string ship = trim(e.value);
                if (!ship.empty()) def.npcShips.push_back(ship);
            }
        }
        if (!def.affiliation.empty()) out.factions[lower(def.affiliation)] = std::move(def);
    }
}

void parseFormations(IniDocument& doc, SystemPopulation& out) {
    for (const IniSection& sec : doc.sections()) {
        if (lower(sec.name) != "formation") continue;
        std::string nick;
        std::vector<npc::Vec3> offsets;
        for (const IniEntry& e : sec.entries) {
            std::string key = lower(e.key);
            if (key == "nickname") nick = trim(e.value);
            else if (key == "pos") {
                auto t = splitCsv(e.value);
                if (t.size() >= 3) offsets.push_back({toFloat(t[0]), toFloat(t[1]), toFloat(t[2])});
            }
        }
        if (!nick.empty() && !offsets.empty()) out.formationOffsets[lower(nick)] = std::move(offsets);
    }
}

void parseEncounterFile(IniDocument& doc, const std::string& nickname, Encounter& enc) {
    enc.nickname = nickname;
    for (const IniSection& sec : doc.sections()) {
        std::string name = lower(sec.name);
        if (name == "encounterformation") {
            Formation f;
            for (const IniEntry& e : sec.entries) {
                std::string key = lower(e.key);
                if (key == "behavior") f.behavior = lower(trim(e.value));
                else if (key == "pilot_job") f.pilotJob = trim(e.value);
                else if (key == "formation_by_class") f.formationByClass = trim(e.value);
                else if (key == "arrival") f.arrival = trim(e.value);
                else if (key == "zone_creation_distance") f.zoneCreationDistance = toFloat(e.value);
                else if (key == "ship_by_class") {
                    auto t = splitCsv(e.value);
                    if (t.size() >= 3) {
                        ShipGroup g;
                        g.minCount = toInt(t[0]);
                        g.maxCount = toInt(t[1]);
                        g.shipClass = trim(t[2]);
                        g.pilotJob = f.pilotJob;
                        if (!g.shipClass.empty()) f.groups.push_back(std::move(g));
                    }
                } else if (key == "ship_by_npc_arch") {
                    auto t = splitCsv(e.value);
                    if (t.size() >= 3) {
                        NpcArchGroup g;
                        g.minCount = toInt(t[0]);
                        g.maxCount = toInt(t[1]);
                        g.archetype = trim(t[2]);
                        if (!g.archetype.empty()) f.archGroups.push_back(std::move(g));
                    }
                }
            }
            if (!f.groups.empty() || !f.archGroups.empty()) enc.formations.push_back(std::move(f));
        } else if (name == "creation") {
            for (const IniEntry& e : sec.entries) {
                if (lower(e.key) != "permutation") continue;
                auto t = splitCsv(e.value);
                if (t.size() >= 2) {
                    enc.permutations.emplace_back(toInt(t[0]), std::max(0.0f, toFloat(t[1], 1.0f)));
                }
            }
        }
    }
}

std::string resolveEncounterPath(const std::string& filename) {
    std::string p = trim(filename);
    for (char& c : p) if (c == '\\') c = '/';
    if (p.empty()) return p;
    if (lower(p).rfind("data/", 0) != 0) p = "DATA/" + p;
    return p;
}

std::string formationTemplateName(const std::string& raw) {
    std::string f = lower(trim(raw));
    if (f == "fighters") return "fighter_basic";
    if (f == "freighters") return "freighter_basic";
    if (f == "transports") return "transport_liberty";
    if (f == "gunboats") return "gunboat_wall";
    if (f == "freighters2") return "freighter2_basic";
    if (f == "transports2") return "transport2_liberty";
    return f;
}

}  // namespace

uint32_t Rng::next() {
    uint32_t x = state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x ? x : 1;
    return state;
}

float Rng::next01() {
    return static_cast<float>(next() & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

int weightedIndex(const std::vector<float>& weights, uint32_t random) {
    double total = 0.0;
    for (float w : weights) if (w > 0.0f && std::isfinite(w)) total += w;
    if (total <= 0.0) return -1;
    double pick = (static_cast<double>(random) / static_cast<double>(std::numeric_limits<uint32_t>::max())) * total;
    double acc = 0.0;
    for (size_t i = 0; i < weights.size(); ++i) {
        float w = weights[i];
        if (!(w > 0.0f) || !std::isfinite(w)) continue;
        acc += w;
        if (pick < acc) return static_cast<int>(i);
    }
    for (size_t i = weights.size(); i > 0; --i) {
        if (weights[i - 1] > 0.0f && std::isfinite(weights[i - 1])) return static_cast<int>(i - 1);
    }
    return -1;
}

bool loadSystemPopulation(Vfs& vfs, const std::string& systemNick,
                          SystemPopulation& out, std::string* error) {
    out = SystemPopulation{};
    out.systemNick = systemNick;
    std::string systemPath = "DATA/UNIVERSE/SYSTEMS/" + systemNick + "/" + systemNick + ".ini";
    IniDocument systemDoc;
    if (!readIni(vfs, systemPath, systemDoc)) {
        if (error) *error = "missing system ini " + systemPath;
        return false;
    }

    IniDocument doc;
    if (readIni(vfs, "DATA/MISSIONS/shipclasses.ini", doc)) parseShipClasses(doc, out);
    if (readIni(vfs, "DATA/MISSIONS/npcships.ini", doc)) parseNpcShips(doc, out);
    if (readIni(vfs, "DATA/MISSIONS/faction_prop.ini", doc)) parseFactionProps(doc, out);
    if (readIni(vfs, "DATA/MISSIONS/formations.ini", doc)) {
        parseFormations(doc, out);
        out.stats.formationTemplates = static_cast<int>(out.formationOffsets.size());
    }
    std::set<std::string> shipArchetypes;
    if (readIni(vfs, "DATA/SHIPS/shiparch.ini", doc)) {
        for (const IniSection& sec : doc.sections()) {
            if (lower(sec.name) != "ship") continue;
            for (const IniEntry& e : sec.entries) {
                if (lower(e.key) == "nickname") {
                    std::string nick = lower(trim(e.value));
                    if (!nick.empty()) shipArchetypes.insert(nick);
                }
            }
        }
    }
    out.stats.shipArchetypes = static_cast<int>(shipArchetypes.size());
    auto note = [&out](const char* kind, const std::string& detail) {
        out.stats.unresolvedRefs.push_back(std::string(kind) + ":" + detail);
    };

    std::map<std::string, std::string> encounterFiles;
    std::map<std::string, std::string> encounterNick;
    for (const IniSection& sec : systemDoc.sections()) {
        std::string secName = lower(sec.name);
        if (secName == "encounterparameters") {
            std::string nick, file;
            for (const IniEntry& e : sec.entries) {
                std::string key = lower(e.key);
                if (key == "nickname") nick = trim(e.value);
                else if (key == "filename") file = trim(e.value);
            }
            if (!nick.empty() && !file.empty()) {
                encounterFiles[lower(nick)] = file;
                encounterNick[lower(nick)] = nick;
                ++out.stats.encountersDeclared;
            }
        } else if (secName == "zone") {
            Zone z;
            ZoneEncounter* lastEncounter = nullptr;
            for (const IniEntry& e : sec.entries) {
                std::string key = lower(e.key);
                if (key == "nickname") z.nickname = trim(e.value);
                else if (key == "pos") {
                    auto t = splitCsv(e.value);
                    if (t.size() >= 3) z.pos = {toFloat(t[0]), toFloat(t[1]), toFloat(t[2])};
                } else if (key == "shape") z.shape = trim(e.value);
                else if (key == "size") {
                    auto t = splitCsv(e.value);
                    float r = 0.0f;
                    for (const auto& s : t) r = std::max(r, std::fabs(toFloat(s)));
                    z.radius = std::max(r, 1.0f);
                } else if (key == "density") z.density = toFloat(e.value);
                else if (key == "repop_time") z.repopTime = toFloat(e.value);
                else if (key == "relief_time") z.reliefTime = toFloat(e.value);
                else if (key == "max_battle_size") z.maxBattleSize = toInt(e.value);
                else if (key == "density_restriction") z.densityRestriction = trim(e.value);
                else if (key == "pop_type") z.popType = trim(e.value);
                else if (key == "path_label") z.pathLabel = trim(e.value);
                else if (key == "usage") z.usage = trim(e.value);
                else if (key == "faction_weight") {
                    auto t = splitCsv(e.value);
                    if (t.size() >= 2 && !t[0].empty()) {
                        z.factions.push_back({t[0], std::max(0.0f, toFloat(t[1], 1.0f))});
                    }
                } else if (key == "encounter") {
                    auto t = splitCsv(e.value);
                    if (t.size() >= 2 && !t[0].empty()) {
                        ZoneEncounter ze;
                        ze.encounter = t[0];
                        ze.count = toInt(t[1], 1);
                        ze.weight = t.size() >= 3 ? toFloat(t[2], 1.0f) : 1.0f;
                        z.encounters.push_back(ze);
                        lastEncounter = &z.encounters.back();
                    }
                } else if (key == "faction") {
                    auto t = splitCsv(e.value);
                    if (lastEncounter && t.size() >= 2 && !t[0].empty()) {
                        lastEncounter->factions.push_back({t[0], std::max(0.0f, toFloat(t[1], 1.0f))});
                    }
                }
            }
            if (!z.nickname.empty()) {
                out.zones.push_back(std::move(z));
            }
        }
    }
    out.stats.zones = static_cast<int>(out.zones.size());
    for (const Zone& z : out.zones) {
        if (z.density > 0.0f && !z.encounters.empty()) ++out.stats.populatedZones;
    }

    for (const auto& kv : encounterFiles) {
        std::string encNick = encounterNick[kv.first];
        std::string path = resolveEncounterPath(kv.second);
        IniDocument encDoc;
        if (!readIni(vfs, path, encDoc)) {
            ++out.stats.unresolvedEncounters;
            note("encounter_file", encNick + "->" + path);
            continue;
        }
        Encounter enc;
        parseEncounterFile(encDoc, encNick, enc);
        if (enc.formations.empty()) {
            ++out.stats.unresolvedEncounters;
            note("encounter_formations", encNick + "->" + path);
            continue;
        }
        out.stats.encountersLoaded++;
        out.stats.formations += static_cast<int>(enc.formations.size());
        out.encounters[kv.first] = std::move(enc);
    }

    // Validate references and list every unresolved one instead of dropping silently.
    for (const Zone& z : out.zones) {
        for (const auto& fe : z.factions) {
            if (out.factions.find(lower(fe.faction)) == out.factions.end()) {
                ++out.stats.unresolvedFactions;
                note("zone_faction", z.nickname + ":" + fe.faction);
            }
        }
        for (const auto& ze : z.encounters) {
            if (out.encounters.find(lower(ze.encounter)) == out.encounters.end()) {
                ++out.stats.unresolvedEncounters;
                note("zone_encounter", z.nickname + ":" + ze.encounter);
            }
        }
    }
    for (const auto& kv : out.encounters) {
        for (const Formation& f : kv.second.formations) {
            if (!f.formationByClass.empty()) {
                for (const auto& tok : splitCsv(f.formationByClass)) {
                    std::string name = formationTemplateName(tok);
                    if (!name.empty() && out.formationOffsets.count(name) == 0) {
                        ++out.stats.unresolvedFormations;
                        note("formation_by_class", kv.first + ":" + trim(tok));
                    }
                }
            }
            for (const ShipGroup& g : f.groups) {
                if (out.shipClasses.find(lower(g.shipClass)) == out.shipClasses.end()) {
                    ++out.stats.unresolvedShipClasses;
                    note("ship_class", kv.first + ":" + g.shipClass);
                }
            }
            for (const NpcArchGroup& g : f.archGroups) {
                std::string arch = lower(g.archetype);
                if (shipArchetypes.count(arch) == 0 && out.npcShips.count(arch) == 0) {
                    ++out.stats.unresolvedArchetypes;
                    note("npc_arch", kv.first + ":" + g.archetype);
                }
            }
        }
    }
    for (const auto& kv : out.npcShips) {
        ++out.stats.npcShipRefs;
        if (shipArchetypes.find(lower(kv.second.shipArchetype)) == shipArchetypes.end()) {
            ++out.stats.unresolvedArchetypes;
            note("npc_ship_archetype", kv.first + ":" + kv.second.shipArchetype);
        }
    }
    for (const auto& kv : out.factions) {
        for (const auto& ship : kv.second.npcShips) {
            if (out.npcShips.find(lower(ship)) == out.npcShips.end()) {
                ++out.stats.unresolvedNpcShips;
                note("faction_npc_ship", kv.first + ":" + ship);
            }
            }
    }
    return true;
}

float respawnDelayForZone(const Zone& zone) {
    return zone.repopTime > 0.0f ? zone.repopTime : npc::kNpcRespawnSeconds;
}

int zoneTargetCount(const Zone& zone) {
    if (!(zone.density > 0.0f) || zone.encounters.empty()) return 0;
    int target = static_cast<int>(std::lround(zone.density));
    if (target < 1) target = 1;
    if (zone.maxBattleSize > 0) target = std::min(target, zone.maxBattleSize);
    return std::min(target, npc::kMaxNpcs);
}

int systemSpawnCap() { return npc::kMaxNpcs; }

namespace {

const NpcShipDef* pickShipForClass(const SystemPopulation& sys, const FactionDef& fac,
                                    const ShipClassDef* sc, Rng& rng) {
    std::vector<const NpcShipDef*> candidates;
    for (const std::string& shipNick : fac.npcShips) {
        auto ns = sys.npcShips.find(lower(shipNick));
        if (ns == sys.npcShips.end()) continue;
        bool match = !sc || sc->members.empty();
        if (sc) {
            for (const std::string& tag : ns->second.classTags) {
                if (std::find(sc->members.begin(), sc->members.end(), tag) != sc->members.end()) {
                    match = true;
                    break;
                }
            }
        }
        if (match) candidates.push_back(&ns->second);
    }
    if (candidates.empty()) {
        for (const std::string& shipNick : fac.npcShips) {
            auto ns = sys.npcShips.find(lower(shipNick));
            if (ns != sys.npcShips.end()) candidates.push_back(&ns->second);
        }
    }
    if (candidates.empty()) {
        for (const auto& kv : sys.npcShips) candidates.push_back(&kv.second);
    }
    if (candidates.empty()) return nullptr;
    return candidates[static_cast<size_t>(rng.next() % candidates.size())];
}

}  // namespace

bool rollEncounterSpawn(const SystemPopulation& sys, const Zone& zone,
                        const npc::Catalog& catalog, Rng& rng,
                        std::vector<SpawnSpec>& out) {
    out.clear();
    if (zone.encounters.empty()) return false;
    std::vector<float> weights;
    for (const auto& ze : zone.encounters) {
        bool usable = ze.weight > 0.0f && sys.encounters.count(lower(ze.encounter)) > 0;
        weights.push_back(usable ? ze.weight : 0.0f);
    }
    int ei = weightedIndex(weights, rng.next());
    if (ei < 0) return false;
    const ZoneEncounter& ze = zone.encounters[static_cast<size_t>(ei)];
    auto encIt = sys.encounters.find(lower(ze.encounter));
    if (encIt == sys.encounters.end()) return false;
    const Encounter& enc = encIt->second;

    int formationIdx = 0;
    if (!enc.permutations.empty()) {
        std::vector<float> pw;
        std::vector<int> permIdx;
        for (const auto& p : enc.permutations) {
            if (p.first >= 0 && p.first < static_cast<int>(enc.formations.size()) && p.second > 0.0f) {
                permIdx.push_back(p.first);
                pw.push_back(p.second);
            }
        }
        int pi = weightedIndex(pw, rng.next());
        if (pi < 0) return false;
        formationIdx = permIdx[static_cast<size_t>(pi)];
    } else {
        if (enc.formations.empty()) return false;
        formationIdx = static_cast<int>(rng.next() % enc.formations.size());
    }
    const Formation& formation = enc.formations[static_cast<size_t>(formationIdx)];
    if (formation.groups.empty() && formation.archGroups.empty()) return false;

    const std::vector<ZoneFaction>* factions = &zone.factions;
    if (!ze.factions.empty()) factions = &ze.factions;
    if (factions->empty()) return false;
    std::vector<float> fw;
    for (const auto& f : *factions) {
        bool known = sys.factions.count(lower(f.faction)) > 0;
        fw.push_back(known && f.weight > 0.0f ? f.weight : 0.0f);
    }
    int fi = weightedIndex(fw, rng.next());
    if (fi < 0) return false;
    const ZoneFaction& zf = (*factions)[static_cast<size_t>(fi)];
    auto facIt = sys.factions.find(lower(zf.faction));
    if (facIt == sys.factions.end()) return false;
    const FactionDef& fac = facIt->second;

    const std::string beh = lower(formation.behavior);
    std::string behavior = "wander";
    if (!beh.empty() && beh.find("trade") != std::string::npos) behavior = "trade";
    else if (beh.find("patrol") != std::string::npos) behavior = "patrol_path";
    std::string formName = formationTemplateName(formation.formationByClass);
    int formationSlot = 0;

    for (const ShipGroup& group : formation.groups) {
        auto scIt = sys.shipClasses.find(lower(group.shipClass));
        const ShipClassDef* sc = scIt == sys.shipClasses.end() ? nullptr : &scIt->second;
        const NpcShipDef* ship = pickShipForClass(sys, fac, sc, rng);
        if (!ship) continue;
        int lo = std::max(0, group.minCount);
        int hi = std::max(lo, group.maxCount);
        int count = lo + static_cast<int>(rng.next() % static_cast<uint32_t>(hi - lo + 1));
        if (count <= 0) continue;
        SpawnSpec spec;
        spec.encounter = enc.nickname;
        spec.faction = fac.affiliation;
        spec.npcShip = ship->nickname;
        spec.shipArchetype = ship->shipArchetype;
        spec.behavior = behavior;
        spec.pilotJob = group.pilotJob.empty() ? formation.pilotJob : group.pilotJob;
        spec.zone = zone.nickname;
        spec.formationName = formName;
        spec.zoneIndex = -1;
        spec.typeIndex = 0;
        const std::string arch = lower(ship->shipArchetype);
        bool matchedArch = false;
        for (int t = 0; t < 4; ++t) {
            if (!catalog.npcTypes[t].nickname.empty() &&
                arch == lower(catalog.npcTypes[t].nickname)) {
                spec.typeIndex = t;
                matchedArch = true;
                break;
            }
        }
        if (!matchedArch) {
            auto has = [&](const char* tag) {
                if (sc) for (const std::string& m : sc->members)
                    if (lower(m).find(tag) != std::string::npos) return true;
                return lower(group.shipClass).find(tag) != std::string::npos;
            };
            if (has("transport")) spec.typeIndex = 3;
            else if (has("freighter") || has("gunship") || has("cruiser") || has("battleship")) spec.typeIndex = 2;
            else if (arch.find("elite") != std::string::npos) spec.typeIndex = 1;
        }
        spec.repopDelay = respawnDelayForZone(zone);
        spec.zoneCreationDistance = std::max(0.0f, formation.zoneCreationDistance);
        for (int c = 0; c < count; ++c) {
            spec.formationSlot = formationSlot++;
            out.push_back(spec);
        }
    }
    for (const NpcArchGroup& ag : formation.archGroups) {
        int lo = std::max(0, ag.minCount);
        int hi = std::max(lo, ag.maxCount);
        int count = lo + static_cast<int>(rng.next() % static_cast<uint32_t>(hi - lo + 1));
        if (count <= 0) continue;
        SpawnSpec spec;
        spec.encounter = enc.nickname;
        spec.faction = fac.affiliation;
        spec.shipArchetype = ag.archetype;
        spec.behavior = behavior;
        spec.pilotJob = formation.pilotJob;
        spec.zone = zone.nickname;
        spec.formationName = formName;
        spec.typeIndex = 0;
        const std::string arch = lower(ag.archetype);
        for (int t = 0; t < 4; ++t) {
            if (!catalog.npcTypes[t].nickname.empty() &&
                arch == lower(catalog.npcTypes[t].nickname)) {
                spec.typeIndex = t;
                break;
            }
        }
        spec.repopDelay = respawnDelayForZone(zone);
        spec.zoneCreationDistance = std::max(0.0f, formation.zoneCreationDistance);
        for (int c = 0; c < count; ++c) {
            spec.formationSlot = formationSlot++;
            out.push_back(spec);
        }
    }
    return !out.empty();
}

bool pickSpawn(const SystemPopulation& sys, const Zone& zone, const npc::Catalog& catalog,
               Rng& rng, SpawnSpec& out) {
    std::vector<SpawnSpec> group;
    if (!rollEncounterSpawn(sys, zone, catalog, rng, group)) return false;
    out = group.front();
    return true;
}

namespace {

npc::Vec3 avoidObstacles(const npc::World& world, npc::Vec3 p) {
    for (const npc::Obstacle& o : world.obstacles) {
        npc::Vec3 rel = npc::sub(p, o.center);
        float d = npc::length(rel);
        float minD = o.radius + 180.0f;
        if (d < minD) {
            if (d < 1e-3f) rel = {1.0f, 0.0f, 0.0f};
            p = npc::add(o.center, npc::scale(npc::normalize(rel), minD));
        }
    }
    return p;
}

std::string pathGroupName(const std::string& label) {
    auto comma = label.find(',');
    return lower(trim(comma == std::string::npos ? label : label.substr(0, comma)));
}

int pathGroupIndex(const std::string& label) {
    auto comma = label.find(',');
    if (comma == std::string::npos) return 0;
    return toInt(label.substr(comma + 1));
}

}  // namespace

void Spawner::reset(const SystemPopulation* population, npc::World& world,
                    const npc::Catalog& catalog, uint32_t seed,
                    const std::vector<npc::Vec3>& hubs, const npc::Vec3& playerPos) {
    sys = population;
    rng = Rng(seed);
    tradeHubs = hubs;
    spawnedTotal = 0;
    despawnedTotal = 0;
    lastEncounter.clear();
    lastFaction.clear();
    lastShip.clear();
    lastZone.clear();
    for (npc::Npc& n : world.npcs) n = npc::Npc{};
    if (!sys) return;
    step(world, catalog, playerPos);
}

int Spawner::activePopulation(const npc::World& world) const {
    int count = 0;
    for (const npc::Npc& n : world.npcs) {
        if (n.active && n.zoneIndex >= 0) ++count;
    }
    return count;
}

void Spawner::step(npc::World& world, const npc::Catalog& catalog, const npc::Vec3& playerPos) {
    if (!sys) return;

    // Despawn traffic that drifted far from the player.
    for (npc::Npc& n : world.npcs) {
        if (!n.active || n.zoneIndex < 0) continue;
        if (npc::distance(n.pos, playerPos) > kDespawnDistance) {
            n = npc::Npc{};
            ++despawnedTotal;
        }
    }

    const int cap = systemSpawnCap();
    // Count every occupied slot (campaign ships use zoneIndex -2), otherwise the
    // spawner spins forever when only mission NPCs remain and no slot is free.
    int activeTotal = 0;
    for (const npc::Npc& n : world.npcs) {
        if (n.active) ++activeTotal;
    }
    if (activeTotal >= cap) return;

    struct ActiveZone { int index; float distance; };
    std::vector<ActiveZone> activeZones;
    activeZones.reserve(sys->zones.size());
    for (size_t i = 0; i < sys->zones.size(); ++i) {
        const Zone& z = sys->zones[i];
        if (zoneTargetCount(z) <= 0) continue;
        float d = npc::distance(z.pos, playerPos);
        float activation = z.radius + kZoneActivateMargin;
        if (d <= activation) activeZones.push_back({static_cast<int>(i), d});
    }
    std::sort(activeZones.begin(), activeZones.end(),
              [](const ActiveZone& a, const ActiveZone& b) { return a.distance < b.distance; });

    for (const ActiveZone& az : activeZones) {
        if (activeTotal >= cap) break;
        const Zone& zone = sys->zones[static_cast<size_t>(az.index)];
        int target = zoneTargetCount(zone);
        int count = 0;
        for (const npc::Npc& n : world.npcs) {
            if (n.active && n.zoneIndex == az.index) ++count;
        }
        while (count < target && activeTotal < cap) {
            const int beforeCount = count;
            std::vector<SpawnSpec> group;
            if (!rollEncounterSpawn(*sys, zone, catalog, rng, group)) break;
            for (const SpawnSpec& rolled : group) {
                if (count >= target || activeTotal >= cap) break;
                SpawnSpec spec = rolled;
            int slot = -1;
            for (int i = 0; i < npc::kMaxNpcs; ++i) {
                if (!world.npcs[i].active) { slot = i; break; }
            }
            if (slot < 0) break;
            spec.zoneIndex = az.index;

            npc::Npc& n = world.npcs[static_cast<size_t>(slot)];
            n = npc::Npc{};
            n.active = true;
            n.alive = true;
            n.typeIndex = std::clamp(spec.typeIndex, 0, 3);
            while (n.typeIndex > 0 && catalog.npcTypes[n.typeIndex].nickname.empty()) --n.typeIndex;
            const npc::ShipSpec& shipSpec = catalog.npcTypes[static_cast<size_t>(n.typeIndex)];
            n.name = spec.faction + " " + spec.encounter + " " + spec.shipArchetype +
                     " #" + std::to_string(slot + 1);
            n.faction = spec.faction;
            n.encounter = spec.encounter;
            n.shipArchetype = spec.shipArchetype;
            n.behavior = spec.behavior;
            n.zoneNickname = zone.nickname;
            n.zoneIndex = az.index;
            n.maxHull = shipSpec.hitPts;
            n.hull = n.maxHull;
            n.maxShield = shipSpec.shield.maxCapacity;
            n.shield = n.maxShield;
            n.shieldRegenDelay = 0.0f;
            n.fireCooldown = 1.0f + rng.next01();
            n.speed = npc::kNpcSpeed;
            n.respawnDelay = spec.repopDelay > 0.0f ? spec.repopDelay : npc::kNpcRespawnSeconds;

            // Route depends on encounter behaviour.
            float radius = std::max(zone.radius, 400.0f);
            auto orbitPoint = [&](float angle, float r) {
                return npc::Vec3{zone.pos.x + std::cos(angle) * r,
                                 zone.pos.y + (rng.next01() - 0.5f) * std::min(r * 0.25f, 600.0f),
                                 zone.pos.z + std::sin(angle) * r};
            };
            std::vector<npc::Vec3> route;
            if (spec.behavior == "patrol_path" && !zone.pathLabel.empty()) {
                std::string group = pathGroupName(zone.pathLabel);
                std::vector<std::pair<int, npc::Vec3>> pts;
                for (const Zone& z : sys->zones) {
                    if (!z.pathLabel.empty() && pathGroupName(z.pathLabel) == group) {
                        pts.emplace_back(pathGroupIndex(z.pathLabel), z.pos);
                    }
                }
                std::sort(pts.begin(), pts.end(),
                          [](const auto& a, const auto& b) { return a.first < b.first; });
                for (const auto& p : pts) route.push_back(p.second);
            }
            if (route.size() < 2 && spec.behavior == "trade" && tradeHubs.size() >= 2) {
                std::vector<std::pair<float, size_t>> hubs;
                for (size_t h = 0; h < tradeHubs.size(); ++h)
                    hubs.emplace_back(npc::distance(zone.pos, tradeHubs[h]), h);
                std::sort(hubs.begin(), hubs.end());
                size_t a = hubs[0].second;
                size_t b = (rng.next() & 1u) ? hubs[1].second : hubs[hubs.size() - 1].second;
                if (a == b) b = (b + 1) % tradeHubs.size();
                route.push_back(avoidObstacles(world, tradeHubs[a]));
                route.push_back(avoidObstacles(world, tradeHubs[b]));
            }
            if (route.size() < 2) {
                float baseAngle = rng.next01() * 6.2831853f;
                int points = 4;
                float r = std::min(radius * 0.65f, 3000.0f);
                for (int k = 0; k < points; ++k) {
                    float a = baseAngle + (6.2831853f * static_cast<float>(k)) /
                                               static_cast<float>(points);
                    route.push_back(avoidObstacles(world, orbitPoint(a, r)));
                }
            }
            // Keep spawned traffic within reach of the player; far hub/path routes
            // would immediately despawn and churn the cap.
            if (route.empty() || npc::distance(route[0], playerPos) > kDespawnDistance * 0.5f) {
                route.clear();
                float baseAngle = rng.next01() * 6.2831853f;
                float r = 1500.0f + rng.next01() * 1500.0f;
                for (int k = 0; k < 4; ++k) {
                    float a = baseAngle + (6.2831853f * static_cast<float>(k)) / 4.0f;
                    npc::Vec3 p{playerPos.x + std::cos(a) * r,
                                playerPos.y + (rng.next01() - 0.5f) * std::min(r * 0.25f, 600.0f),
                                playerPos.z + std::sin(a) * r};
                    route.push_back(avoidObstacles(world, p));
                }
            }
            // Avoid spawning on top of the player (zone_creation_distance).
            if (spec.zoneCreationDistance > 0.0f &&
                npc::distance(route[0], playerPos) < spec.zoneCreationDistance) {
                npc::Vec3 away = npc::sub(route[0], playerPos);
                if (npc::length(away) < 1.0f) away = npc::sub(zone.pos, playerPos);
                if (npc::length(away) < 1.0f) away = {0.0f, 0.0f, -1.0f};
                npc::Vec3 target = npc::add(
                    playerPos, npc::scale(npc::normalize(away), spec.zoneCreationDistance + 150.0f));
                npc::Vec3 delta = npc::sub(target, route[0]);
                for (npc::Vec3& p : route) p = npc::add(p, delta);
            }
            // Formation offsets come from formations.ini; fall back to a ring spread.
            bool offsetApplied = false;
            auto foIt = sys->formationOffsets.find(spec.formationName);
            if (foIt != sys->formationOffsets.end() && !foIt->second.empty()) {
                const npc::Vec3& o =
                    foIt->second[static_cast<size_t>(spec.formationSlot) % foIt->second.size()];
                npc::Vec3 fwd = route.size() >= 2
                                    ? npc::normalize(npc::sub(route[1], route[0]))
                                    : npc::Vec3{0.0f, 0.0f, -1.0f};
                npc::Vec3 right = npc::normalize(npc::Vec3{fwd.z, 0.0f, -fwd.x});
                npc::Vec3 offset = npc::add(npc::add(npc::scale(right, o.x), npc::scale(npc::Vec3{0, 1, 0}, o.y)),
                                            npc::scale(fwd, o.z));
                for (npc::Vec3& p : route) p = npc::add(p, offset);
                offsetApplied = true;
            }
            if (!offsetApplied) {
                float ox = std::cos(static_cast<float>(slot) * 1.9f) * 130.0f;
                float oz = std::sin(static_cast<float>(slot) * 1.9f) * 130.0f;
                for (npc::Vec3& p : route) { p.x += ox; p.z += oz; }
            }
            int routeLen = std::min<int>(static_cast<int>(route.size()), npc::kMaxRoutePoints);
            n.routeLen = routeLen;
            for (int k = 0; k < routeLen; ++k) n.route[k] = route[static_cast<size_t>(k)];
            n.pos = avoidObstacles(world, n.route[0]);
            n.route[0] = n.pos;
            n.waypoint = routeLen > 1 ? 1 : 0;
            if (routeLen > 1) n.forward = npc::normalize(npc::sub(n.route[1], n.route[0]));

            ++count;
            ++activeTotal;
            ++spawnedTotal;
            lastEncounter = spec.encounter;
            lastFaction = spec.faction;
            lastShip = spec.shipArchetype;
            lastZone = zone.nickname;
            }
            if (group.empty()) break;
            if (count == beforeCount) break;
        }
    }
}

}  // namespace fldata::population
