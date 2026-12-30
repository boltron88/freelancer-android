#include "fldata/campaign.h"
#include "fldata/vfs.h"

#include <cassert>
#include <filesystem>
#include <fstream>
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
    assert(mission.triggers[0].actions.size() == 1);
    assert(mission.triggers[0].initState == "ACTIVE");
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


    // Interpreter exercises the retail M01A opening flow with synthetic RTC data.
    {
        namespace fs = std::filesystem;
        fs::path root = fs::temp_directory_path() / "fldata_campaign_test";
        fs::remove_all(root);
        fs::create_directories(root / "DATA" / "MISSIONS" / "M01A");
        { std::ofstream f(root / "DATA" / "MISSIONS" / "M01A" / "x.ini"); f << "[Encounter]\n"; }
        { std::ofstream f(root / "DATA" / "MISSIONS" / "M01A" / "offer.ini");
          f << "[CharacterEncounter]\nmission_text_id = 21805\n[Char]\nnpc = juni\n"; }
        fldata::Vfs vfs(root.string());
        const std::string script =
            "[Mission]\nmission_title = 1\nmission_offer = 1\nreward = 2000\n"
            "[NNObjective]\nnickname = mlog_job\ntype = ids, 21810\n"
            "[NNObjective]\nnickname = mlog_juni\ntype = ids, 21815\n"
            "[NNObjective]\nnickname = mlog_equip\ntype = ids, 21820\n"
            "[NNObjective]\nnickname = mlog_54747\ntype = ids, 21825\n"
            "[Trigger]\nnickname = bse_initialize_init_li01\nCnd_BaseEnter = Li01_01_Base\n"
            "Act_ActTrig = lce_bar\nAct_ActTrig = chs_juni_bar\n"
            "[Trigger]\nnickname = bse_play_2xe\nInitState = ACTIVE\nCnd_BaseEnter = Li01_01_Base\n"
            "Act_ActTrig = rtcd_cityscape\nAct_AddRTC = missions\\\\m01a\\\\x.ini\n"
            "[Trigger]\nnickname = rtcd_cityscape\nCnd_RTCDone = missions\\\\m01a\\\\x.ini\n"
            "Act_Popupdialog = 21891 = 21925, CLOSE\nAct_ActTrig = pux_objectivepop\n"
            "[Trigger]\nnickname = pux_objectivepop\nCnd_PopUpDialog = CLOSE\nAct_SetNNObj = mlog_job\n"
            "[Trigger]\nnickname = lce_bar\nCnd_LocEnter = Bar, Li01_01_Base\n"
            "Act_AddRTC = missions\\\\m01a\\\\x.ini\nAct_ActTrig = rtcd_bar\n"
            "[Trigger]\nnickname = rtcd_bar\nCnd_RTCDone = missions\\\\m01a\\\\x.ini\n"
            "Act_Popupdialog = 21892 = 21930, CLOSE\nAct_ActTrig = pux_roomnav\n"
            "[Trigger]\nnickname = pux_roomnav\nCnd_PopUpDialog = CLOSE\nAct_SetNNObj = mlog_juni\n"
            "[Trigger]\nnickname = chs_juni_bar\nCnd_CharSelect = juni, Bar, Li01_01_Base\n"
            "Act_SetNNObj = mlog_equip\nAct_AddRTC = missions\\\\m01a\\\\offer.ini\n"
            "Act_ActTrig = mrp_accept\nAct_ActTrig = mrp_reject\n"
            "[Trigger]\nnickname = mrp_accept\nCnd_MsnResponse = accept\n"
            "Act_SetShipAndLoadout = ge_fighter, msn_playerloadout\n"
            "Act_SetOffer = 21805\nAct_SetTitle = 21800\n"
            "Act_RemoveRTC = missions\\\\m01a\\\\offer.ini\nAct_AddRTC = missions\\\\m01a\\\\x.ini\n"
            "Act_ActTrig = lce_setfirstobj\nAct_ActTrig = bsx_newnnobj\n"
            "[Trigger]\nnickname = lce_setfirstobj\nCnd_LocEnter = Cityscape, Li01_01_Base\n"
            "Act_Popupdialog = 21893 = 21935, CLOSE\nAct_ActTrig = pux_toprtUI\n"
            "[Trigger]\nnickname = pux_toprtUI\nCnd_PopUpDialog = CLOSE\nAct_SetNNObj = mlog_54747\n"
            "[Trigger]\nnickname = bsx_newnnobj\nCnd_BaseExit = Li01_01_Base\n"
            "Act_SetNNObj = mlog_meetking\n"
            "[Trigger]\nnickname = mrp_reject\nCnd_MsnResponse = reject\n"
            "Act_RemoveRTC = missions\\\\m01a\\\\offer.ini\nAct_SetNNObj = mlog_equip\n"
            "[Trigger]\nnickname = odd_active\nInitState = ACTIVE\n"
            "Cnd_VeryOdd = x\nAct_VeryOdd = y\n";
        c::Mission m;
        assert(c::parseMissionText(script, "m01a.ini", m, &error));
        c::Interpreter interp;
        assert(interp.init(m, &vfs));
        interp.startNewGame("Li01_01_Base");
        assert(interp.dispatch("BaseEnter", "Li01_01_Base"));
        assert(interp.hasCue() && interp.cue().kind == "popup" &&
               interp.cue().titleId == 21891 && interp.cue().textId == 21925);
        assert(interp.dispatch("PopUpDialogClose", "CLOSE"));
        assert(interp.currentObjective() == "mlog_job");
        assert(interp.dispatch("LocEnter", "Bar", "Li01_01_Base"));
        assert(interp.hasCue() && interp.cue().titleId == 21892);
        assert(interp.dispatch("PopUpDialogClose", "CLOSE"));
        assert(interp.currentObjective() == "mlog_juni");
        auto actions = interp.actionSpecs();
        assert(!actions.empty() && actions[0].rfind("1|", 0) == 0);
        assert(interp.dispatch("CharSelect", "juni", "Bar", "Li01_01_Base"));
        assert(interp.currentObjective() == "mlog_equip");
        assert(interp.offerAvailable());
        assert(interp.presentOffer());
        assert(interp.cue().kind == "offer" && interp.cue().speaker == "juni" &&
               interp.cue().titleId == 21800 && interp.cue().textId == 21805);
        std::string active = interp.serializeActive();
        c::Interpreter copy;
        assert(copy.init(m, &vfs));
        copy.restoreObjective(interp.currentObjective());
        copy.restoreActive(active);
        copy.restoreCue(interp.cue());
        assert(copy.currentObjective() == "mlog_equip");
        assert(copy.hasCue() && copy.cue().textId == 21805);
        assert(copy.offerAvailable());
        assert(interp.dispatch("MsnResponse", "accept"));
        assert(interp.ship() == "ge_fighter");
        assert(interp.loadout() == "msn_playerloadout");
        assert(!interp.offerAvailable());
        assert(interp.hasCue() && interp.cue().titleId == 21893);
        assert(interp.dispatch("PopUpDialogClose", "CLOSE"));
        assert(interp.currentObjective() == "mlog_54747");
        assert(interp.openingStage() == 3);
        assert(interp.dispatch("BaseExit", "Li01_01_Base"));
        assert(interp.currentObjective() == "mlog_meetking");
        assert(interp.openingStage() == 4);
        (void)interp.unknownConditions();
        (void)interp.unknownActions();
        fs::remove_all(root);
    }

    std::cout << "campaign_test OK\n";
    return 0;
}
