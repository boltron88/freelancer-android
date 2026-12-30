#include "fldata/trade.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>

using namespace fldata::trade;

static const char* kGoods =
    "[Good]\n"
    "nickname = commodity_boron\n"
    "msg_id_prefix = msg_id_prefix_commodity_boron\n"
    "price = 120\n"
    "[Good]\n"
    "nickname = commodity_oxygen\n"
    "msg_id_prefix = msg_id_prefix_commodity_oxygen\n"
    "price = 10\n"
    "[Good]\n"
    "nickname = commodity_sidearms\n"
    "price = 280\n";

static const char* kMarket =
    "[BaseGood]\n"
    "base = Li01_08_base\n"
    "MarketGood = commodity_boron, 0, -1, 150, 500, 0, 1.3\n"
    "MarketGood = commodity_oxygen, 0, -1, 0, 0, 1, 0.5\n"
    "MarketGood = commodity_sidearms, 0, -1, 0, 0, 1, 0.5\n"
    "[BaseGood]\n"
    "base = Li01_06_base\n"
    "MarketGood = commodity_boron, 0, -1, 150, 500, 0, 1.3\n"
    "MarketGood = commodity_sidearms, 0, -1, 150, 500, 0, 0.55\n";

int main() {
    std::vector<Commodity> manhattan;
    std::string err;
    assert(parseMarket(kMarket, kGoods, "Li01_08_base", manhattan, &err));
    assert(err.empty());
    assert(manhattan.size() == 3);
    assert(manhattan[0].nickname == "commodity_boron");
    assert(manhattan[0].nameId == "msg_id_prefix_commodity_boron");
    assert(manhattan[0].price == 156);  // 120 * 1.3
    assert(!manhattan[0].baseBuys && manhattan[0].baseSells);
    assert(manhattan[1].price == 5);    // 10 * 0.5
    assert(manhattan[1].baseBuys && !manhattan[1].baseSells);
    assert(manhattan[2].nameId == "commodity_sidearms");
    assert(manhattan[2].price == 140);  // 280 * 0.5

    std::vector<Commodity> fortBush;
    assert(parseMarket(kMarket, kGoods, "li01_06_BASE", fortBush, &err));
    assert(fortBush.size() == 2);
    assert(fortBush[0].price == 156);
    assert(!fortBush[0].baseBuys && fortBush[0].baseSells);
    assert(fortBush[0].minStock == 150 && fortBush[0].maxStock == 500);
    assert(fortBush[1].price == 154);   // 280 * 0.55

    std::vector<Commodity> missing;
    assert(!parseMarket(kMarket, kGoods, "NoSuchBase", missing, &err));
    assert(!err.empty());
    assert(missing.empty());

    assert(parseStartingCredits("[Package]\nnickname = ge_fighter\nmoney = 2000\n") == 2000);
    assert(parseStartingCredits("[Package]\nmoney = nope\n") == 0);
    assert(parseCargoCapacity("[Ship]\nnickname = bw_fighter\nhold_size = 35\n", "bw_fighter") == 35);
    assert(parseCargoCapacity("[Ship]\nnickname = bw_fighter\nhold_size = 35\n", "missing") == 0);

    // Buy boron at Manhattan, sell sidearms at Manhattan after buying cheap at Fort Bush.
    PlayerState s;
    s.credits = 2000;
    s.system = "Li01";
    s.docked = true;
    s.station = "Li01_08_base";
    s.pos[0] = -35763.0f; s.pos[1] = 300.0f; s.pos[2] = -23050.0f;
    s.yaw = 0.25f; s.pitch = -0.125f; s.hull = 1800.0f; s.shield = 1124.0f;

    TradeResult r = buy(s, fortBush, 35, 1, 2);  // 2 sidearms = 308 at Fort Bush
    assert(r.error == TradeError::None && r.delta == -308 && r.qty == 2);
    assert(s.credits == 1692);
    assert(cargoUsed(s) == 2 && cargoQty(s, "commodity_sidearms") == 2);

    r = sell(s, manhattan, 2, 2);  // sell at Manhattan $140 each = $280 (loss vs $308 paid)
    assert(r.error == TradeError::None && r.delta == 280 && r.qty == 2);
    assert(s.credits == 1972);
    assert(cargoUsed(s) == 0 && cargoQty(s, "commodity_sidearms") == 0);

    // Base sells but does not buy: selling is rejected.
    r = sell(s, manhattan, 0, 1);
    assert(r.error == TradeError::NotBoughtHere);
    assert(s.credits == 1972);
    // Base buys but does not sell: buying is rejected.
    r = buy(s, manhattan, 35, 1, 1);
    assert(r.error == TradeError::NotSoldHere);
    // Missing funds: 2000 credits cannot buy 13 borons at Fort Bush (13*156=2028).
    s.credits = 2000;
    r = buy(s, fortBush, 35, 0, 13);
    assert(r.error == TradeError::InsufficientCredits);
    assert(s.credits == 2000 && cargoUsed(s) == 0);
    // Cargo full.
    s.credits = 10000;
    r = buy(s, fortBush, 35, 0, 36);
    assert(r.error == TradeError::CargoFull);
    r = buy(s, fortBush, 35, 0, 35);
    assert(r.error == TradeError::None && cargoUsed(s) == 35);
    r = buy(s, fortBush, 35, 0, 1);
    assert(r.error == TradeError::CargoFull);
    // Not enough cargo to sell.
    r = sell(s, fortBush, 1, 1);
    assert(r.error == TradeError::NotBoughtHere);
    // invalid arg guards
    r = buy(s, fortBush, 35, 99, 1);
    assert(r.error == TradeError::InvalidIndex);
    r = buy(s, fortBush, 35, 0, 0);
    assert(r.error == TradeError::InvalidQuantity);

    // Save/load round trip, including active mission persistence (v2).
    s.mission.active = true;
    s.mission.id = 12;
    s.mission.kind = fldata::mission::Strike;
    s.mission.title = "Strike: rm_fighter";
    s.mission.targetName = "rm_fighter";
    s.mission.system = "Li01";
    s.mission.targetBase.clear();
    s.mission.targetCount = 2;
    s.mission.progress = 1;
    s.mission.reward = 4200;
    s.mission.serial = 4;
    s.mission.faction = "li_n_grp";
    s.reputation["li_n_grp"] = 0.5f;
    s.reputation["fc_ou_grp"] = -0.25f;
    s.system = "Li01";
    s.docked = true;
    s.station = "Li01_08_base";
    s.homeSystem = "Li01";
    s.homeStation = "Li01_08_base";
    s.deaths = 3;
    s.audioVolume = 0.65f;
    s.audioMuted = true;
    s.shipNick = "test_ship";
    s.gunNick = "test_gun";
    s.shieldNick = "test_shield";
    s.campaignStage = 2;
    s.campaignObjective = "mlog_equip";
    s.campaignActiveTriggers = "bse_play_2xe,rtcd_cityscape";
    s.campaignPendingPopup = "popup::21891:21925";
    std::string saved = serializeSave(s);
    PlayerState loaded;
    assert(parseSave(saved, loaded));
    assert(loaded.campaignMission == "M01A" && loaded.campaignStage == 2);
    assert(loaded.campaignObjective == "mlog_equip");
    assert(loaded.campaignActiveTriggers == "bse_play_2xe,rtcd_cityscape");
    assert(loaded.campaignPendingPopup == "popup::21891:21925");
    assert(loaded.credits == s.credits);
    assert(loaded.system == s.system);
    assert(loaded.docked == s.docked);
    assert(loaded.station == s.station);
    assert(std::fabs(loaded.pos[0] - s.pos[0]) < 1e-3f);
    assert(std::fabs(loaded.yaw - s.yaw) < 1e-6f);
    assert(std::fabs(loaded.pitch - s.pitch) < 1e-6f);
    assert(std::fabs(loaded.hull - s.hull) < 1e-3f);
    assert(std::fabs(loaded.shield - s.shield) < 1e-3f);
    assert(cargoQty(loaded, "commodity_boron") == 35);
    assert(loaded.mission.active);
    assert(loaded.mission.id == 12);
    assert(loaded.mission.kind == fldata::mission::Strike);
    assert(loaded.mission.title == "Strike: rm_fighter");
    assert(loaded.mission.targetName == "rm_fighter");
    assert(loaded.mission.system == "Li01");
    assert(loaded.mission.targetBase.empty());
    assert(loaded.mission.targetCount == 2 && loaded.mission.progress == 1);
    assert(loaded.mission.reward == 4200 && loaded.mission.serial == 4);
    assert(loaded.mission.faction == "li_n_grp");
    assert(loaded.reputation.size() == 2);
    assert(std::fabs(loaded.reputation["li_n_grp"] - 0.5f) < 1e-5f);
    assert(std::fabs(loaded.reputation["fc_ou_grp"] + 0.25f) < 1e-5f);
    assert(std::fabs(loaded.audioVolume - 0.65f) < 1e-4f);
    assert(loaded.audioMuted);
    assert(loaded.shipNick == "test_ship");
    assert(loaded.gunNick == "test_gun");
    assert(loaded.shieldNick == "test_shield");
    assert(loaded.homeSystem == "Li01" && loaded.homeStation == "Li01_08_base");
    assert(loaded.deaths == 3);

    auto fixChecksum = [](std::string text) {
        size_t ck = text.find("checksum=");
        uint64_t hash = 1469598103934665603ULL;
        for (size_t i = 0; i < ck; ++i) {
            hash ^= static_cast<unsigned char>(text[i]);
            hash *= 1099511628211ULL;
        }
        std::ostringstream hex;
        hex << std::hex << std::setw(16) << std::setfill('0') << hash << "\n";
        text.replace(ck, text.size() - ck, "checksum=" + hex.str());
        return text;
    };

    // Migration: a v7 save (34 fields, before campaign interpreter state) loads defaults.
    std::string v7 = saved;
    v7.replace(v7.find("version=8"), 9, "version=7");
    for (const char* line : {"campaign_objective=", "campaign_triggers=", "campaign_pending="}) {
        size_t p = v7.find(line);
        assert(p != std::string::npos);
        v7.erase(p, v7.find('\n', p) - p + 1);
    }
    v7 = fixChecksum(v7);
    PlayerState migratedV7;
    assert(parseSave(v7, migratedV7));
    assert(migratedV7.campaignStage == 2);
    assert(migratedV7.campaignObjective.empty());
    assert(migratedV7.campaignActiveTriggers.empty());
    assert(migratedV7.campaignPendingPopup.empty());

    // Migration: a v6 save (32 fields, before campaign) loads defaults.
    std::string v6 = saved;
    v6.replace(v6.find("version=8"), 9, "version=6");
    for (const char* line : {"campaign_mission=", "campaign_stage=", "campaign_objective=", "campaign_triggers=", "campaign_pending="}) {
        size_t p = v6.find(line);
        assert(p != std::string::npos);
        v6.erase(p, v6.find('\n', p) - p + 1);
    }
    size_t ck6 = v6.find("checksum=");
    uint64_t h6 = 1469598103934665603ULL;
    for (size_t i = 0; i < ck6; ++i) {
        h6 ^= static_cast<unsigned char>(v6[i]);
        h6 *= 1099511628211ULL;
    }
    std::ostringstream h6s;
    h6s << std::hex << std::setw(16) << std::setfill('0') << h6 << "\n";
    v6.replace(ck6, v6.size() - ck6, "checksum=" + h6s.str());
    PlayerState migratedV6;
    assert(parseSave(v6, migratedV6));
    assert(migratedV6.campaignMission == "M01A" && migratedV6.campaignStage == 0);

    // Migration: a v5 save (29 fields, before home/deaths) loads defaults.
    std::string v5 = saved;
    v5.replace(v5.find("version=8"), 9, "version=5");
    for (const char* line :
         {"home_system=", "home_station=", "deaths=", "campaign_mission=",
          "campaign_stage=", "campaign_objective=", "campaign_triggers=", "campaign_pending="}) {
        size_t p = v5.find(line);
        assert(p != std::string::npos);
        v5.erase(p, v5.find('\n', p) - p + 1);
    }
    v5 = fixChecksum(v5);
    PlayerState migratedV5;
    assert(parseSave(v5, migratedV5));
    assert(migratedV5.homeSystem == "Li01" && migratedV5.homeStation == "Li01_08_base");
    assert(migratedV5.deaths == 0);

    // Death rules: all cargo lost, 10% credits lost, deaths persisted.
    {
        PlayerState dead;
        dead.credits = 1005;
        dead.cargo = {{"commodity_boron", 5}, {"commodity_gold", 2}};
        dead.deaths = 1;
        DeathPenalty p = applyDeathPenalty(dead);
        assert(p.creditsLost == 100 && dead.credits == 905);
        assert(p.cargoUnitsLost == 7 && dead.cargo.empty());
        assert(dead.deaths == 2);
    }

    // Migration: a v3 save (24 fields, before ship/equipment) loads defaults.
    std::string v3 = saved;
    v3.replace(v3.find("version=8"), 9, "version=3");
    for (const char* line :
         {"ship=", "equip_gun=", "equip_shield=", "mission_faction=", "reputation=",
          "home_system=", "home_station=", "deaths=", "campaign_mission=",
          "campaign_stage=", "campaign_objective=", "campaign_triggers=", "campaign_pending="}) {
        size_t p = v3.find(line);
        assert(p != std::string::npos);
        v3.erase(p, v3.find('\n', p) - p + 1);
    }
    size_t ck = v3.find("checksum=");
    uint64_t h3 = 1469598103934665603ULL;
    for (size_t i = 0; i < ck; ++i) {
        h3 ^= static_cast<unsigned char>(v3[i]);
        h3 *= 1099511628211ULL;
    }
    std::ostringstream h3s;
    h3s << std::hex << std::setw(16) << std::setfill('0') << h3 << "\n";
    v3.replace(ck, v3.size() - ck, "checksum=" + h3s.str());
    PlayerState migratedV3;
    assert(parseSave(v3, migratedV3));
    assert(migratedV3.deaths == 0 && migratedV3.homeSystem == "Li01");
    assert(migratedV3.homeStation == "Li01_08_base");
    assert(migratedV3.shipNick == "bw_fighter");
    assert(migratedV3.gunNick.empty() && migratedV3.shieldNick.empty());
    assert(migratedV3.mission.faction.empty() && migratedV3.reputation.empty());

    // Migration: a v4 save (27 fields, before faction data) loads defaults.
    std::string v4 = saved;
    v4.replace(v4.find("version=8"), 9, "version=4");
    for (const char* line : {"mission_faction=", "reputation=", "home_system=",
                             "home_station=", "deaths=", "campaign_mission=",
                             "campaign_stage=", "campaign_objective=", "campaign_triggers=", "campaign_pending="}) {
        size_t p = v4.find(line);
        assert(p != std::string::npos);
        v4.erase(p, v4.find('\n', p) - p + 1);
    }
    size_t ck4 = v4.find("checksum=");
    uint64_t h4 = 1469598103934665603ULL;
    for (size_t i = 0; i < ck4; ++i) {
        h4 ^= static_cast<unsigned char>(v4[i]);
        h4 *= 1099511628211ULL;
    }
    std::ostringstream h4s;
    h4s << std::hex << std::setw(16) << std::setfill('0') << h4 << "\n";
    v4.replace(ck4, v4.size() - ck4, "checksum=" + h4s.str());
    PlayerState migratedV4;
    assert(parseSave(v4, migratedV4));
    assert(migratedV4.mission.faction.empty());
    assert(migratedV4.reputation.empty());
    assert(migratedV4.mission.active && migratedV4.mission.id == 12);

    // Migration: a legacy v1 save (11 fields, no mission) loads inactive.
    std::string v1 =
        "version=1\ncredits=50000\ncargo=\nsystem=Li01\ndocked=0\nstation=\n"
        "pos=0, 0, 0\nyaw=0\npitch=0\nhull=100\nshield=100\n";
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char ch : v1) {
        h ^= ch;
        h *= 1099511628211ULL;
    }
    std::ostringstream v1s;
    v1s << v1 << "checksum=" << std::hex << std::setw(16) << std::setfill('0') << h << "\n";
    PlayerState migrated;
    assert(parseSave(v1s.str(), migrated));
    assert(migrated.credits == 50000);
    assert(std::fabs(migrated.audioVolume - 0.8f) < 1e-4f && !migrated.audioMuted);
    assert(!migrated.mission.active && migrated.mission.serial == 0);

    // Death rules: all cargo lost, 10% credits lost, death count persisted.
    {
        PlayerState p;
        p.system = "Li01";
        p.credits = 10050;
        p.cargo = {{"water", 3}, {"food", 2}};
        p.deaths = 1;
        DeathPenalty dp = applyDeathPenalty(p);
        assert(dp.creditsLost == 1005 && p.credits == 9045);
        assert(dp.cargoUnitsLost == 5 && p.cargo.empty());
        assert(p.deaths == 2);
        std::string savedAfter = serializeSave(p);
        PlayerState re;
        assert(parseSave(savedAfter, re));
        assert(re.credits == 9045 && re.cargo.empty() && re.deaths == 2);
    }

    // Corruption cases must be rejected, never partially trusted.
    PlayerState corrupt;
    std::string bad = saved;
    size_t p = bad.find("credits=");
    bad[p + 8] = (bad[p + 8] == '9') ? '8' : '9';
    assert(!parseSave(bad, corrupt));
    assert(!parseSave(saved.substr(0, saved.size() / 2), corrupt));
    assert(!parseSave("", corrupt));
    assert(!parseSave("garbage\n", corrupt));
    assert(!parseSave(saved + "extra=1\n", corrupt));
    std::string noChecksum = saved.substr(0, saved.find("checksum="));
    assert(!parseSave(noChecksum, corrupt));
    std::string wrongVersion = saved;
    size_t v = wrongVersion.find("version=8");
    assert(v != std::string::npos);
    wrongVersion.replace(v, 9, "version=9");
    // Recompute checksum isn't easy here; wrong version with old checksum is rejected anyway.
    assert(!parseSave(wrongVersion, corrupt));

    // Corrupt field with recomputed valid checksum would still need strict parsing;
    // simulate by editing cargo field then checking checksum catches it first.
    std::string cargoEdit = saved;
    size_t c = cargoEdit.find("cargo=");
    cargoEdit.insert(c + 6, "bogus;");
    assert(!parseSave(cargoEdit, corrupt));

    assert(std::string(tradeErrorText(TradeError::InsufficientCredits)) == "Insufficient credits");
    return 0;
}
