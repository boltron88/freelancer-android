#include "fldata/dealer.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cassert>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <string>

namespace {

void makeDirs(const std::string& path) {
    for (size_t pos = 1; pos <= path.size(); ++pos) {
        if (pos == path.size() || path[pos] == '/') {
            std::string part = path.substr(0, pos);
            if (!part.empty()) mkdir(part.c_str(), 0755);
        }
    }
}

void writeFile(const std::string& path, const std::string& data) {
    makeDirs(path.substr(0, path.find_last_of('/')));
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
}

void removeTree(const std::string& path) {
    struct stat st {};
    if (lstat(path.c_str(), &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        if (DIR* d = opendir(path.c_str())) {
            while (struct dirent* e = readdir(d)) {
                std::string name = e->d_name;
                if (name == "." || name == "..") continue;
                removeTree(path + "/" + name);
            }
            closedir(d);
        }
        rmdir(path.c_str());
    } else {
        unlink(path.c_str());
    }
}

}  // namespace

int main() {
    const char* tmpdir = std::getenv("TMPDIR");
    std::string tmpl = std::string(tmpdir && *tmpdir ? tmpdir : "/tmp") + "/fldlr_test_XXXXXX";
    char* made = mkdtemp(tmpl.data());
    assert(made);
    std::string root = made;

    writeFile(root + "/DATA/EQUIPMENT/market_ships.ini",
              "[BaseGood]\nbase = Li01_01_Base\n"
              "MarketGood = test_purchase, 0, -1, 0, 0, 1, 0.8\n"
              "[BaseGood]\nbase = Li01_06_base\n"
              "MarketGood = test_purchase, 0, -1, 0, 0, 1, 0.8\n");
    writeFile(root + "/DATA/EQUIPMENT/market_misc.ini",
              "[BaseGood]\nbase = Li01_08_base\n"
              "MarketGood = test_gun, 0, -1, 0, 0, 1, 1.0\n"
              "MarketGood = test_shield, 0, -1, 0, 0, 1, 1.0\n"
              "MarketGood = test_thruster, 0, -1, 0, 0, 1, 1.0\n");
    writeFile(root + "/DATA/EQUIPMENT/goods.ini",
              "[Good]\nnickname = test_hull\ncategory = shiphull\nship = test_ship\nprice = 6000\n"
              "[Good]\nnickname = test_purchase\ncategory = ship\nhull = test_hull\n"
              "addon = test_shield, HpShield01\naddon = test_engine, HpEngine01\n");
    writeFile(root + "/DATA/EQUIPMENT/weapon_good.ini",
              "[Good]\nnickname = test_gun\ncategory = weapon\nprice = 900\n");
    writeFile(root + "/DATA/EQUIPMENT/st_good.ini",
              "[Good]\nnickname = test_shield\ncategory = shield\nprice = 1000\n");
    writeFile(root + "/DATA/EQUIPMENT/misc_good.ini",
              "[Good]\nnickname = test_thruster\ncategory = equipment\nprice = 500\n"
              "[Good]\nnickname = ge_s_repair_01\ncategory = equipment\nprice = 200\n");
    writeFile(root + "/DATA/EQUIPMENT/weapon_equip.ini",
              "[Gun]\nnickname = test_gun\nprojectile_archetype = test_ammo\n"
              "hp_gun_type = hp_gun_special_1\nrefire_delay = 0.12\n"
              "muzzle_velocity = 750\n"
              "[Munition]\nnickname = test_ammo\nhull_damage = 41.5\n"
              "lifetime = 0.7\n");
    writeFile(root + "/DATA/EQUIPMENT/st_equip.ini",
              "[ShieldGenerator]\nnickname = test_shield\nmax_capacity = 1124\n"
              "regeneration_rate = 45\n");
    writeFile(root + "/DATA/SHIPS/shiparch.ini",
              "[Ship]\nnickname = test_ship\nhold_size = 25\nhit_pts = 1800\n"
              "DA_archetype = ships\\test\\test_ship.cmp\n"
              "material_library = ships\\test\\test_ships.mat\n");

    fldata::Vfs vfs;
    assert(vfs.setRoot(root));
    std::string err;
    std::vector<fldata::dealer::ShipOffer> ships;
    assert(fldata::dealer::loadShipOffers(vfs, "Li01_01_base", ships, &err));
    assert(ships.size() == 1);
    assert(ships[0].shipNick == "test_ship");
    assert(ships[0].maxHull == 1800);
    assert(ships[0].holdSize == 25);
    assert(ships[0].price == 7000);  // hull 6000 + shield 1000
    assert(ships[0].shieldNick == "test_shield");
    assert(std::fabs(ships[0].shield.maxCapacity - 1124.0f) < 0.01f);
    assert(ships[0].modelPath == "ships\\test\\test_ship.cmp");

    std::vector<fldata::dealer::EquipOffer> equip;
    assert(fldata::dealer::loadEquipOffers(vfs, "Li01_08_base", equip, &err));
    assert(equip.size() == 2);
    assert(equip[0].nickname == "test_gun" && equip[0].price == 900);
    assert(equip[0].kind == fldata::dealer::EquipOffer::Kind::Gun);
    assert(std::fabs(equip[0].gun.damage - 41.5f) < 0.01f);
    assert(equip[1].nickname == "test_shield" && equip[1].price == 1000);
    assert(equip[1].kind == fldata::dealer::EquipOffer::Kind::Shield);

    ships.clear();
    err.clear();
    assert(fldata::dealer::loadShipOffers(vfs, "Li01_08_base", ships, &err));
    assert(ships.empty());  // the Manhattan alias is applied by the app layer

    fldata::dealer::EquipOffer gun;
    assert(fldata::dealer::loadGunByNick(vfs, "test_gun", gun, &err));
    assert(gun.kind == fldata::dealer::EquipOffer::Kind::Gun);
    fldata::dealer::EquipOffer shield;
    assert(fldata::dealer::loadShieldByNick(vfs, "test_shield", shield, &err));
    assert(shield.kind == fldata::dealer::EquipOffer::Kind::Shield);
    assert(fldata::dealer::loadRepairKitPrice(vfs, 0) == 200);
    assert(fldata::dealer::loadShipHullPrice(vfs, "test_ship", 0) == 6000);
    assert(fldata::dealer::loadShipHullPrice(vfs, "missing_ship", 0) == 0);

    fldata::npc::ShieldSpec stockShield;
    assert(fldata::dealer::loadShipStockShield(vfs, "test_ship", stockShield));
    assert(stockShield.nickname == "test_shield");
    assert(std::fabs(stockShield.maxCapacity - 1124.0f) < 0.01f);

    assert(fldata::dealer::shipTradeInValue(6000) == 3000);
    assert(fldata::dealer::shipPurchaseCost(7000, 3000) == 4000);
    assert(fldata::dealer::shipPurchaseCost(1000, 3000) == 0);
    assert(fldata::dealer::equipSellValue(900) == 450);
    assert(fldata::dealer::repairKitCount(0, 0) == 0);
    assert(fldata::dealer::repairKitCount(250, 100) == 4);
    assert(fldata::dealer::repairKitCount(100, 0) == 1);

    removeTree(root);
    return 0;
}
