#pragma once

#include <array>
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

struct MissionShipDef {
    std::string nickname;
    std::string npc;
    std::vector<std::string> labels;
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct MissionFormationDef {
    std::string nickname;
    std::string formation;
    std::vector<std::string> ships;
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct MissionNpcDef {
    std::string nickname;
    std::string affiliation;
    std::string shipArch;
    int individualName = -1;
};

struct MissionObjListDef {
    std::string nickname;
    bool followPlayer = false;
};

struct Mission {
    std::string path;
    std::string title;
    std::string offer;
    int reward = 0;
    std::vector<Objective> objectives;
    std::vector<Trigger> triggers;
    std::vector<DialogLine> dialogLines;
    std::vector<MissionShipDef> ships;
    std::vector<MissionFormationDef> formations;
    std::vector<MissionNpcDef> npcs;
    std::vector<MissionObjListDef> objLists;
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

struct SpaceShip {
    std::string nickname;
    std::vector<std::string> labels;
    int individualName = -1;
    std::string affiliation;
    std::string shipArch;
    int modelType = 0;  // 0 fighter, 1 elite, 2 freighter, 3 transport
    float x = 0.0f, y = 0.0f, z = 0.0f;
    bool spawned = false;
    bool alive = false;
    bool hostile = false;
    bool invulnerable = false;
    bool followPlayer = false;
};

struct SpaceComm {
    std::string speaker;
    std::string target;
    std::string message;
    double remaining = 0.0;
};

// Space runtime for the M01A first space chapter (combat at the Donau through
// objective mlog_stop at trade lane ring 146). Remaining M01A verbs and the
// escort/tradelane section are listed in docs/CAMPAIGN.md.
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
    bool spaceActive() const { return spaceActive_; }
    bool spaceArmed() const {
        return !spaceActive_ && active_.count("spe_initialize_end") > 0;
    }
    bool missionSucceeded() const { return missionSucceeded_; }
    bool missionFailed() const { return missionFailed_; }
    bool spaceCheckpointPending() { bool v = checkpointPending_; checkpointPending_ = false; return v; }
    bool takeSpaceTeleport(float& x, float& y, float& z);
    void tickSpace(double dt);
    void setPlayerSpacePos(float x, float y, float z);
    void setSpaceObjectPos(const std::string& nickname, float x, float y, float z);
    void setSpaceShipPos(const std::string& nickname, float x, float y, float z);
    void reportShipDestroyed(const std::string& nickname);
    void reportPlayerManeuver(const std::string& maneuver, const std::string& target);
    void failSpaceMission();
    void clearSpaceMission();
    const std::vector<SpaceShip>& spaceShips() const { return spaceShips_; }
    const std::vector<SpaceComm>& commQueue() const { return commQueue_; }
    const SpaceComm* currentComm() const { return commQueue_.empty() ? nullptr : &commQueue_.front(); }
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
                          const std::string& b, const std::string& c,
                          const std::string& triggerNick);
    void recordUnknown(std::vector<std::string>& list, const std::string& key);
    void setCue(const std::string& kind, const std::string& speaker,
                int titleId, int textId);
    SpaceShip* findShip(const std::string& nickOrLabel);
    const SpaceShip* findShip(const std::string& nickOrLabel) const;
    void queueComm(const std::string& speaker, const std::string& target,
                   const std::string& message);
    void spawnShip(const std::string& nickname, const float* x = nullptr,
                   const float* y = nullptr, const float* z = nullptr);
    void spawnFormation(const std::string& nickname, const float* x = nullptr,
                        const float* y = nullptr, const float* z = nullptr);
    bool shipHasLabel(const SpaceShip& ship, const std::string& label) const;
    int aliveCountForLabel(const std::string& label) const;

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
    bool spaceActive_ = false;
    bool spaceEntered_ = false;
    bool missionSucceeded_ = false;
    bool missionFailed_ = false;
    bool checkpointPending_ = false;
    bool teleportPending_ = false;
    float teleport_[3] = {0.0f, 0.0f, 0.0f};
    double spaceTime_ = 0.0;
    std::unordered_map<std::string, double> activeAt_;
    std::array<float, 3> playerPos_ = {0.0f, 0.0f, 0.0f};
    std::unordered_map<std::string, std::array<float, 3>> objectPos_;
    std::vector<SpaceShip> spaceShips_;
    std::vector<SpaceComm> commQueue_;
    std::unordered_set<std::string> maneuverEvents_;
};

}  // namespace campaign
}  // namespace fldata
