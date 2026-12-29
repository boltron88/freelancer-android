#pragma once

#include "fldata/npc.h"
#include "fldata/vfs.h"

#include <string>
#include <vector>

namespace fldata::dealer {

struct ShipOffer {
    std::string package;
    std::string shipNick;
    std::string modelPath;
    std::string materialLib;
    std::string shieldNick;
    int idsName = 0;      // shiparch.ini ids_name global resource id
    int idsInfo = 0;      // shiparch.ini ids_info global resource id
    int price = 0;        // hull + priced package addons (goods.ini)
    int holdSize = 0;     // shiparch hold_size
    int maxHull = 0;      // shiparch hit_pts
    npc::ShieldSpec shield;
};

struct EquipOffer {
    enum class Kind { Gun, Shield };
    Kind kind = Kind::Gun;
    std::string nickname;
    int idsName = 0;      // goods file ids_name global resource id
    int idsInfo = 0;      // goods file ids_info global resource id
    int price = 0;
    npc::WeaponSpec gun;
    npc::ShieldSpec shield;
    std::string slot;     // hp_gun_type for guns
};

// Loads ship dealer packages for a base from market_ships.ini, goods.ini,
// shiparch.ini and the equipment goods price files.
bool loadShipOffers(Vfs& vfs, const std::string& base, std::vector<ShipOffer>& out,
                    std::string* error = nullptr);

// Resolves one shiparch ship by nickname (used for saved/new-game state).
bool loadShipByNick(Vfs& vfs, const std::string& shipNick, ShipOffer& out,
                    std::string* error = nullptr);

// Loads primary guns and shields sold at a base from market_misc.ini and
// weapon_equip.ini / st_equip.ini / weapon_good.ini / st_good.ini.
bool loadEquipOffers(Vfs& vfs, const std::string& base, std::vector<EquipOffer>& out,
                     std::string* error = nullptr);

bool loadGunByNick(Vfs& vfs, const std::string& nickname, EquipOffer& out,
                   std::string* error = nullptr);
bool loadShieldByNick(Vfs& vfs, const std::string& nickname, EquipOffer& out,
                      std::string* error = nullptr);

// Stock shield carry in the ship's goods.ini package (used after selling a shield).
bool loadShipStockShield(Vfs& vfs, const std::string& shipNick, npc::ShieldSpec& out);

// Price of the hull good for a shiparch nickname (goods.ini shiphull entries).
int loadShipHullPrice(Vfs& vfs, const std::string& shipNick, int fallback = 0);

// Price of the retail nanobot repair kit (misc_good.ini ge_s_repair_01).
int loadRepairKitPrice(Vfs& vfs, int fallback = 200);

// Trade-in is 50% of the current ship's hull price, capped at the new ship price.
int shipTradeInValue(int currentHullPrice);
int shipPurchaseCost(int listPrice, int tradeIn);
// Equipment buy-back is 50% of the base list price.
int equipSellValue(int listPrice);
// One repair kit restores 100 combined hull+shield points; partial kits round up.
int repairKitCount(float missingHull, float missingShield);

}  // namespace fldata::dealer
