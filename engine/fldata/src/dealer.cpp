#include "fldata/dealer.h"

#include "fldata/ini.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string_view>
#include <unordered_map>

namespace fldata::dealer {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(std::string_view v) {
    size_t a = 0, b = v.size();
    while (a < b && std::isspace(static_cast<unsigned char>(v[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(v[b - 1]))) --b;
    return std::string(v.substr(a, b - a));
}

std::string firstComma(std::string_view v) {
    size_t comma = v.find(',');
    return trim(v.substr(0, comma));
}

std::string getString(const IniSection* s, std::string_view key, std::string fallback = {}) {
    if (!s) return fallback;
    const std::string want = lower(std::string(key));
    for (const IniEntry& e : s->entries) {
        if (lower(e.key) == want) return trim(e.value);
    }
    return fallback;
}

bool getFloat(const IniSection* s, std::string_view key, float& out) {
    std::string v = getString(s, key);
    if (v.empty()) return false;
    char* end = nullptr;
    out = std::strtof(v.c_str(), &end);
    return end && end != v.c_str();
}

bool getInt(const IniSection* s, std::string_view key, int& out) {
    float f = 0.0f;
    if (!getFloat(s, key, f)) return false;
    out = static_cast<int>(f);
    return true;
}

const IniSection* findNick(const IniDocument& doc, std::string_view nick) {
    const std::string want = lower(std::string(nick));
    for (const IniSection& s : doc.sections()) {
        if (lower(getString(&s, "nickname")) == want) return &s;
    }
    return nullptr;
}

bool readDoc(Vfs& vfs, const char* path, IniDocument& out, std::string* error) {
    std::string bytes;
    if (!vfs.readFile(path, bytes, error)) return false;
    out = IniDocument::parse(bytes);
    return true;
}

bool loadPriceDocs(Vfs& vfs, std::vector<IniDocument>& docs, std::string* error) {
    static const char* kFiles[] = {
        "DATA/EQUIPMENT/goods.ini",
        "DATA/EQUIPMENT/weapon_good.ini",
        "DATA/EQUIPMENT/st_good.ini",
        "DATA/EQUIPMENT/misc_good.ini",
    };
    docs.reserve(4);
    for (const char* path : kFiles) {
        IniDocument doc;
        if (!readDoc(vfs, path, doc, error)) return false;
        docs.push_back(std::move(doc));
    }
    return true;
}

int priceFromDocs(const std::vector<IniDocument>& docs, std::string_view nick) {
    for (const IniDocument& doc : docs) {
        const IniSection* s = findNick(doc, nick);
        if (!s) continue;
        int price = 0;
        if (getInt(s, "price", price)) return price;
    }
    return 0;
}

bool resolveShield(const IniDocument& shieldDoc, std::string_view nick, npc::ShieldSpec& out) {
    const IniSection* s = findNick(shieldDoc, nick);
    if (!s) return false;
    out = npc::ShieldSpec{};
    out.nickname = std::string(nick);
    if (!getFloat(s, "max_capacity", out.maxCapacity)) return false;
    (void)getFloat(s, "regeneration_rate", out.regenRate);
    return true;
}

bool marketGoods(Vfs& vfs, const char* file, const std::string& base,
                 std::vector<std::string>& out, std::string* error) {
    IniDocument doc;
    if (!readDoc(vfs, file, doc, error)) return false;
    const std::string wantBase = lower(base);
    for (const IniSection& s : doc.sections()) {
        if (lower(s.name) != "basegood") continue;
        if (lower(getString(&s, "base")) != wantBase) continue;
        for (const IniEntry& e : s.entries) {
            if (lower(e.key) != "marketgood") continue;
            std::string nick = firstComma(e.value);
            if (nick.empty()) continue;
            if (std::find_if(out.begin(), out.end(), [&](const std::string& x) {
                    return lower(x) == lower(nick);
                }) == out.end()) {
                out.push_back(nick);
            }
        }
    }
    return true;
}

bool resolveGun(const IniDocument& weaponDoc, const IniDocument& weaponGoodDoc,
                std::string_view nick, EquipOffer& out) {
    const IniSection* gun = findNick(weaponDoc, nick);
    if (!gun || lower(gun->name) != "gun") return false;
    npc::WeaponSpec w;
    w.nickname = std::string(nick);
    w.projectileNickname = getString(gun, "projectile_archetype");
    if (!getFloat(gun, "refire_delay", w.refireDelay) ||
        !getFloat(gun, "muzzle_velocity", w.muzzleVelocity) ||
        w.projectileNickname.empty()) {
        return false;
    }
    const IniSection* mun = findNick(weaponDoc, w.projectileNickname);
    if (!mun || !getFloat(mun, "hull_damage", w.damage) ||
        !getFloat(mun, "lifetime", w.lifetime)) {
        return false;
    }
    w.weaponType = getString(mun, "weapon_type");
    const IniSection* good = findNick(weaponGoodDoc, nick);
    int price = 0;
    if (!good || !getInt(good, "price", price)) return false;
    out.kind = EquipOffer::Kind::Gun;
    out.nickname = std::string(nick);
    getInt(good, "ids_name", out.idsName);
    getInt(good, "ids_info", out.idsInfo);
    out.price = price;
    out.gun = w;
    out.slot = getString(gun, "hp_gun_type");
    return true;
}

bool resolveShieldOffer(const IniDocument& shieldDoc, const IniDocument& shieldGoodDoc,
                        std::string_view nick, EquipOffer& out) {
    npc::ShieldSpec sh;
    if (!resolveShield(shieldDoc, nick, sh)) return false;
    const IniSection* good = findNick(shieldGoodDoc, nick);
    int price = 0;
    if (!good || !getInt(good, "price", price)) return false;
    out.kind = EquipOffer::Kind::Shield;
    out.nickname = std::string(nick);
    getInt(good, "ids_name", out.idsName);
    getInt(good, "ids_info", out.idsInfo);
    out.price = price;
    out.shield = sh;
    return true;
}

}  // namespace

bool loadShipOffers(Vfs& vfs, const std::string& base, std::vector<ShipOffer>& out,
                    std::string* error) {
    out.clear();
    std::vector<std::string> packages;
    if (!marketGoods(vfs, "DATA/EQUIPMENT/market_ships.ini", base, packages, error)) {
        return false;
    }
    if (packages.empty()) return true;

    std::vector<IniDocument> goodsDocs;
    if (!loadPriceDocs(vfs, goodsDocs, error)) return false;
    const IniDocument& goodsDoc = goodsDocs[0];

    IniDocument shipDoc;
    if (!readDoc(vfs, "DATA/SHIPS/shiparch.ini", shipDoc, error)) return false;
    IniDocument shieldDoc;
    if (!readDoc(vfs, "DATA/EQUIPMENT/st_equip.ini", shieldDoc, error)) return false;

    for (const std::string& pkg : packages) {
        const IniSection* p = findNick(goodsDoc, pkg);
        if (!p) continue;
        const std::string hull = getString(p, "hull");
        if (hull.empty()) continue;
        const IniSection* hullGood = findNick(goodsDoc, hull);
        if (!hullGood) continue;
        const std::string shipNick = getString(hullGood, "ship");
        if (shipNick.empty()) continue;
        const IniSection* ship = findNick(shipDoc, shipNick);
        if (!ship) continue;

        ShipOffer offer;
        offer.package = pkg;
        offer.shipNick = shipNick;
        getInt(ship, "ids_name", offer.idsName);
        getInt(ship, "ids_info", offer.idsInfo);
        offer.modelPath = getString(ship, "DA_archetype");
        offer.materialLib = getString(ship, "material_library");
        offer.price = priceFromDocs(goodsDocs, hull);
        if (!getInt(ship, "hold_size", offer.holdSize) ||
            !getInt(ship, "hit_pts", offer.maxHull) || offer.modelPath.empty()) {
            continue;
        }
        for (const IniEntry& e : p->entries) {
            if (lower(e.key) != "addon") continue;
            const std::string addon = firstComma(e.value);
            if (addon.empty()) continue;
            offer.price += priceFromDocs(goodsDocs, addon);
            npc::ShieldSpec sh;
            if (offer.shieldNick.empty() && resolveShield(shieldDoc, addon, sh)) {
                offer.shieldNick = addon;
                offer.shield = sh;
            }
        }
        out.push_back(std::move(offer));
    }
    return true;
}

bool loadShipByNick(Vfs& vfs, const std::string& shipNick, ShipOffer& out,
                    std::string* error) {
    out = ShipOffer{};
    out.shipNick = shipNick;
    IniDocument shipDoc;
    if (!readDoc(vfs, "DATA/SHIPS/shiparch.ini", shipDoc, error)) return false;
    const IniSection* ship = findNick(shipDoc, shipNick);
    if (!ship) {
        if (error) *error = "missing shiparch entry " + shipNick;
        return false;
    }
    getInt(ship, "ids_name", out.idsName);
    getInt(ship, "ids_info", out.idsInfo);
    out.modelPath = getString(ship, "DA_archetype");
    out.materialLib = getString(ship, "material_library");
    if (out.modelPath.empty() || !getInt(ship, "hold_size", out.holdSize) ||
        !getInt(ship, "hit_pts", out.maxHull)) {
        if (error) *error = "incomplete shiparch entry " + shipNick;
        return false;
    }
    return true;
}

bool loadEquipOffers(Vfs& vfs, const std::string& base, std::vector<EquipOffer>& out,
                     std::string* error) {
    out.clear();
    std::vector<std::string> goods;
    if (!marketGoods(vfs, "DATA/EQUIPMENT/market_misc.ini", base, goods, error)) return false;
    if (goods.empty()) return true;

    IniDocument weaponDoc, shieldDoc, weaponGoodDoc, shieldGoodDoc;
    if (!readDoc(vfs, "DATA/EQUIPMENT/weapon_equip.ini", weaponDoc, error) ||
        !readDoc(vfs, "DATA/EQUIPMENT/st_equip.ini", shieldDoc, error) ||
        !readDoc(vfs, "DATA/EQUIPMENT/weapon_good.ini", weaponGoodDoc, error) ||
        !readDoc(vfs, "DATA/EQUIPMENT/st_good.ini", shieldGoodDoc, error)) {
        return false;
    }
    for (const std::string& nick : goods) {
        EquipOffer offer;
        if (resolveGun(weaponDoc, weaponGoodDoc, nick, offer)) {
            if (offer.slot.rfind("hp_gun_special", 0) == 0) out.push_back(std::move(offer));
            continue;
        }
        if (resolveShieldOffer(shieldDoc, shieldGoodDoc, nick, offer)) {
            if (offer.shield.maxCapacity > 0.0f) out.push_back(std::move(offer));
        }
    }
    return true;
}

bool loadGunByNick(Vfs& vfs, const std::string& nickname, EquipOffer& out,
                   std::string* error) {
    IniDocument weaponDoc, weaponGoodDoc;
    if (!readDoc(vfs, "DATA/EQUIPMENT/weapon_equip.ini", weaponDoc, error) ||
        !readDoc(vfs, "DATA/EQUIPMENT/weapon_good.ini", weaponGoodDoc, error)) {
        return false;
    }
    return resolveGun(weaponDoc, weaponGoodDoc, nickname, out);
}

bool loadShieldByNick(Vfs& vfs, const std::string& nickname, EquipOffer& out,
                      std::string* error) {
    IniDocument shieldDoc, shieldGoodDoc;
    if (!readDoc(vfs, "DATA/EQUIPMENT/st_equip.ini", shieldDoc, error) ||
        !readDoc(vfs, "DATA/EQUIPMENT/st_good.ini", shieldGoodDoc, error)) {
        return false;
    }
    return resolveShieldOffer(shieldDoc, shieldGoodDoc, nickname, out);
}

bool loadShipStockShield(Vfs& vfs, const std::string& shipNick, npc::ShieldSpec& out) {
    IniDocument goodsDoc, shieldDoc;
    if (!readDoc(vfs, "DATA/EQUIPMENT/goods.ini", goodsDoc, nullptr) ||
        !readDoc(vfs, "DATA/EQUIPMENT/st_equip.ini", shieldDoc, nullptr)) {
        return false;
    }
    const std::string want = lower(shipNick);
    for (const IniSection& s : goodsDoc.sections()) {
        if (lower(getString(&s, "category")) != "ship") continue;
        const IniSection* hullGood = findNick(goodsDoc, getString(&s, "hull"));
        if (!hullGood || lower(getString(hullGood, "ship")) != want) continue;
        for (const IniEntry& e : s.entries) {
            if (lower(e.key) != "addon") continue;
            if (resolveShield(shieldDoc, firstComma(e.value), out)) return true;
        }
    }
    return false;
}

int loadShipHullPrice(Vfs& vfs, const std::string& shipNick, int fallback) {
    IniDocument doc;
    if (!readDoc(vfs, "DATA/EQUIPMENT/goods.ini", doc, nullptr)) return fallback;
    const std::string want = lower(shipNick);
    for (const IniSection& s : doc.sections()) {
        if (lower(getString(&s, "category")) != "shiphull") continue;
        if (lower(getString(&s, "ship")) != want) continue;
        int price = 0;
        if (getInt(&s, "price", price)) return price;
    }
    return fallback;
}

int loadRepairKitPrice(Vfs& vfs, int fallback) {
    IniDocument doc;
    if (!readDoc(vfs, "DATA/EQUIPMENT/misc_good.ini", doc, nullptr)) return fallback;
    const IniSection* s = findNick(doc, "ge_s_repair_01");
    int price = fallback;
    return getInt(s, "price", price) ? price : fallback;
}

int shipTradeInValue(int currentHullPrice) {
    return currentHullPrice > 0 ? currentHullPrice / 2 : 0;
}

int shipPurchaseCost(int listPrice, int tradeIn) {
    const int net = listPrice - (tradeIn > 0 ? tradeIn : 0);
    return net > 0 ? net : 0;
}

int equipSellValue(int listPrice) {
    return listPrice > 0 ? listPrice / 2 : 0;
}

int repairKitCount(float missingHull, float missingShield) {
    const float missing = std::max(0.0f, missingHull) + std::max(0.0f, missingShield);
    return missing > 0.5f ? static_cast<int>(std::ceil(missing / 100.0f)) : 0;
}

}  // namespace fldata::dealer
