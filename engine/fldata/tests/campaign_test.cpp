#include "fldata/campaign.h"

#include <cassert>
#include <iostream>
#include <string>

int main() {
    namespace c = fldata::campaign;
    const std::string sample =
        "[Mission]\n"
        "mission_title = 1\n"
        "mission_offer = 1\n"
        "reward = 2000\n"
        "[NNObjective]\n"
        "nickname = mlog_job\n"
        "state = HIDDEN\n"
        "type = ids, 21810\n"
        "[NNObjective]\n"
        "nickname = mlog_meetking\n"
        "state = HIDDEN\n"
        "type = navmarker, Li01, 21880, 21800, -33267, 0, -28810\n"
        "[Dialog]\n"
        "nickname = greeting\n"
        "Line = juni, Player, DX_M01_0100_KING, 4\n"
        "[Trigger]\n"
        "nickname = start\n"
        "system = Li01\n"
        "Cnd_LocEnter = Bar, Li01_01_Base\n"
        "Act_SetNNObj = mlog_job\n"
        "InitState = ACTIVE\n";

    c::Mission mission;
    std::string error;
    assert(c::parseMissionText(sample, "sample.ini", mission, &error));
    assert(error.empty());
    assert(mission.title == "1");
    assert(mission.offer == "1");
    assert(mission.reward == 2000);
    assert(mission.objectives.size() == 2);
    assert(mission.objectives[0].nickname == "mlog_job");
    assert(mission.objectives[0].type == "ids");
    assert(mission.objectives[0].textId == 21810);
    assert(mission.objectives[1].type == "navmarker");
    assert(mission.objectives[1].textId == 21880);
    assert(mission.triggers.size() == 1);
    assert(mission.triggers[0].conditions.size() == 1);
    assert(mission.triggers[0].actions.size() == 2);
    assert(mission.dialogSets == 1);
    assert(mission.dialogLines.size() == 1);
    assert(mission.dialogLines[0].speaker == "juni");
    assert(mission.dialogLines[0].target == "Player");
    assert(mission.dialogLines[0].message == "DX_M01_0100_KING");

    c::Mission broken;
    assert(!c::parseMissionText("garbage\n", "bad.ini", broken, &error));
    assert(!error.empty());

    // M01A opening objective chain matches retail script nicknames/IDs.
    assert(c::openingObjectiveCount() == 4);
    assert(std::string(c::openingObjective(0).nickname) == "mlog_job");
    assert(c::openingObjective(0).textId == 21810);
    assert(std::string(c::openingObjective(1).nickname) == "mlog_juni");
    assert(c::openingObjective(1).textId == 21815);
    assert(std::string(c::openingObjective(2).nickname) == "mlog_equip");
    assert(c::openingObjective(2).textId == 21820);
    assert(std::string(c::openingObjective(3).nickname) == "mlog_54747");
    assert(c::openingObjective(3).textId == 21825);
    assert(std::string(c::openingObjectiveName(0)) == "mlog_job");
    assert(c::openingObjectiveName(4).empty());
    assert(!c::openingComplete(3));
    assert(c::openingComplete(4));

    std::cout << "campaign_test OK\n";
    return 0;
}
