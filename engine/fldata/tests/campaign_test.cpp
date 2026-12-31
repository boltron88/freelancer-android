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

    // M01A-style first space chapter: comm queue, timer, spawns, kill condition,
    // maneuver objective and active trigger/timer save/restore.
    {
        const std::string script =
            "[NNObjective]\nnickname = mlog_meetking\ntype = ids, 21880\n"
            "[NNObjective]\nnickname = mlog_stop\ntype = ids, 21885\n"
            "[NPC]\nnickname = king\naffiliation = li_lsf_grp\nindividual_name = 216000\n"
            "[NPC]\nnickname = order_fighter\naffiliation = fc_or_grp\n"
            "[MsnShip]\nnickname = king_ship\nnpc = king\nlabel = lbl_king\nposition = -35000, 0, -26690\n"
            "[MsnShip]\nnickname = order1\nnpc = order_fighter\nlabel = lbl_order\nposition = -34680, 0, -26410\n"
            "[MsnShip]\nnickname = order2\nnpc = order_fighter\nlabel = lbl_order\nposition = -34780, 0, -26510\n"
            "[MsnFormation]\nnickname = ambush\nposition = -34680, -50, -26410\nformation = fighter_wing\nship = order1\nship = order2\n"
            "[ObjList]\nnickname = ol_escort\nFollow = Player, 1500, 75, 100\n"
            "[Dialog]\nnickname = comm1\nLine = king, Player, DX_TEST_0010_KING\n"
            "[Trigger]\nnickname = space_start\nInitState = ACTIVE\nCnd_SpaceEnter = no_params\n"
            "Act_SetNNObj = mlog_meetking\nAct_SpawnFormation = ambush\n"
            "Act_SpawnShip = king_ship\nAct_GiveObjList = king_ship, ol_escort\n"
            "Act_StartDialog = comm1\nAct_ActTrig = t_wait\n"
            "[Trigger]\nnickname = t_wait\nCnd_CommComplete = DX_TEST_0010_KING\n"
            "Act_SetNNObj = mlog_stop\nAct_Save = save_space\n"
            "[Trigger]\nnickname = t_timer\nInitState = ACTIVE\nCnd_Timer = 5\n"
            "Act_SetVibe = lbl_order, Player, REP_HOSTILE_MAXIMUM\n"
            "[Trigger]\nnickname = t_kills\nInitState = ACTIVE\nCnd_Destroyed = lbl_order, -1, ALL_IGNORE_LANDING\n"
            "Act_SetNNObj = mlog_done\n"
            "[Trigger]\nnickname = t_dock\nInitState = ACTIVE\n"
            "Cnd_PlayerManeuver = Dock, Li01_Trade_Lane_Ring_146\nAct_SetNNObj = mlog_meetking\n"
            "[Trigger]\nnickname = t_tl_enter\nInitState = ACTIVE\n"
            "Cnd_TLEntered = Player, Li01_Trade_Lane_Ring_146, Li01_Trade_Lane_Ring_145\n"
            "Act_SetNNObj = mlog_tl1\n"
            "[Trigger]\nnickname = t_tl_exit\nInitState = ACTIVE\n"
            "Cnd_TLExited = Player, Li01_Trade_Lane_Ring_141\n"
            "Act_SetNNObj = mlog_aftertl\n";
        c::Mission m;
        std::string error;
        assert(c::parseMissionText(script, "space.ini", m, &error));
        assert(m.ships.size() == 3);
        assert(m.formations.size() == 1 && m.formations[0].ships.size() == 2);
        assert(m.npcs.size() == 2);
        assert(m.objLists.size() == 1 && m.objLists[0].followPlayer);
        c::Interpreter interp;
        assert(interp.init(m, nullptr));
        interp.startNewGame("Li01_01_Base");
        assert(interp.dispatch("SpaceEnter"));
        assert(interp.spaceActive());
        assert(interp.currentObjective() == "mlog_meetking");
        assert(interp.spaceShips().size() == 3);
        bool sawFollower = false;
        for (const auto& sp : interp.spaceShips())
            if (sp.nickname == "king_ship" && sp.followPlayer) sawFollower = true;
        assert(sawFollower);
        bool sawFriendly = false, sawHostile = false;
        for (const auto& sp : interp.spaceShips()) {
            if (sp.nickname == "king_ship") sawFriendly = !sp.hostile;
            if (sp.nickname != "king_ship" && sp.hostile) sawHostile = true;
        }
        assert(sawFriendly && sawHostile);
        assert(interp.currentComm() && interp.currentComm()->message == "DX_TEST_0010_KING");
        float tx = 0.0f, ty = 0.0f, tz = 0.0f;
        assert(!interp.takeSpaceTeleport(tx, ty, tz));
        interp.tickSpace(2.5);
        // Comm auto-completes, objective advances and checkpoint is requested.
        assert(interp.currentObjective() == "mlog_stop");
        assert(interp.spaceCheckpointPending());
        // Timer trigger fires at 5s and marks Order fighters hostile (already are).
        interp.tickSpace(2.8);
        interp.setPlayerSpacePos(-34680.0f, 0.0f, -26410.0f);
        interp.tickSpace(0.1);
        // Both Order fighters dead -> Cnd_Destroyed(lbl_order, -1).
        interp.reportShipDestroyed("order1");
        interp.reportShipDestroyed("order2");
        assert(interp.currentObjective() == "mlog_done");
        interp.reportPlayerManeuver("Dock", "Li01_Trade_Lane_Ring_146");
        assert(interp.currentObjective() == "mlog_meetking");
        assert(interp.dispatch("TLEntered", "Player", "Li01_Trade_Lane_Ring_146",
                               "Li01_Trade_Lane_Ring_145"));
        assert(interp.currentObjective() == "mlog_tl1");
        assert(interp.dispatch("TLExited", "Player", "Li01_Trade_Lane_Ring_141"));
        assert(interp.currentObjective() == "mlog_aftertl");
        // Mid-mission save/restore keeps active triggers and timer origins.
        interp.tickSpace(1.0);
        std::string saved = interp.serializeActive();
        c::Interpreter restored;
        assert(restored.init(m, nullptr));
        restored.restoreObjective(interp.currentObjective());
        restored.restoreActive(saved);
        auto& rs = restored.spaceShips();
        assert(rs.size() == 3);
        assert(restored.spaceActive());
        restored.tickSpace(0.5);
        assert(restored.currentObjective() == interp.currentObjective());
        interp.failSpaceMission();
        assert(interp.missionFailed());
    }

    std::cout << "campaign_test OK\n";
    return 0;
}
