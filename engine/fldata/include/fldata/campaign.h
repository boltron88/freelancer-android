#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fldata {

class Vfs;

namespace resource {
struct NameResolver;
}

namespace campaign {

struct Objective {
    std::string nickname;
    std::string state;
    std::string type;
    std::vector<std::string> args;
    int textId = -1;
    std::string text;
};

struct Trigger {
    std::string nickname;
    std::string system;
    std::vector<std::pair<std::string, std::string>> conditions;
    std::vector<std::pair<std::string, std::string>> actions;
};

struct DialogLine {
    std::string dialog;
    std::string speaker;
    std::string target;
    std::string message;
};

struct Mission {
    std::string path;
    std::string title;
    std::string offer;
    int reward = 0;
    std::vector<Objective> objectives;
    std::vector<Trigger> triggers;
    std::vector<DialogLine> dialogLines;
    std::size_t dialogSets = 0;
};

struct Counts {
    std::size_t missions = 0;
    std::size_t objectives = 0;
    std::size_t triggers = 0;
    std::size_t dialogSets = 0;
    std::size_t dialogLines = 0;
};

Counts count(const std::vector<Mission>& missions);

bool parseMissionText(std::string_view text, const std::string& path,
                      Mission& out, std::string* error = nullptr);

bool loadMission(Vfs& vfs, const std::string& path,
                 const resource::NameResolver& names, Mission& out,
                 std::string* error = nullptr);

// Parses the 14 retail campaign scripts (M01A, M01B, M02..M13).
bool loadRetailCampaign(Vfs& vfs, const resource::NameResolver& names,
                        std::vector<Mission>& out,
                        std::string* error = nullptr);

std::string resolveText(int id, const resource::NameResolver& names,
                        const std::string& fallback = {});
std::string objectiveText(const Objective& objective,
                          const resource::NameResolver& names);

// M01A opening objective chain (stages 0..3); stage 4 is complete.
struct OpeningObjective {
    const char* nickname;
    int textId;
    const char* fallback;
};

unsigned openingObjectiveCount();
const OpeningObjective& openingObjective(unsigned stage);
bool openingComplete(unsigned stage);
std::string openingObjectiveName(unsigned stage);
std::string openingObjectiveText(unsigned stage,
                                 const resource::NameResolver& names);

}  // namespace campaign
}  // namespace fldata
