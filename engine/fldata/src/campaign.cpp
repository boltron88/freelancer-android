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
                } else if (key.rfind("cnd_", 0) == 0) {
                    trigger.conditions.emplace_back(entry.key, entry.value);
                } else if (key.rfind("act_", 0) == 0 ||
                           key == "initstate") {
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

}  // namespace campaign
}  // namespace fldata
