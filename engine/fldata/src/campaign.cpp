#include "fldata/campaign.h"

#include "fldata/ini.h"
#include "fldata/resource.h"
#include "fldata/vfs.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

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
    if (active_.insert(nick).second) activeList_.push_back(nick);
}

void Interpreter::deactivate(const std::string& nickname) {
    std::string nick = lowerAscii(trim(nickname));
    active_.erase(nick);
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
    for (const auto& trigger : mission_.triggers) {
        if (equalsCI(trim(trigger.initState), "ACTIVE"))
            activate(trigger.nickname);
    }
    // The retail introduction plays a 68.5 s FP7 cutscene before ForceLand;
    // this port starts docked, so activate that cutscene's landing chain.
    std::string sys = base;
    std::size_t us = sys.find('_');
    if (us != std::string::npos) sys = sys.substr(0, us);
    activate("bse_initialize_init_" + lowerAscii(sys));
}

bool Interpreter::dispatch(const std::string& event, const std::string& a,
                           const std::string& b, const std::string& c) {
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
            if (!conditionMatches(cond.first, cond.second, event, a, b, c)) {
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
            } else if (key == "act_setnnobj") {
                objective_ = lowerAscii(value);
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
                                   const std::string& c) {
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
    for (const auto& a : activeList_) {
        if (!out.empty()) out += ",";
        out += a;
    }
    return out;
}

void Interpreter::restoreActive(const std::string& serialized) {
    if (serialized.empty()) return;
    auto parts = splitComma(serialized);
    for (const auto& p : parts) activate(p);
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

}  // namespace campaign
}  // namespace fldata
