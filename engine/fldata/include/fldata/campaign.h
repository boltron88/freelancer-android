#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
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
    std::string initState;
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

// Verb census across retail campaign scripts.
void census(const Mission& mission,
            std::vector<std::pair<std::string, std::size_t>>& conditionVerbs,
            std::vector<std::pair<std::string, std::size_t>>& actionVerbs);

// Interpreter for the bounded M01A opening flow. It evaluates parsed retail
// trigger conditions and executes actions; THN cutscenes, ambient sounds and
// in-space mission logic are intentionally out of scope.
struct DialogueCue {
    std::string kind;     // "popup" | "offer"
    std::string speaker;  // empty when data gives none
    int titleId = -1;
    int textId = -1;
    std::string title;
    std::string text;
};

class Interpreter {
public:
    bool init(const Mission& mission, Vfs* vfs = nullptr);
    void startNewGame(const std::string& base = "Li01_01_Base");

    // Events: BaseEnter(base), BaseExit(base), LocEnter(room, base),
    // CharSelect(char, room, base), PopUpDialogClose, MsnResponse(accept|reject),
    // RTCDone(path), SpaceEnter, SpaceExit.
    bool dispatch(const std::string& event, const std::string& a = {},
                  const std::string& b = {}, const std::string& c = {});

    bool presentOffer();
    std::vector<std::string> actionSpecs() const;
    std::string currentObjective() const { return objective_; }
    unsigned openingStage() const;
    std::string ship() const { return ship_; }
    std::string loadout() const { return loadout_; }
    bool offerAvailable() const { return offerAvailable_; }
    bool hasCue() const { return !cue_.kind.empty(); }
    const DialogueCue& cue() const { return cue_; }
    void clearCue() { cue_ = {}; }

    const std::vector<std::string>& firedTriggers() const { return fired_; }
    const std::vector<std::string>& activeTriggers() const { return activeList_; }
    const std::vector<std::string>& unknownConditions() const { return unknownConditions_; }
    const std::vector<std::string>& unknownActions() const { return unknownActions_; }

    std::string objectiveText(const resource::NameResolver& names) const;
    DialogueCue resolvedCue(const resource::NameResolver& names) const;

    std::string serializeActive() const;
    void restoreActive(const std::string& serialized);
    void restoreObjective(const std::string& objective);
    void restoreCue(const DialogueCue& cue);
    const std::string& pendingCueSpec() const { return pendingCueSpec_; }

private:
    struct RtcSpec {
        std::string npc;
        int missionTextId = -1;
        std::string room;
        std::string base;
    };
    bool processEvent(const std::string& event, const std::string& a,
                      const std::string& b, const std::string& c, int depth);
    void activate(const std::string& nickname);
    void deactivate(const std::string& nickname);
    bool conditionMatches(const std::string& key, const std::string& value,
                          const std::string& event, const std::string& a,
                          const std::string& b, const std::string& c);
    void recordUnknown(std::vector<std::string>& list, const std::string& key);
    void setCue(const std::string& kind, const std::string& speaker,
                int titleId, int textId);

    Mission mission_;
    Vfs* vfs_ = nullptr;
    std::unordered_map<std::string, RtcSpec> rtcSpecs_;
    std::vector<std::string> rtcOrder_;
    std::unordered_map<std::string, std::size_t> rtcIndex_;
    std::unordered_set<std::string> active_;
    std::vector<std::string> activeList_;
    std::vector<std::string> fired_;
    std::vector<std::string> unknownConditions_;
    std::vector<std::string> unknownActions_;
    std::string objective_;
    std::string base_;
    std::string ship_;
    std::string loadout_;
    std::string missionTitleId_;
    int titleId_ = -1;
    int offerTextId_ = -1;
    bool offerAvailable_ = false;
    std::string offerSpeaker_;
    DialogueCue cue_;
    std::string pendingCueSpec_;
};

}  // namespace campaign
}  // namespace fldata
