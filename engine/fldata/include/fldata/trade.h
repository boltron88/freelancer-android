#pragma once

// Commodity market, player credits/cargo and local save persistence.
// Pure data rules so they can be unit-tested without Vulkan or Android.

#include <map>
#include <string>
#include <vector>

#include "fldata/mission.h"

namespace fldata {
class Vfs;
}

namespace fldata::trade {

struct Commodity {
    std::string nickname;
    std::string nameId;  // goods.ini msg_id_prefix (text itself lives in retail DLL)
    int idsName = 0;     // goods.ini ids_name global resource id
    int idsInfo = 0;     // goods.ini ids_info global resource id
    int basePrice = 0;   // goods.ini price
    int price = 0;       // rounded basePrice * MarketGood multiplier at this base
    int minStock = 0;
    int maxStock = 0;
    bool baseSells = false;  // player can buy from base (MarketGood sell flag 0)
    bool baseBuys = false;   // player can sell to base (MarketGood sell flag 1)
    float multiplier = 0.0f;
};

struct PlayerState {
    long long credits = 0;
    std::vector<std::pair<std::string, int>> cargo;  // good nickname, units
    std::string system;
    bool docked = false;
    std::string station;
    std::string homeSystem = "Li01";
    std::string homeStation = "Li01_08_base";
    int deaths = 0;
    float pos[3] = {0.0f, 0.0f, 0.0f};
    float yaw = 0.0f;
    float pitch = 0.0f;
    float hull = 0.0f;
    float shield = 0.0f;
    float audioVolume = 0.8f;
    bool audioMuted = false;
    std::string shipNick = "bw_fighter";
    std::string gunNick;
    std::string shieldNick;
    fldata::mission::State mission;
    // Campaign opening sequence: M01A objective stage 0..3, 4 = complete.
    std::string campaignMission = "M01A";
    int campaignStage = 0;
    std::string campaignObjective;
    std::string campaignActiveTriggers;
    std::string campaignPendingPopup;
    // faction nickname -> reputation in [-1, 1]
    std::map<std::string, float> reputation;
};

// Parses one [BaseGood] block from market_commodities.ini and joins its
// MarketGood entries with goods.ini [Good] nickname/price/msg_id_prefix.
bool parseMarket(const std::string& marketIni, const std::string& goodsIni,
                 const std::string& baseNick, std::vector<Commodity>& out,
                 std::string* error = nullptr);
bool loadMarket(Vfs& vfs, const std::string& baseNick, std::vector<Commodity>& out,
                std::string* error = nullptr);

// Real new-game starting money from DATA/CHARACTERS/newcharacter.ini ([Package] money).
int parseStartingCredits(const std::string& newCharacterIni);
int loadStartingCredits(Vfs& vfs);

// Cargo hold units from DATA/SHIPS/shiparch.ini [Ship] hold_size.
int parseCargoCapacity(const std::string& shiparchIni, const std::string& shipNick);
int loadCargoCapacity(Vfs& vfs, const std::string& shipNick);

int cargoUsed(const PlayerState& s);
int cargoQty(const PlayerState& s, const std::string& good);
void addCargo(PlayerState& s, const std::string& good, int delta);

enum class TradeError {
    None,
    InvalidIndex,
    NotSoldHere,
    NotBoughtHere,
    InvalidQuantity,
    InsufficientCredits,
    CargoFull,
    NotEnoughCargo,
};

struct TradeResult {
    TradeError error = TradeError::None;
    long long delta = 0;  // negative credits change for buys, positive for sells
    int qty = 0;
};

// qty is units (1 per UI tap); price is the base's single market price.
TradeResult buy(PlayerState& s, const std::vector<Commodity>& market,
                int cargoCapacity, int index, int qty, float priceMultiplier = 1.0f);
TradeResult sell(PlayerState& s, const std::vector<Commodity>& market,
                 int index, int qty, float priceMultiplier = 1.0f);
const char* tradeErrorText(TradeError e);

// Death rules: lose all cargo and 10% of credits (rounded down); deaths incremented.
struct DeathPenalty {
    long long creditsLost = 0;
    int cargoUnitsLost = 0;
};
DeathPenalty applyDeathPenalty(PlayerState& s);

// Text save with version + FNV-1a checksum. parseSave is strict: any missing
// field, malformed number, wrong version or checksum mismatch fails.
std::string serializeSave(const PlayerState& s);
bool parseSave(const std::string& data, PlayerState& out);

}  // namespace fldata::trade
