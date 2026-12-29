#include "fldata/faction.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace fldata::faction;

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

int main() {
    const std::string initialWorld = R"(
[Group]
nickname = co_ic_grp
ids_name = 196866
ids_info = 66193
ids_short_name = 196915
rep = 0.91, li_n_grp
rep = 0.65, li_p_grp
rep = -0.65, fc_ou_grp
[Group]
nickname = li_n_grp
ids_name = 196846
ids_info = 66200
rep = 0.8, co_ic_grp
rep = 0.4, li_p_grp
[Group]
nickname = li_p_grp
ids_name = 196847
ids_info = 66202
rep = 0.65, co_ic_grp
rep = 0.35, li_n_grp
[Group]
nickname = fc_ou_grp
ids_name = 196900
ids_info = 66250
rep = -0.65, co_ic_grp
rep = -0.4, li_n_grp
)";
    const std::string empathy = R"(
[RepChangeEffects]
group = li_n_grp
event = object_destruction, -0.03
event = random_mission_success, 0.0859
empathy_rate = li_p_grp, 0.35
empathy_rate = fc_ou_grp, -0.4
[RepChangeEffects]
group = li_p_grp
event = object_destruction, -0.03
event = random_mission_success, 0.0859
empathy_rate = li_n_grp, 0.35
empathy_rate = fc_ou_grp, -0.4
[RepChangeEffects]
group = fc_ou_grp
event = object_destruction, 0.05
empathy_rate = li_n_grp, -0.4
)";
    const std::string factionProp = R"(
[FactionProps]
affiliation = li_n_grp
legality = lawful
[FactionProps]
affiliation = fc_ou_grp
legality = unlawful
)";
    const std::string mbases = R"(
[MBase]
nickname = Li01_01_Base
local_faction = li_p_grp
[MBase]
nickname = Li01_02_Base
local_faction = fc_ou_grp
)";
    const std::string newChar = R"(
[Package]
nickname = ge_freelancer
money = 5000
[Faction]
rep_group = co_ic_grp
)";
    Db db = parseIni(initialWorld, empathy, factionProp, mbases, newChar);
    CHECK(db.factions.size() == 4);
    CHECK(db.playerFaction == "co_ic_grp");
    CHECK(db.find("LI_N_GRP") != nullptr);
    CHECK(db.find("fc_ou_grp") != nullptr && db.find("fc_ou_grp")->legality == "unlawful");
    CHECK(db.find("li_n_grp") != nullptr && db.find("li_n_grp")->legality == "lawful");
    CHECK(db.baseFactionFor("Li01_01_Base") == "li_p_grp");
    CHECK(db.baseFactionFor("li01_02_base") == "fc_ou_grp");
    CHECK(db.baseFactionFor("unknown_base").empty());

    auto rep = db.startingReputation();
    CHECK(std::fabs(rep["li_n_grp"] - 0.91f) < 1e-5f);
    CHECK(std::fabs(rep["li_p_grp"] - 0.65f) < 1e-5f);
    CHECK(std::fabs(rep["fc_ou_grp"] + 0.65f) < 1e-5f);
    CHECK(db.attitude(0.91f) == Attitude::Friendly);
    CHECK(db.attitude(0.6f) == Attitude::Friendly);
    CHECK(db.attitude(0.0f) == Attitude::Neutral);
    CHECK(db.attitude(0.59f) == Attitude::Neutral);
    CHECK(db.attitude(-0.6f) == Attitude::Hostile);
    CHECK(db.attitude(-0.59f) == Attitude::Neutral);

    // Killing a Navy ship: -0.03 direct to li_n, propagated via li_n's empathy.
    db.applyEvent(rep, "li_n_grp", "object_destruction");
    CHECK(std::fabs(rep["li_n_grp"] - (0.91f - 0.03f)) < 1e-4f);
    CHECK(std::fabs(rep["li_p_grp"] - (0.65f - 0.03f * 0.35f)) < 1e-4f);
    CHECK(std::fabs(rep["fc_ou_grp"] - (-0.65f - 0.03f * -0.4f)) < 1e-4f);

    rep["li_n_grp"] = 0.99f;
    db.applyEvent(rep, "li_n_grp", "random_mission_success");
    CHECK(rep["li_n_grp"] == 1.0f);
    rep["li_p_grp"] = 0.0f;
    db.applyChange(rep, "li_p_grp", -5.0f);
    CHECK(rep["li_p_grp"] == -1.0f);

    CHECK(db.priceMultiplier(0.0f) == 1.0f);
    CHECK(std::fabs(db.priceMultiplier(1.0f) - 0.85f) < 1e-5f);
    CHECK(std::fabs(db.priceMultiplier(-1.0f) - 1.15f) < 1e-5f);
    CHECK(bribeCost(0.0f) == 1000);
    CHECK(bribeCost(0.65f) == 675);
    CHECK(bribeCost(-1.0f) == 1500);
    CHECK(bribeCost(1.0f) == 500);

    db.applyEvent(rep, "missing_grp", "object_destruction");
    db.applyEvent(rep, "li_p_grp", "no_such_event");

    Db empty = parseIni("", "", "", "", "");
    CHECK(empty.factions.empty());
    CHECK(empty.baseFactionFor("x").empty());
    return failures == 0 ? 0 : 1;
}
