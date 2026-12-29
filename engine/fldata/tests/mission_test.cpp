#include "fldata/mission.h"

#include <cassert>
#include <string>

using namespace fldata::mission;

static const char* kMoney =
    "[Diff2Money]\n"
    "Diff2Money = 0, 1000\n"
    "Diff2Money = 0.5, 3000\n"
    "Diff2Money = 1.0, 5000\n";

static const char* kSolars =
    "[KillableSolar]\n"
    "nickname = rm_elite\n"
    "string_id = 11\n"
    "difficulty = 0.4, 0.4\n"
    "[KillableSolar]\n"
    "nickname = rm_fighter\n"
    "difficulty = 0.1, 0.1\n";

int main() {
    auto table = parseRewardTable(kMoney);
    assert(table.size() == 3);
    assert(moneyForDifficulty(table, 0.0f) == 1000);
    assert(moneyForDifficulty(table, 0.25f) == 2000);
    assert(moneyForDifficulty(table, 0.5f) == 3000);
    assert(moneyForDifficulty(table, 9.0f) == 5000);

    auto solars = parseKillableSolars(kSolars);
    assert(solars.size() == 2);
    assert(solars[0].nickname == "rm_elite");
    assert(solars[0].stringId == 11);
    assert(solars[1].nickname == "rm_fighter");
    assert(solars[1].stringId == 0);

    std::vector<std::string> dest = {"Li01_02_Base", "Li01_03_base"};
    auto offers = generateOffers(table, solars, dest, "Li01", 0, 3);
    assert(offers.size() == 3);
    assert(offers[0].kind == Bounty);
    assert(offers[0].targetCount == 1);
    assert(offers[0].targetName == "rm_fighter");
    assert(offers[0].reward >= 1000 && offers[0].reward <= 5000);
    assert(offers[1].kind == Courier);
    assert(offers[1].targetBase == "Li01_02_Base" || offers[1].targetBase == "Li01_03_base");
    assert(offers[1].targetCount == 0);
    assert(offers[1].reward > 0);
    assert(offers[2].kind == Strike);
    assert(offers[2].targetCount == 2);
    // Deterministic for the same board/serial, different after serial bump.
    auto again = generateOffers(table, solars, dest, "Li01", 0, 3);
    assert(again[0].id == offers[0].id && again[0].targetName == offers[0].targetName);
    auto next = generateOffers(table, solars, dest, "Li01", 1, 3);
    assert(next[0].id != offers[0].id);

    State m;
    assert(!m.active);
    assert(accept(m, offers[0]));
    assert(m.active && m.kind == Bounty && m.targetCount == 1);
    assert(!accept(m, offers[1]));
    assert(!reportKill(m, "Patrol Alpha"));
    assert(!isComplete(m));
    assert(reportKill(m, "TARGET rm_fighter"));
    assert(isComplete(m));
    assert(reportKill(m, "TARGET rm_fighter"));  // already complete -> false
    clearCompleted(m);
    assert(!m.active);
    assert(m.serial == 1);

    // Courier completes on docking at its exact destination base.
    assert(accept(m, offers[1]));
    assert(!arriveAtBase(m, "Li01_08_base"));
    assert(!isComplete(m));
    std::string wantBase = offers[1].targetBase;
    for (char& c : wantBase) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    assert(arriveAtBase(m, wantBase));
    assert(isComplete(m));
    clearCompleted(m);

    // Abandon clears state without incrementing serial.
    assert(accept(m, offers[2]));
    assert(reportKill(m, "TARGET rm_fighter"));  // needs 2, progress 1/2
    assert(!isComplete(m));
    assert(m.progress == 1);
    abandon(m);
    assert(!m.active && m.progress == 0);

    // BINI-style Diff2Money list values (retail format) still parse.
    auto bin = parseRewardTable(
        "[Diff2Money]\nDiff2Money = 0.1, 2200\nDiff2Money = 0.2, 3200\n");
    assert(bin.size() == 2 && bin[0].money == 2200);
    return 0;
}
