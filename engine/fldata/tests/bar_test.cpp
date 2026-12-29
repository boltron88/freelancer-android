#include "fldata/bar.h"
#include "fldata/resource.h"
#include "fldata/vfs.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <unistd.h>

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::cerr << "FAIL " << __LINE__ << ": " << #cond << "\n";           \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

int main() {
    const char* tmpdir = std::getenv("TMPDIR");
    std::string root = std::string(tmpdir && *tmpdir ? tmpdir : "/tmp") + "/flbar_XXXXXX";
    char* made = mkdtemp(root.data());
    if (!made) return 1;
    root = made;
    system(("mkdir -p '" + root + "/DATA/MISSIONS'").c_str());
    {
        std::ofstream out(root + "/DATA/MISSIONS/mbases.ini");
        out << R"(
[MBase]
nickname = Test_Base
local_faction = li_p_grp
[BaseFaction]
faction = li_p_grp
weight = 1
npc = npc_bar_1
npc = npc_trader
offers_missions = 1
mission_type = DestroyMission
[GF_NPC]
nickname = npc_bar_1
individual_name = 220001
affiliation = li_p_grp
room = bar
bribe = li_p_grp, 10000, 16100
rumor = 131390
rumor = 131391
[GF_NPC]
nickname = npc_trader
individual_name = 220002
affiliation = li_p_grp
room = bar
bribe = li_p_grp, 10000, 16101
rumor_type2 = 10, 131392
)";
    }
    fldata::Vfs vfs;
    CHECK(vfs.setRoot(root));
    fldata::resource::NameResolver res;
    res.infocardText[131390] = "Rumor alpha";
    res.infocardText[131391] = "Rumor beta";
    res.infocardText[131392] = "Conditional rumor";
    res.names[16100] = "For %d0 credits I can help %F0v1.";
    res.names[16101] = "Other offer for %F0v1.";
    std::vector<fldata::bar::BarNpc> out;
    std::string err;
    CHECK(fldata::bar::loadBarNpcs(vfs, "Test_Base", res, 1, out, &err));
    CHECK(err.empty());
    CHECK(out.size() == 2);
    if (out.size() == 2) {
        CHECK(out[0].nickname == "npc_bar_1");
        CHECK(out[0].name == "npc_bar_1");
        CHECK(out[0].affiliation == "li_p_grp");
        CHECK(out[0].offersMissions);
        CHECK(out[0].missionType == "DestroyMission");
        CHECK(out[0].rumor == "Rumor alpha" || out[0].rumor == "Rumor beta");
        CHECK(out[0].bribes.size() == 1);
        CHECK(out[0].bribes[0].faction == "li_p_grp");
        CHECK(out[0].bribes[0].text == "For %d0 credits I can help %F0v1.");
        CHECK(out[1].rumor == "Conditional rumor");
    }
    std::vector<fldata::bar::BarNpc> a, b;
    CHECK(fldata::bar::loadBarNpcs(vfs, "Test_Base", res, 7, a));
    CHECK(fldata::bar::loadBarNpcs(vfs, "Test_Base", res, 7, b));
    CHECK(a.size() == b.size() && (!a.empty() && a[0].rumor == b[0].rumor));
    std::vector<fldata::bar::BarNpc> missing;
    CHECK(fldata::bar::loadBarNpcs(vfs, "Unknown_Base", res, 1, missing));
    CHECK(missing.empty());
    std::string cleanup = "rm -rf '" + root + "'";
    if (system(cleanup.c_str()) != 0) {}
    return failures ? 1 : 0;
}
