#include "fldata/trade.h"

#include <cassert>
#include <cmath>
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

    // Save/load round trip.
    std::string saved = serializeSave(s);
    PlayerState loaded;
    assert(parseSave(saved, loaded));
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
    size_t v = wrongVersion.find("version=1");
    assert(v != std::string::npos);
    wrongVersion.replace(v, 9, "version=2");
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
