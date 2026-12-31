#include "fldata/campaign.h"

#include "fldata/ini.h"
#include "fldata/resource.h"
#include "fldata/vfs.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cmath>

namespace fldata {
namespace campaign {
namespace {

std::string lowerAscii(std::string_view value) {
    std::string out(value);
    for (char& c : out) {
        c = static_cast<char>(
            std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

bool parseInt(const std::string& value, int& out) {
    if (value.empty()) return false;
    char* end = nullptr;
    long parsed = std::strtol(value.c_str(), &end, 10);
    if (end == value.c_str() || *end != '\0') return false;
    out = static_cast<int>(parsed);
    return true;
}

std::vector<std::string> splitComma(std::string_view value) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= value.size()) {
        std::size_t comma = value.find(',', start);
        std::string item;
        if (comma == std::string_view::npos) {
            item = std::string(value.substr(start));
            start = value.size() + 1;
        } else {
            item = std::string(value.substr(start, comma - start));
            start = comma + 1;
        }
        std::size_t b = item.find_first_not_of(" \t\r\n");
        std::size_t e = item.find_last_not_of(" \t\r\n");
        out.push_back(b == std::string::npos ? std::string()
                                             : item.substr(b, e - b + 1));
    }
    return out;
}

std::string entryValue(const IniSection& section, std::string_view key) {
    for (const auto& entry : section.entries) {
        if (lowerAscii(entry.key) == lowerAscii(key)) return entry.value;
    }
    return {};
}

}  // namespace

Counts count(const std::vector<Mission>& missions) {
    Counts c;
    c.missions = missions.size();
    for (const auto& mission : missions) {
        c.objectives += mission.objectives.size();
        c.triggers += mission.triggers.size();
        c.dialogSets += mission.dialogSets;
        c.dialogLines += mission.dialogLines.size();
    }
    return c;
}

bool parseMissionText(std::string_view text, const std::string& path,
                      Mission& out, std::string* error) {
    out = Mission{};
    out.path = path;
    IniDocument doc = IniDocument::parse(text);
    if (!doc.diagnostics().empty()) {
        if (error) {
            const auto& d = doc.diagnostics().front();
            *error = path + ": " + std::to_string(d.line) + ": " + d.message;
        }
        return false;
    }
    for (const auto& section : doc.sections()) {
        const std::string name = lowerAscii(section.name);
        if (name == "mission") {
            out.title = entryValue(section, "mission_title");
            out.offer = entryValue(section, "mission_offer");
            int reward = 0;
            if (parseInt(entryValue(section, "reward"), reward)) {
                out.reward = reward;
            }
        } else if (name == "nnobjective") {
            Objective objective;
            for (const auto& entry : section.entries) {
                const std::string key = lowerAscii(entry.key);
                if (key == "nickname") {
                    objective.nickname = entry.value;
                } else if (key == "state") {
                    objective.state = entry.value;
                } else if (key == "type") {
                    std::vector<std::string> parts =
                        splitComma(entry.value);
                    if (!parts.empty()) {
                        objective.type = lowerAscii(parts.front());
                        parts.erase(parts.begin());
                        objective.args = std::move(parts);
                        std::size_t idIndex =
                            objective.type == "ids" ? 0 : 1;
                        if (idIndex < objective.args.size()) {
                            parseInt(objective.args[idIndex],
                                     objective.textId);
                        }
                    }
                }
            }
            out.objectives.push_back(std::move(objective));
        } else if (name == "trigger") {
            Trigger trigger;
            for (const auto& entry : section.entries) {
                const std::string key = lowerAscii(entry.key);
                if (key == "nickname") {
                    trigger.nickname = entry.value;
                } else if (key == "system") {
                    trigger.system = entry.value;
                } else if (key == "initstate") {
                    trigger.initState = entry.value;
                } else if (key.rfind("cnd_", 0) == 0) {
                    trigger.conditions.emplace_back(entry.key, entry.value);
                } else if (key.rfind("act_", 0) == 0) {
                    trigger.actions.emplace_back(entry.key, entry.value);
                }
            }
            out.triggers.push_back(std::move(trigger));
        } else if (name == "msnship") {
            MissionShipDef ship;
            for (const auto& entry : section.entries) {
                const std::string key = lowerAscii(entry.key);
                if (key == "nickname") ship.nickname = entry.value;
                else if (key == "npc") ship.npc = entry.value;
                else if (key == "label") ship.labels.push_back(entry.value);
                else if (key == "position") {
                    auto parts = splitComma(entry.value);
                    if (parts.size() >= 3) {
                        ship.x = std::strtof(parts[0].c_str(), nullptr);
                        ship.y = std::strtof(parts[1].c_str(), nullptr);
                        ship.z = std::strtof(parts[2].c_str(), nullptr);
                    }
                }
            }
            if (!ship.nickname.empty()) out.ships.push_back(std::move(ship));
        } else if (name == "msnformation") {
            MissionFormationDef form;
            for (const auto& entry : section.entries) {
                const std::string key = lowerAscii(entry.key);
                if (key == "nickname") form.nickname = entry.value;
                else if (key == "formation") form.formation = entry.value;
                else if (key == "ship") form.ships.push_back(entry.value);
                else if (key == "position") {
                    auto parts = splitComma(entry.value);
                    if (parts.size() >= 3) {
                        form.x = std::strtof(parts[0].c_str(), nullptr);
                        form.y = std::strtof(parts[1].c_str(), nullptr);
                        form.z = std::strtof(parts[2].c_str(), nullptr);
                    }
                }
            }
            if (!form.nickname.empty()) out.formations.push_back(std::move(form));
        } else if (name == "npc") {
            MissionNpcDef npc;
            for (const auto& entry : section.entries) {
                const std::string key = lowerAscii(entry.key);
                if (key == "nickname") npc.nickname = entry.value;
                else if (key == "affiliation") npc.affiliation = entry.value;
                else if (key == "npc_ship_arch") npc.shipArch = entry.value;
                else if (key == "individual_name") parseInt(entry.value, npc.individualName);
            }
            if (!npc.nickname.empty()) out.npcs.push_back(std::move(npc));
        } else if (name == "objlist") {
            MissionObjListDef list;
            for (const auto& entry : section.entries) {
                const std::string key = lowerAscii(entry.key);
                if (key == "nickname") list.nickname = entry.value;
                else if (key == "follow") {
                    auto parts = splitComma(entry.value);
                    if (!parts.empty())
                        list.followPlayer = parts[0].find("Player") != std::string::npos ||
                                           parts[0].find("player") != std::string::npos;
                }
            }
            if (!list.nickname.empty()) out.objLists.push_back(std::move(list));
        } else if (name == "dialog") {
            ++out.dialogSets;
            std::string dialogName = entryValue(section, "nickname");
            for (const auto& entry : section.entries) {
                if (lowerAscii(entry.key) != "line") continue;
                std::vector<std::string> parts = splitComma(entry.value);
                if (parts.size() < 3) continue;
                DialogLine line;
                line.dialog = dialogName;
                line.speaker = parts[0];
                line.target = parts[1];
                line.message = parts[2];
                out.dialogLines.push_back(std::move(line));
            }
        }
    }
    return true;
}

bool loadMission(Vfs& vfs, const std::string& path,
                 const resource::NameResolver& names, Mission& out,
                 std::string* error) {
    std::string data;
    if (!vfs.readFile(path, data, error)) return false;
    if (!parseMissionText(data, path, out, error)) return false;
    for (auto& objective : out.objectives) {
        if (objective.textId >= 0) {
            objective.text =
                names.resolveName(objective.textId, objective.nickname);
        }
    }
    return true;
}

bool loadRetailCampaign(Vfs& vfs, const resource::NameResolver& names,
                        std::vector<Mission>& out,
                        std::string* error) {
    static const char* const kPaths[] = {
        "DATA/MISSIONS/M01A/m01a.ini",
        "DATA/MISSIONS/M01B/m01b.ini",
        "DATA/MISSIONS/M02/m02.ini",
        "DATA/MISSIONS/M03/m03.ini",
        "DATA/MISSIONS/M04/m04.ini",
        "DATA/MISSIONS/M05/m05.ini",
        "DATA/MISSIONS/M06/m06.ini",
        "DATA/MISSIONS/M07/m07.ini",
        "DATA/MISSIONS/M08/m08.ini",
        "DATA/MISSIONS/M09/m09.ini",
        "DATA/MISSIONS/M10/m10.ini",
        "DATA/MISSIONS/M11/m11.ini",
        "DATA/MISSIONS/M12/m12.ini",
        "DATA/MISSIONS/M13/m13.ini",
    };
    out.clear();
    out.reserve(sizeof(kPaths) / sizeof(kPaths[0]));
    for (const char* path : kPaths) {
        Mission mission;
        if (!loadMission(vfs, path, names, mission, error)) return false;
        out.push_back(std::move(mission));
    }
    return true;
}

std::string resolveText(int id, const resource::NameResolver& names,
                        const std::string& fallback) {
    if (id < 0) return fallback;
    return names.resolveName(id, fallback);
}

std::string objectiveText(const Objective& objective,
                          const resource::NameResolver& names) {
    if (objective.textId < 0) {
        return objective.text.empty() ? objective.nickname : objective.text;
    }
    if (!objective.text.empty()) return objective.text;
    return resolveText(objective.textId, names, objective.nickname);
}

unsigned openingObjectiveCount() { return 4; }

const OpeningObjective& openingObjective(unsigned stage) {
    static const OpeningObjective kStages[] = {
        {"mlog_job", 21810, "Look for a Job in the Bar"},
        {"mlog_juni", 21815, "Talk to Jun'ko Zane"},
        {"mlog_equip", 21820, "Meet Jun'ko at the Equipment Dealer"},
        {"mlog_54747", 21825, "Launch to Space"},
    };
    return kStages[std::min<unsigned>(stage, 3)];
}

bool openingComplete(unsigned stage) {
    return stage >= openingObjectiveCount();
}

std::string openingObjectiveName(unsigned stage) {
    if (openingComplete(stage)) return {};
    return openingObjective(stage).nickname;
}

std::string openingObjectiveText(unsigned stage,
                                 const resource::NameResolver& names) {
    if (openingComplete(stage)) return {};
    const auto& objective = openingObjective(stage);
    return resolveText(objective.textId, names, objective.fallback);
}

void census(const Mission& mission,
            std::vector<std::pair<std::string, std::size_t>>& conditionVerbs,
            std::vector<std::pair<std::string, std::size_t>>& actionVerbs) {
    std::unordered_map<std::string, std::size_t> conds;
    std::unordered_map<std::string, std::size_t> acts;
    for (const auto& trigger : mission.triggers) {
        for (const auto& c : trigger.conditions) conds[lowerAscii(c.first)]++;
        for (const auto& a : trigger.actions) acts[lowerAscii(a.first)]++;
    }
    conditionVerbs.assign(conds.begin(), conds.end());
    actionVerbs.assign(acts.begin(), acts.end());
    std::sort(conditionVerbs.begin(), conditionVerbs.end());
    std::sort(actionVerbs.begin(), actionVerbs.end());
}

namespace {

std::string trim(std::string value) {
    std::size_t b = value.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    std::size_t e = value.find_last_not_of(" \t\r\n");
    return value.substr(b, e - b + 1);
}

std::string normalizePath(std::string value) {
    value = trim(value);
    std::size_t comma = value.find(',');
    if (comma != std::string::npos) value = value.substr(0, comma);
    std::string out;
    for (char c : value) {
        if (c == '/' || c == '\\') {
            if (!out.empty() && out.back() != '/') out.push_back('/');
        } else {
            out.push_back(static_cast<char>(
                std::tolower(static_cast<unsigned char>(c))));
        }
    }
    return out;
}

bool equalsCI(const std::string& a, const std::string& b) {
    return lowerAscii(a) == lowerAscii(b);
}


bool startsWithCI(const std::string& s, const std::string& prefix) {
    if (s.size() < prefix.size()) return false;
    for (std::size_t i = 0; i < prefix.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(s[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) return false;
    return true;
}

std::vector<std::string> splitDot(const std::string& value) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= value.size()) {
        std::size_t dot = value.find('.', start);
        if (dot == std::string::npos) { out.push_back(value.substr(start)); break; }
        out.push_back(value.substr(start, dot - start));
        start = dot + 1;
    }
    return out;
}

}  // namespace

void Interpreter::recordUnknown(std::vector<std::string>& list,
                                const std::string& key) {
    std::string k = lowerAscii(key);
    if (std::find(list.begin(), list.end(), k) == list.end())
        list.push_back(k);
}

void Interpreter::activate(const std::string& nickname) {
    std::string nick = lowerAscii(trim(nickname));
    if (nick.empty()) return;
    if (active_.insert(nick).second) {
        activeList_.push_back(nick);
        activeAt_[nick] = spaceTime_;
    }
}

void Interpreter::deactivate(const std::string& nickname) {
    std::string nick = lowerAscii(trim(nickname));
    active_.erase(nick);
    activeAt_.erase(nick);
    activeList_.erase(std::remove(activeList_.begin(), activeList_.end(), nick),
                      activeList_.end());
}

void Interpreter::setCue(const std::string& kind, const std::string& speaker,
                         int titleId, int textId) {
    cue_ = DialogueCue{};
    cue_.kind = kind;
    cue_.speaker = speaker;
    cue_.titleId = titleId;
    cue_.textId = textId;
    pendingCueSpec_ = kind + ":" + speaker + ":" + std::to_string(titleId) +
                      ":" + std::to_string(textId);
}

bool Interpreter::init(const Mission& mission, Vfs* vfs) {
    mission_ = mission;
    vfs_ = vfs;
    rtcSpecs_.clear();
    rtcOrder_.clear();
    rtcIndex_.clear();
    titleId_ = -1;
    offerTextId_ = -1;
    offerSpeaker_.clear();
    offerAvailable_ = false;
    for (const auto& trigger : mission_.triggers) {
        for (const auto& action : trigger.actions) {
            const std::string key = lowerAscii(action.first);
            if (key == "act_settitle") {
                int id = -1;
                if (titleId_ < 0 && parseInt(trim(action.second), id)) titleId_ = id;
            } else if (key == "act_addrtc") {
                std::string path = normalizePath(action.second);
                if (path.empty() || rtcSpecs_.count(path)) continue;
                RtcSpec spec;
                std::string data;
                if (vfs_ && (vfs_->readFile("DATA/" + path, data) ||
                             vfs_->readFile(path, data))) {
                    IniDocument doc = IniDocument::parse(data);
                    for (const auto& section : doc.sections()) {
                        const std::string name = lowerAscii(section.name);
                        if (name == "char") {
                            const std::string npc = trim(entryValue(section, "npc"));
                            if (!npc.empty()) spec.npc = npc;
                        } else if (name == "characterencounter") {
                            const std::string text =
                                trim(entryValue(section, "mission_text_id"));
                            parseInt(text, spec.missionTextId);
                        }
                    }
                }
                rtcSpecs_[path] = spec;
                rtcIndex_[path] = rtcOrder_.size();
                rtcOrder_.push_back(path);
            }
        }
    }
    if (offerTextId_ < 0) {
        for (const std::string& path : rtcOrder_) {
            const auto& spec = rtcSpecs_[path];
            if (spec.missionTextId >= 0) {
                offerTextId_ = spec.missionTextId;
                offerSpeaker_ = spec.npc;
                break;
            }
        }
    }
    return true;
}

void Interpreter::startNewGame(const std::string& base) {
    active_.clear();
    activeList_.clear();
    fired_.clear();
    unknownConditions_.clear();
    unknownActions_.clear();
    objective_.clear();
    base_ = base;
    ship_.clear();
    loadout_.clear();
    offerAvailable_ = false;
    cue_ = {};
    pendingCueSpec_.clear();
    spaceActive_ = false;
    spaceEntered_ = false;
    missionSucceeded_ = false;
    missionFailed_ = false;
    checkpointPending_ = false;
    teleportPending_ = false;
    spaceTime_ = 0.0;
    activeAt_.clear();
    playerPos_ = {0.0f, 0.0f, 0.0f};
    objectPos_.clear();
    spaceShips_.clear();
    commQueue_.clear();
    maneuverEvents_.clear();
    for (const auto& trigger : mission_.triggers) {
        if (equalsCI(trim(trigger.initState), "ACTIVE"))
            activate(trigger.nickname);
    }
    // The retail introduction plays a 68.5 s FP7 cutscene before ForceLand;
    // this port starts docked at Manhattan, so skip that prologue trigger and
    // activate only its landing chain.
    deactivate("tr_initialize_init");
    deactivate("tr_fp7_cam");
    std::string sys = base;
    std::size_t us = sys.find('_');
    if (us != std::string::npos) sys = sys.substr(0, us);
    activate("bse_initialize_init_" + lowerAscii(sys));
}

bool Interpreter::dispatch(const std::string& event, const std::string& a,
                           const std::string& b, const std::string& c) {
    if (equalsCI(event, "SpaceEnter") && !spaceEntered_) {
        spaceEntered_ = true;
        spaceActive_ = true;
        spaceTime_ = 0.0;
        for (const auto& nick : activeList_) activeAt_[nick] = 0.0;
    }
    if (equalsCI(event, "PopUpDialogClose") && cue_.kind == "popup") {
        cue_ = {};
        pendingCueSpec_.clear();
    }
    if (equalsCI(event, "MsnResponse") && cue_.kind == "offer") {
        cue_ = {};
        pendingCueSpec_.clear();
    }
    bool changed = processEvent(event, a, b, c, 0);
    if (equalsCI(event, "MsnResponse") && equalsCI(a, "accept") && changed) {
        changed |= processEvent("LocEnter", "Cityscape", base_, "", 0);
    }
    return changed;
}

bool Interpreter::processEvent(const std::string& event, const std::string& a,
                               const std::string& b, const std::string& c,
                               int depth) {
    if (depth > 8) return false;
    bool changed = false;
    std::vector<std::string> snapshot = activeList_;
    std::vector<std::string> newRtcs;
    std::string relocate;
    for (const auto& nick : snapshot) {
        auto it = std::find_if(mission_.triggers.begin(), mission_.triggers.end(),
                               [&](const Trigger& t) {
                                   return equalsCI(t.nickname, nick);
                               });
        if (it == mission_.triggers.end()) continue;
        bool match = true;
        for (const auto& cond : it->conditions) {
            if (!conditionMatches(cond.first, cond.second, event, a, b, c, nick)) {
                match = false;
                break;
            }
        }
        if (!match) continue;
        deactivate(nick);
        fired_.push_back(nick);
        changed = true;
        std::string trigBase = base_;
        for (const auto& action : it->actions) {
            const std::string key = lowerAscii(action.first);
            const std::string value = trim(action.second);
            if (key == "act_acttrig") {
                activate(value);
            } else if (key == "act_deacttrig") {
                deactivate(value);
            } else if (key == "act_setnnobj" || key == "act_givennobjs") {
                objective_ = lowerAscii(trim(value));
            } else if (key == "act_hidennobj") {
                if (equalsCI(objective_, value)) objective_.clear();
            } else if (key == "act_moveplayer") {
                auto parts = splitComma(value);
                if (parts.size() >= 3) {
                    float x = std::strtof(parts[0].c_str(), nullptr);
                    float y = std::strtof(parts[1].c_str(), nullptr);
                    float z = std::strtof(parts[2].c_str(), nullptr);
                    teleport_[0] = x; teleport_[1] = y; teleport_[2] = z;
                    teleportPending_ = true;
                    playerPos_ = {x, y, z};
                }
            } else if (key == "act_relocateship" || key == "act_relocateplayer") {
                auto parts = splitComma(value);
                if (parts.size() >= 4) {
                    std::string who = trim(parts[0]);
                    float x = std::strtof(parts[1].c_str(), nullptr);
                    float y = std::strtof(parts[2].c_str(), nullptr);
                    float z = std::strtof(parts[3].c_str(), nullptr);
                    if (equalsCI(who, "Player")) {
                        teleport_[0] = x; teleport_[1] = y; teleport_[2] = z;
                        teleportPending_ = true;
                        playerPos_ = {x, y, z};
                    } else if (SpaceShip* sp = findShip(who)) {
                        sp->x = x; sp->y = y; sp->z = z;
                    }
                }
            } else if (key == "act_spawnship") {
                auto parts = splitComma(value);
                if (!parts.empty()) {
                    float x = 0, y = 0, z = 0;
                    const float* px = nullptr; const float* py = nullptr; const float* pz = nullptr;
                    if (parts.size() >= 5) {
                        x = std::strtof(parts[2].c_str(), nullptr);
                        y = std::strtof(parts[3].c_str(), nullptr);
                        z = std::strtof(parts[4].c_str(), nullptr);
                        px = &x; py = &y; pz = &z;
                    }
                    spawnShip(trim(parts[0]), px, py, pz);
                }
            } else if (key == "act_spawnformation") {
                auto parts = splitComma(value);
                if (!parts.empty()) {
                    float x = 0, y = 0, z = 0;
                    const float* px = nullptr; const float* py = nullptr; const float* pz = nullptr;
                    if (parts.size() >= 4) {
                        x = std::strtof(parts[1].c_str(), nullptr);
                        y = std::strtof(parts[2].c_str(), nullptr);
                        z = std::strtof(parts[3].c_str(), nullptr);
                        px = &x; py = &y; pz = &z;
                    }
                    spawnFormation(trim(parts[0]), px, py, pz);
                }
            } else if (key == "act_destroy") {
                auto parts = splitComma(value);
                for (auto& sp : spaceShips_) {
                    if (!sp.alive) continue;
                    if (equalsCI(sp.nickname, parts.empty() ? value : trim(parts[0])) ||
                        (!parts.empty() && shipHasLabel(sp, trim(parts[0]))))
                        sp.alive = false;
                }
            } else if (key == "act_setvibe") {
                auto parts = splitComma(value);
                if (parts.size() >= 3) {
                    const std::string label = trim(parts[0]);
                    const std::string rep = lowerAscii(trim(parts[2]));
                    const bool hostile = rep.find("hostile") != std::string::npos;
                    for (auto& sp : spaceShips_) {
                        if (shipHasLabel(sp, label) || equalsCI(sp.nickname, label))
                            sp.hostile = hostile;
                    }
                }
            } else if (key == "act_invulnerable") {
                auto parts = splitComma(value);
                if (parts.size() >= 2) {
                    bool inv = equalsCI(trim(parts[1]), "true");
                    for (auto& sp : spaceShips_) {
                        if (shipHasLabel(sp, trim(parts[0])) || equalsCI(sp.nickname, trim(parts[0])))
                            sp.invulnerable = inv;
                    }
                }
            } else if (key == "act_giveobjlist") {
                auto parts = splitComma(value);
                if (parts.size() >= 2) {
                    const std::string shipName = trim(parts[0]);
                    const std::string listName = trim(parts[1]);
                    const MissionObjListDef* list = nullptr;
                    for (const auto& ol : mission_.objLists)
                        if (equalsCI(ol.nickname, listName)) { list = &ol; break; }
                    for (auto& sp : spaceShips_) {
                        if (!equalsCI(sp.nickname, shipName) &&
                            !shipHasLabel(sp, shipName)) continue;
                        sp.followPlayer = list && list->followPlayer;
                    }
                }
            } else if (key == "act_save") {
                checkpointPending_ = true;
            } else if (key == "act_changestate") {
                if (equalsCI(value, "SUCCEED")) missionSucceeded_ = true;
                else if (equalsCI(value, "FAIL")) missionFailed_ = true;
            } else if (key == "act_setvibe" || key == "act_setvibelbl" ||
                       key == "act_setvibeshiptolbl" || key == "act_setvibelbltoship") {
                auto parts = splitComma(value);
                if (parts.size() >= 3) {
                    const std::string src = trim(parts[0]);
                    const std::string dst = trim(parts[1]);
                    const std::string rep = lowerAscii(trim(parts[2]));
                    const bool hostile = rep.find("hostile") != std::string::npos;
                    const bool friendly = rep.find("friend") != std::string::npos;
                    auto isPlayerSide = [](const std::string& n) {
                        return equalsCI(n, "Player") || equalsCI(n, "us");
                    };
                    auto apply = [&](const std::string& name) {
                        for (auto& sp : spaceShips_) {
                            if (!equalsCI(sp.nickname, name) && !shipHasLabel(sp, name)) continue;
                            if (hostile) sp.hostile = true;
                            else if (friendly) sp.hostile = false;
                        }
                    };
                    if (isPlayerSide(src) && isPlayerSide(dst)) {
                        for (auto& sp : spaceShips_) {
                            if (hostile) sp.hostile = true;
                            else if (friendly) sp.hostile = false;
                        }
                    } else if (isPlayerSide(src)) {
                        apply(dst);
                    } else if (isPlayerSide(dst)) {
                        apply(src);
                    }
                    // Vibe between two non-player parties does not change
                    // the player's own hostility toward either party.
                }
            } else if (key == "act_sendcomm" || key == "act_ethercomm") {
                auto parts = splitComma(value);
                if (key == "act_ethercomm" && parts.size() >= 4)
                    queueComm(trim(parts[0]), trim(parts[2]), trim(parts[3]));
                else if (parts.size() >= 3)
                    queueComm(trim(parts[0]), trim(parts[1]), trim(parts[2]));
                else if (parts.size() == 2)
                    queueComm(trim(parts[0]), "Player", trim(parts[1]));
            } else if (key == "act_startdialog") {
                for (const auto& line : mission_.dialogLines)
                    if (equalsCI(line.dialog, value))
                        queueComm(line.speaker, line.target, line.message);
            } else if (key == "act_popupdialog") {
                auto parts = splitComma(value);
                if (!parts.empty()) {
                    std::string pair = parts[0];
                    std::size_t eqPos = pair.find('=');
                    int title = -1, body = -1;
                    if (eqPos != std::string::npos) {
                        parseInt(trim(pair.substr(0, eqPos)), title);
                        parseInt(trim(pair.substr(eqPos + 1)), body);
                    } else {
                        parseInt(trim(pair), title);
                        if (parts.size() > 1) parseInt(trim(parts[1]), body);
                    }
                    setCue("popup", "", title, body);
                }
            } else if (key == "act_addrtc") {
                std::string path = normalizePath(value);
                auto specIt = rtcSpecs_.find(path);
                if (specIt != rtcSpecs_.end() && specIt->second.missionTextId >= 0) {
                    offerAvailable_ = true;
                    offerTextId_ = specIt->second.missionTextId;
                    offerSpeaker_ = specIt->second.npc;
                }
                if (!path.empty()) newRtcs.push_back(path);
            } else if (key == "act_removertc") {
                std::string path = normalizePath(value);
                auto specIt = rtcSpecs_.find(path);
                if (specIt != rtcSpecs_.end() &&
                    specIt->second.missionTextId >= 0) {
                    offerAvailable_ = false;
                }
            } else if (key == "act_setoffer") {
                parseInt(value, offerTextId_);
            } else if (key == "act_settitle") {
                parseInt(value, titleId_);
            } else if (key == "act_setshipandloadout") {
                auto parts = splitComma(value);
                if (!parts.empty()) ship_ = parts[0];
                if (parts.size() > 1) loadout_ = parts[1];
            } else if (key == "act_relocateplayer") {
                relocate = trim(value);
            } else if (key.rfind("act_", 0) == 0) {
                // Track unimplemented verbs but keep executing bounded flow.
                static const char* const kKnownNoop[] = {
                    "act_addambient", "act_removeambient", "act_nnids",
                    "act_gcsclamp", "act_nagoff", "act_markobj",
                    "act_invulnerable", "act_changestate", "act_destroy",
                    "act_setlifetime", "act_playercantradelane",
                    "act_forceobjective", "act_setvibe", "act_addencounter",
                    "act_addrtc", "act_removeplayerrtc", "act_goto",
                    "act_sendcomm", "act_commcomplete", "act_setvf",
                    "act_setship", "act_deactivatetrigger", "act_activate",
                    "act_markobjnone", "act_forcecomplete", "act_randompop",
                    "act_rpopattclamp", "act_moveplayer", "act_pobjidle",
                    "act_forceobjective", "act_addambient", "act_removeambient",
                };
                bool known = false;
                for (const char* k : kKnownNoop) {
                    if (key == k) { known = true; break; }
                }
                if (!known) recordUnknown(unknownActions_, action.first);
            } else {
                recordUnknown(unknownActions_, action.first);
            }
        }
        (void)trigBase;
    }
    if (!relocate.empty()) {
        std::string room = relocate;
        std::size_t comma = room.find(',');
        if (comma != std::string::npos) room = room.substr(0, comma);
        changed |= processEvent("LocEnter", trim(room), base_, "", depth + 1);
    }
    for (const auto& path : newRtcs) {
        changed |= processEvent("RTCDone", path, "", "", depth + 1);
    }
    return changed;
}

bool Interpreter::conditionMatches(const std::string& key,
                                   const std::string& value,
                                   const std::string& event,
                                   const std::string& a,
                                   const std::string& b,
                                   const std::string& c,
                                   const std::string& triggerNick) {
    const std::string k = lowerAscii(key);
    const std::string v = trim(value);
    if (k == "cnd_true") return true;
    if (k == "cnd_baseenter")
        return equalsCI(event, "BaseEnter") && equalsCI(a, v);
    if (k == "cnd_baseexit")
        return equalsCI(event, "BaseExit") && equalsCI(a, v);
    if (k == "cnd_locenter") {
        auto parts = splitComma(v);
        return equalsCI(event, "LocEnter") &&
               (parts.empty() || equalsCI(a, parts[0])) &&
               (parts.size() < 2 || equalsCI(b, parts[1]));
    }
    if (k == "cnd_charselect") {
        auto parts = splitComma(v);
        return equalsCI(event, "CharSelect") &&
               (parts.empty() || equalsCI(a, parts[0])) &&
               (parts.size() < 2 || equalsCI(b, parts[1])) &&
               (parts.size() < 3 || equalsCI(c, parts[2]));
    }
    if (k == "cnd_popupdialog")
        return equalsCI(event, "PopUpDialogClose") &&
               (equalsCI(v, "CLOSE") || equalsCI(a, v));
    if (k == "cnd_msnresponse")
        return equalsCI(event, "MsnResponse") && equalsCI(a, v);
    if (k == "cnd_rtcdone")
        return equalsCI(event, "RTCDone") &&
               normalizePath(a) == normalizePath(v);
    if (k == "cnd_spaceenter")
        return equalsCI(event, "SpaceEnter");
    if (k == "cnd_spaceexit")
        return equalsCI(event, "SpaceExit");
    if (k == "cnd_timer") {
        if (spaceTime_ <= 0.0) return false;
        double secs = std::strtod(value.c_str(), nullptr);
        auto it = activeAt_.find(lowerAscii(trim(triggerNick)));
        double started = it == activeAt_.end() ? 0.0 : it->second;
        return (spaceTime_ - started) >= secs;
    }
    if (k == "cnd_commcomplete") {
        return equalsCI(event, "CommComplete") && equalsCI(a, value);
    }
    if (k == "cnd_watchtrigger") {
        auto parts = splitComma(value);
        if (parts.empty()) return false;
        bool on = parts.size() < 2 || equalsCI(trim(parts[1]), "ON");
        bool fired = std::any_of(fired_.begin(), fired_.end(), [&](const std::string& f) {
            return equalsCI(f, trim(parts[0]));
        });
        return on ? fired : !fired;
    }
    if (k == "cnd_distship") {
        auto parts = splitComma(value);
        if (parts.size() < 4) return false;
        const std::string mode = lowerAscii(trim(parts[0]));
        const std::string aName = trim(parts[1]);
        const std::string bName = trim(parts[2]);
        const float radius = std::strtof(parts[3].c_str(), nullptr);
        auto posOf = [&](const std::string& name, std::array<float, 3>& out) -> bool {
            if (equalsCI(name, "Player")) { out = playerPos_; return true; }
            auto oit = objectPos_.find(lowerAscii(name));
            if (oit != objectPos_.end()) { out = oit->second; return true; }
            const SpaceShip* sp = findShip(name);
            if (sp) { out = {sp->x, sp->y, sp->z}; return true; }
            return false;
        };
        std::array<float, 3> pa{}, pb{};
        if (!posOf(aName, pa) || !posOf(bName, pb)) return false;
        const float dx = pa[0]-pb[0], dy = pa[1]-pb[1], dz = pa[2]-pb[2];
        const float d = std::sqrt(dx*dx + dy*dy + dz*dz);
        return mode == "inside" ? d <= radius : d > radius;
    }
    if (k == "cnd_destroyed") {
        auto parts = splitComma(value);
        if (parts.empty()) return false;
        std::string label = trim(parts[0]);
        int count = -1;
        if (parts.size() > 1) parseInt(trim(parts[1]), count);
        bool any = false;
        int alive = 0;
        for (const auto& sp : spaceShips_) {
            if (!sp.spawned || !shipHasLabel(sp, label)) continue;
            any = true;
            if (sp.alive) ++alive;
        }
        if (!any) return false;
        if (count < 0) return alive == 0;
        int total = 0;
        for (const auto& sp : spaceShips_)
            if (sp.spawned && shipHasLabel(sp, label)) ++total;
        return (total - alive) >= count;
    }
    if (k == "cnd_projhit") {
        if (!equalsCI(event, "ProjHit")) return false;
        auto parts = splitComma(value);
        if (parts.size() < 3) return false;
        return equalsCI(a, trim(parts[0])) && equalsCI(b, trim(parts[2]));
    }
    if (k == "cnd_playermaneuver") {
        if (!equalsCI(event, "PlayerManeuver")) return false;
        auto parts = splitComma(value);
        if (parts.empty()) return false;
        if (!equalsCI(a, trim(parts[0]))) return false;
        return parts.size() < 2 || equalsCI(b, trim(parts[1]));
    }
    if (k == "cnd_tlentered") {
        if (!equalsCI(event, "TLEntered")) return false;
        auto parts = splitComma(value);
        if (parts.empty()) return true;
        if (!equalsCI(a, trim(parts[0]))) return false;
        if (parts.size() >= 2 && !equalsCI(b, trim(parts[1]))) return false;
        if (parts.size() >= 3 && !equalsCI(c, trim(parts[2]))) return false;
        return true;
    }
    if (k == "cnd_tlexited") {
        if (!equalsCI(event, "TLExited")) return false;
        auto parts = splitComma(value);
        if (parts.empty()) return true;
        if (!equalsCI(a, trim(parts[0]))) return false;
        if (parts.size() >= 2 && !equalsCI(b, trim(parts[1]))) return false;
        return true;
    }
    static const char* const kKnownUnsupported[] = {
        "cnd_timer", "cnd_distance", "cnd_objectdestroyed", "cnd_systementer",
        "cnd_health", "cnd_docked", "cnd_waitfortimer", "cnd_solardestroyed",
        "cnd_shipdestroyed", "cnd_missionsuccess", "cnd_missionfailure",
        "cnd_introcomplete", "cnd_commcomplete", "cnd_waitforevent",
        "cnd_absolute", "cnd_activity", "cnd_tradelane",
    };
    for (const char* known : kKnownUnsupported) {
        if (k == known) return false;
    }
    recordUnknown(unknownConditions_, key);
    return false;
}

bool Interpreter::presentOffer() {
    if (!offerAvailable_ || offerTextId_ < 0) return false;
    setCue("offer", offerSpeaker_, titleId_, offerTextId_);
    return true;
}

std::vector<std::string> Interpreter::actionSpecs() const {
    std::vector<std::string> out;
    if (equalsCI(objective_, "mlog_juni") && active_.count("chs_juni_bar")) {
        out.push_back("1|TALK TO JUN'KO IN BAR");
    }
    if (offerAvailable_) {
        out.push_back("2|EQUIPMENT DEALER: JUN'KO OFFER");
    }
    return out;
}

unsigned Interpreter::openingStage() const {
    if (objective_.empty()) return 0;
    for (unsigned s = 0; s + 1 < openingObjectiveCount(); ++s) {
        if (equalsCI(objective_, openingObjective(s).nickname)) return s;
    }
    if (equalsCI(objective_, "mlog_54747")) return openingObjectiveCount() - 1;
    if (equalsCI(objective_, "mlog_meetking")) return openingObjectiveCount();
    return 0;
}

std::string Interpreter::objectiveText(
    const resource::NameResolver& names) const {
    if (!objective_.empty()) {
        for (const auto& o : mission_.objectives) {
            if (equalsCI(o.nickname, objective_))
                return fldata::campaign::objectiveText(o, names);
        }
        for (unsigned s = 0; s < openingObjectiveCount(); ++s) {
            if (equalsCI(openingObjective(s).nickname, objective_)) {
                return openingObjectiveText(s, names);
            }
        }
    }
    return openingObjectiveText(0, names);
}

DialogueCue Interpreter::resolvedCue(
    const resource::NameResolver& names) const {
    DialogueCue out = cue_;
    if (out.titleId >= 0)
        out.title = resolveText(out.titleId, names, "MISSION");
    if (out.textId >= 0)
        out.text = resolveText(out.textId, names, "");
    return out;
}

std::string Interpreter::serializeActive() const {
    std::string out;
    auto append = [&](const std::string& token) {
        if (!out.empty()) out += ",";
        out += token;
    };
    for (const auto& a : activeList_) append(a);
    if (spaceActive_) {
        append("rt.time." + std::to_string(static_cast<long long>(spaceTime_ * 1000.0)));
        for (const auto& kv : activeAt_) {
            long long ms = static_cast<long long>((spaceTime_ - kv.second) * 1000.0);
            append("rt.at." + kv.first + "." + std::to_string(ms));
        }
        for (const auto& sp : spaceShips_) {
            if (!sp.spawned) continue;
            append("rt.ship." + sp.nickname + "." + (sp.alive ? "1" : "0") + "." +
                   (sp.hostile ? "1" : "0") + "." + (sp.invulnerable ? "1" : "0") + "." +
                   std::to_string(static_cast<int>(sp.x)) + "." +
                   std::to_string(static_cast<int>(sp.y)) + "." +
                   std::to_string(static_cast<int>(sp.z)));
        }
        for (std::size_t i = 0; i < commQueue_.size(); ++i) {
            const auto& c = commQueue_[i];
            append("rt.cq." + c.speaker + "." + c.target + "." + c.message + "." +
                   std::to_string(static_cast<int>(c.remaining * 1000.0)));
        }
        if (missionSucceeded_) append("rt.succ");
        if (missionFailed_) append("rt.fail");
    }
    return out;
}

void Interpreter::restoreActive(const std::string& serialized) {
    if (serialized.empty()) return;
    auto parts = splitComma(serialized);
    for (const auto& p : parts) {
        if (!startsWithCI(p, "rt.")) activate(p);
    }
    double savedTime = 0.0;
    bool sawRuntime = false;
    struct SavedAt { std::string nick; double elapsed; };
    std::vector<SavedAt> savedAt;
    for (const auto& p : parts) {
        if (!startsWithCI(p, "rt.")) continue;
        sawRuntime = true;
        auto f = splitDot(p);
        if (f.size() >= 3 && f[1] == "time") {
            savedTime = std::strtod(f[2].c_str(), nullptr) / 1000.0;
        } else if (f.size() >= 4 && f[1] == "at") {
            savedAt.push_back({f[2], std::strtod(f[3].c_str(), nullptr) / 1000.0});
        } else if (f.size() >= 9 && f[1] == "ship") {
            SpaceShip* sp = findShip(f[2]);
            if (!sp) {
                spawnShip(f[2], nullptr, nullptr, nullptr);
                sp = findShip(f[2]);
            }
            if (!sp) continue;
            sp->spawned = true;
            sp->alive = f[3] == "1";
            sp->hostile = f[4] == "1";
            sp->invulnerable = f[5] == "1";
            sp->x = std::strtof(f[6].c_str(), nullptr);
            sp->y = std::strtof(f[7].c_str(), nullptr);
            sp->z = std::strtof(f[8].c_str(), nullptr);
        } else if (f.size() >= 6 && f[1] == "cq") {
            SpaceComm c;
            c.speaker = f[2]; c.target = f[3]; c.message = f[4];
            c.remaining = std::strtod(f[5].c_str(), nullptr) / 1000.0;
            commQueue_.push_back(c);
        } else if (f.size() == 2 && f[1] == "succ") {
            missionSucceeded_ = true;
        } else if (f.size() == 2 && f[1] == "fail") {
            missionFailed_ = true;
        }
    }
    if (sawRuntime) {
        spaceEntered_ = true;
        spaceActive_ = true;
        spaceTime_ = savedTime;
        for (const auto& s : savedAt) activeAt_[lowerAscii(s.nick)] = savedTime - s.elapsed;
    }
    // Saves made before the M01A space runtime never dispatched SpaceEnter and
    // may still carry the unused FP7 prologue trigger; drop it so the first
    // SpaceEnter starts the Manhattan mission chain only.
    deactivate("tr_initialize_init");
    deactivate("tr_fp7_cam");
    if (offerTextId_ >= 0 &&
        (active_.count("mrp_accept") || active_.count("mrp_reject"))) {
        offerAvailable_ = true;
    }
}

void Interpreter::restoreObjective(const std::string& objective) {
    objective_ = lowerAscii(trim(objective));
}

void Interpreter::restoreCue(const DialogueCue& cue) {
    cue_ = cue;
    if (!cue.kind.empty()) {
        pendingCueSpec_ = cue.kind + ":" + cue.speaker + ":" +
                          std::to_string(cue.titleId) + ":" +
                          std::to_string(cue.textId);
    }
}


bool Interpreter::takeSpaceTeleport(float& x, float& y, float& z) {
    if (!teleportPending_) return false;
    x = teleport_[0]; y = teleport_[1]; z = teleport_[2];
    teleportPending_ = false;
    return true;
}

void Interpreter::setPlayerSpacePos(float x, float y, float z) {
    playerPos_ = {x, y, z};
}

void Interpreter::setSpaceObjectPos(const std::string& nickname, float x, float y, float z) {
    objectPos_[lowerAscii(trim(nickname))] = {x, y, z};
}

void Interpreter::setSpaceShipPos(const std::string& nickname, float x, float y, float z) {
    if (SpaceShip* sp = findShip(nickname)) {
        sp->x = x; sp->y = y; sp->z = z;
    }
}

bool Interpreter::shipHasLabel(const SpaceShip& ship, const std::string& label) const {
    for (const auto& l : ship.labels)
        if (equalsCI(l, trim(label))) return true;
    return false;
}

SpaceShip* Interpreter::findShip(const std::string& nickOrLabel) {
    for (auto& sp : spaceShips_) {
        if (equalsCI(sp.nickname, nickOrLabel) || shipHasLabel(sp, nickOrLabel)) return &sp;
    }
    return nullptr;
}

const SpaceShip* Interpreter::findShip(const std::string& nickOrLabel) const {
    for (const auto& sp : spaceShips_) {
        if (equalsCI(sp.nickname, nickOrLabel) || shipHasLabel(sp, nickOrLabel)) return &sp;
    }
    return nullptr;
}

int Interpreter::aliveCountForLabel(const std::string& label) const {
    int n = 0;
    for (const auto& sp : spaceShips_)
        if (sp.spawned && sp.alive && shipHasLabel(sp, label)) ++n;
    return n;
}

void Interpreter::queueComm(const std::string& speaker, const std::string& target,
                            const std::string& message) {
    if (message.empty()) return;
    SpaceComm c;
    c.speaker = speaker;
    c.target = target;
    c.message = message;
    c.remaining = 2.4;
    commQueue_.push_back(c);
}

void Interpreter::spawnShip(const std::string& nickname, const float* x,
                            const float* y, const float* z) {
    const MissionShipDef* def = nullptr;
    for (const auto& s : mission_.ships)
        if (equalsCI(s.nickname, nickname)) { def = &s; break; }
    if (!def) return;
    SpaceShip* sp = findShip(nickname);
    if (!sp) {
        SpaceShip created;
        created.nickname = def->nickname;
        created.labels = def->labels;
        spaceShips_.push_back(created);
        sp = &spaceShips_.back();
    }
    sp->spawned = true;
    sp->alive = true;
    sp->x = x ? *x : def->x;
    sp->y = y ? *y : def->y;
    sp->z = z ? *z : def->z;
    sp->hostile = false;
    sp->invulnerable = false;
    sp->individualName = -1;
    sp->affiliation.clear();
    sp->shipArch.clear();
    sp->modelType = 0;
    for (const auto& npc : mission_.npcs) {
        if (!equalsCI(npc.nickname, def->npc)) continue;
        sp->individualName = npc.individualName;
        sp->affiliation = npc.affiliation;
        sp->shipArch = npc.shipArch;
        std::string arch = lowerAscii(npc.shipArch);
        if (arch.find("cruiser") != std::string::npos) sp->modelType = 3;
        else if (arch.find("transport") != std::string::npos || arch.find("lifter") != std::string::npos) sp->modelType = 2;
        else if (arch.find("elite") != std::string::npos) sp->modelType = 1;
        else sp->modelType = 0;
        std::string aff = lowerAscii(npc.affiliation);
        sp->hostile = aff.find("or_grp") != std::string::npos ||
                      aff.find("lr_grp") != std::string::npos ||
                      aff.find("order") != std::string::npos;
        break;
    }
    // Scripts override vibe/objective labels with Act_SetVibe; default neutral
    // unless a hostile affiliation was found above.
}

void Interpreter::spawnFormation(const std::string& nickname, const float* x,
                                 const float* y, const float* z) {
    const MissionFormationDef* form = nullptr;
    for (const auto& f : mission_.formations)
        if (equalsCI(f.nickname, nickname)) { form = &f; break; }
    if (!form) return;
    const float bx = x ? *x : form->x;
    const float by = y ? *y : form->y;
    const float bz = z ? *z : form->z;
    for (std::size_t i = 0; i < form->ships.size(); ++i) {
        float ox = bx + static_cast<float>((static_cast<int>(i) - 1) * 120);
        float oy = by + static_cast<float>((static_cast<int>(i) % 2) * 40);
        float oz = bz + static_cast<float>((static_cast<int>(i) - 1) * -80);
        auto defIt = std::find_if(mission_.ships.begin(), mission_.ships.end(),
            [&](const MissionShipDef& s) { return equalsCI(s.nickname, form->ships[i]); });
        if (defIt != mission_.ships.end() && !defIt->labels.empty()) {
            // spawnShip uses MsnShip definition coordinates unless override.
        }
        spawnShip(form->ships[i], &ox, &oy, &oz);
    }
}

void Interpreter::reportShipDestroyed(const std::string& nickname) {
    if (!spaceActive_) return;
    SpaceShip* sp = findShip(nickname);
    if (!sp || !sp->alive) return;
    if (sp->invulnerable) return;
    sp->alive = false;
    processEvent("Destroyed", nickname, {}, {}, 0);
}

void Interpreter::reportPlayerManeuver(const std::string& maneuver, const std::string& target) {
    if (!spaceActive_) return;
    processEvent("PlayerManeuver", maneuver, target, {}, 0);
}

void Interpreter::failSpaceMission() {
    if (!spaceActive_) return;
    missionFailed_ = true;
    clearSpaceMission();
}

void Interpreter::clearSpaceMission() {
    for (auto& sp : spaceShips_) sp.alive = false;
    commQueue_.clear();
    spaceActive_ = false;
}

void Interpreter::tickSpace(double dt) {
    if (!spaceActive_) return;
    spaceTime_ += dt;
    if (!commQueue_.empty()) {
        commQueue_.front().remaining -= dt;
        if (commQueue_.front().remaining <= 0.0) {
            std::string msg = commQueue_.front().message;
            commQueue_.erase(commQueue_.begin());
            processEvent("CommComplete", msg, {}, {}, 0);
            if (!spaceActive_) return;
        }
    }
    // The Donau's scripted volley against the Order wing is represented as
    // the retail ProjHit events (r_cruiser, 1, o_hostile1..5).
    bool cruiserAlive = false;
    for (const auto& sp : spaceShips_) {
        if (sp.spawned && sp.alive &&
            lowerAscii(sp.nickname).rfind("r_cruiser", 0) == 0) {
            cruiserAlive = true;
            break;
        }
    }
    if (cruiserAlive) {
        for (int i = 1; i <= 5; ++i) {
            std::string target = "o_hostile" + std::to_string(i);
            const SpaceShip* ts = findShip(target);
            if (!ts || !ts->spawned || !ts->alive) continue;
            std::string key = "hit:" + target;
            if (maneuverEvents_.count(key)) continue;
            if (processEvent("ProjHit", "r_cruiser", target, {}, 0))
                maneuverEvents_.insert(key);
            if (!spaceActive_) return;
        }
    }
    // Re-evaluate timer/distance/watch conditions each tick.
    processEvent("Tick", {}, {}, {}, 0);
}


}  // namespace campaign
}  // namespace fldata
