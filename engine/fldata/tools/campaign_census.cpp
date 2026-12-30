#include "fldata/campaign.h"
#include "fldata/resource.h"
#include "fldata/vfs.h"

#include <filesystem>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: campaign_census <retail-dir>\n";
        return 2;
    }
    fldata::Vfs vfs(argv[1]);
    if (vfs.empty()) {
        std::cerr << "cannot mount " << argv[1] << "\n";
        return 1;
    }
    fldata::resource::NameResolver names;
    fs::path missionsRoot = fs::path(argv[1]) / "DATA" / "MISSIONS";
    std::map<std::string, std::size_t> totalCond, totalAct, m01aCond, m01aAct;
    int missionCount = 0;
    for (const auto& entry : fs::directory_iterator(missionsRoot)) {
        if (!entry.is_directory()) continue;
        std::string dir = entry.path().filename().string();
        if (dir.size() < 3 || (dir[0] != 'M' && dir[0] != 'm')) continue;
        std::string ini = (entry.path() / (dir + ".ini")).string();
        if (!fs::exists(ini)) {
            std::string lowerDir = dir;
            for (char& c : lowerDir) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            ini = (entry.path() / (lowerDir + ".ini")).string();
        }
        if (!fs::exists(ini)) continue;
        fldata::campaign::Mission mission;
        std::string err;
        if (!fldata::campaign::loadMission(vfs, "DATA/MISSIONS/" + dir + "/" +
                                           fs::path(ini).filename().string(),
                                           names, mission, &err)) {
            std::cerr << dir << ": " << err << "\n";
            return 1;
        }
        std::vector<std::pair<std::string, std::size_t>> conds, acts;
        fldata::campaign::census(mission, conds, acts);
        std::string upper = dir;
        for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        for (const auto& [k, n] : conds) {
            totalCond[k] += n;
            if (upper == "M01A") m01aCond[k] += n;
        }
        for (const auto& [k, n] : acts) {
            totalAct[k] += n;
            if (upper == "M01A") m01aAct[k] += n;
        }
        ++missionCount;
    }
    if (missionCount == 0) {
        std::cerr << "no missions found\n";
        return 1;
    }
    std::cout << "missions=" << missionCount << "\n";
    std::cout << "[conditions] verb total | M01A\n";
    for (const auto& [k, n] : totalCond) {
        auto it = m01aCond.find(k);
        std::size_t mine = it == m01aCond.end() ? 0 : it->second;
        std::cout << k << " " << n << " | " << mine
                  << (mine ? " *M01A*" : "") << "\n";
    }
    std::cout << "[actions] verb total | M01A\n";
    for (const auto& [k, n] : totalAct) {
        auto it = m01aAct.find(k);
        std::size_t mine = it == m01aAct.end() ? 0 : it->second;
        std::cout << k << " " << n << " | " << mine
                  << (mine ? " *M01A*" : "") << "\n";
    }
    return 0;
}
