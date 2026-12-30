#include "fldata/campaign.h"
#include "fldata/resource.h"
#include "fldata/vfs.h"

#include <iostream>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: campaign_validate RETAIL_ROOT\n";
        return 1;
    }
    fldata::Vfs vfs(argv[1]);
    fldata::resource::NameResolver names;
    std::string error;
    if (!fldata::resource::loadNameResolver(vfs, names, &error)) {
        std::cerr << "name resolver: " << error << "\n";
        return 1;
    }
    std::vector<fldata::campaign::Mission> missions;
    if (!fldata::campaign::loadRetailCampaign(vfs, names, missions,
                                              &error)) {
        std::cerr << "campaign: " << error << "\n";
        return 1;
    }
    const auto total = fldata::campaign::count(missions);
    std::cout << "missions=" << total.missions
              << " objectives=" << total.objectives
              << " triggers=" << total.triggers
              << " dialog_sets=" << total.dialogSets
              << " dialog_lines=" << total.dialogLines << "\n";

    int resolvedObjectives = 0;
    for (const auto& mission : missions) {
        std::cout << mission.path << " title=" << mission.title
                  << " reward=" << mission.reward
                  << " objectives=" << mission.objectives.size()
                  << " triggers=" << mission.triggers.size()
                  << " dialogs=" << mission.dialogSets
                  << " lines=" << mission.dialogLines.size() << "\n";
        for (const auto& objective : mission.objectives) {
            if (!objective.text.empty()) ++resolvedObjectives;
        }
    }
    std::cout << "resolved_objectives=" << resolvedObjectives << "\n";

    const auto& m01 = missions.front();
    for (unsigned stage = 0;
         stage < fldata::campaign::openingObjectiveCount(); ++stage) {
        const auto& expected = fldata::campaign::openingObjective(stage);
        bool found = false;
        for (const auto& objective : m01.objectives) {
            if (objective.nickname == expected.nickname &&
                objective.textId == expected.textId) {
                found = true;
                break;
            }
        }
        std::cout << "opening[" << stage << "] " << expected.nickname
                  << " ids=" << expected.textId << " text=["
                  << fldata::campaign::openingObjectiveText(stage, names)
                  << "] retail=" << (found ? "yes" : "no") << "\n";
    }
    return 0;
}
