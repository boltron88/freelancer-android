#include "fldata/trade.h"

#include "fldata/ini.h"
#include "fldata/vfs.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <string_view>

namespace fldata::trade {
namespace {

std::string lower(std::string_view v) {
    std::string s(v);
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(std::string_view v) {
    size_t a = 0, b = v.size();
    while (a < b && std::isspace(static_cast<unsigned char>(v[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(v[b - 1]))) --b;
    return std::string(v.substr(a, b - a));
}

std::vector<std::string> split(std::string_view v, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        size_t p = v.find(sep, start);
        if (p == std::string_view::npos) {
            out.push_back(trim(v.substr(start)));
            break;
        }
        out.push_back(trim(v.substr(start, p - start)));
        start = p + 1;
    }
    return out;
}

bool parseInt(const std::string& s, long long& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    long long v = std::strtoll(s.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    out = v;
    return true;
}

bool parseFloat(const std::string& s, float& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    float v = std::strtof(s.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v)) return false;
    out = v;
    return true;
}

bool safeToken(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.'))
            return false;
    }
    return true;
}

uint64_t fnv1a(const std::string& data) {
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : data) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

struct GoodInfo {
    std::string nameId;
    int idsName = 0;
    int idsInfo = 0;
    int price = 0;
};

void loadGoods(const std::string& goodsIni,
               std::vector<std::pair<std::string, GoodInfo>>& out) {
    IniDocument doc = IniDocument::parse(goodsIni);
    for (const IniSection& sec : doc.sections()) {
        if (lower(sec.name) != "good") continue;
        std::string nick, msg, priceStr, idsNameStr, idsInfoStr;
        for (const IniEntry& e : sec.entries) {
            std::string k = lower(e.key);
            if (k == "nickname" && nick.empty()) nick = trim(e.value);
            else if (k == "msg_id_prefix" && msg.empty()) msg = trim(e.value);
            else if (k == "price" && priceStr.empty()) priceStr = trim(e.value);
            else if (k == "ids_name" && idsNameStr.empty()) idsNameStr = trim(e.value);
            else if (k == "ids_info" && idsInfoStr.empty()) idsInfoStr = trim(e.value);
        }
        long long price = 0, idsName = 0, idsInfo = 0;
        if (nick.empty() || !parseInt(priceStr, price) || price < 0) continue;
        parseInt(idsNameStr, idsName);
        parseInt(idsInfoStr, idsInfo);
        out.emplace_back(lower(nick), GoodInfo{msg.empty() ? nick : msg,
                                               static_cast<int>(idsName),
                                               static_cast<int>(idsInfo),
                                               static_cast<int>(price)});
    }
}

const GoodInfo* findGood(const std::vector<std::pair<std::string, GoodInfo>>& goods,
                         const std::string& nick) {
    std::string want = lower(nick);
    for (const auto& g : goods) {
        if (g.first == want) return &g.second;
    }
    return nullptr;
}

}  // namespace

bool parseMarket(const std::string& marketIni, const std::string& goodsIni,
                 const std::string& baseNick, std::vector<Commodity>& out,
                 std::string* error) {
    out.clear();
    std::vector<std::pair<std::string, GoodInfo>> goods;
    loadGoods(goodsIni, goods);

    IniDocument doc = IniDocument::parse(marketIni);
    std::string wantBase = lower(baseNick);
    const IniSection* matched = nullptr;
    for (const IniSection& sec : doc.sections()) {
        if (lower(sec.name) != "basegood") continue;
        for (const IniEntry& e : sec.entries) {
            if (lower(e.key) == "base" && lower(trim(e.value)) == wantBase) {
                matched = &sec;
                break;
            }
        }
        if (matched) break;
    }
    if (!matched) {
        if (error) *error = "base not in market_commodities.ini: " + baseNick;
        return false;
    }

    for (const IniEntry& e : matched->entries) {
        if (lower(e.key) != "marketgood") continue;
        std::vector<std::string> f = split(e.value, ',');
        if (f.size() < 7) continue;
        long long rank = 0, rep = 0, minStock = 0, maxStock = 0, flag = 0;
        float mult = 0.0f;
        if (!parseInt(f[1], rank) || !parseInt(f[2], rep) ||
            !parseInt(f[3], minStock) || !parseInt(f[4], maxStock) ||
            !parseInt(f[5], flag) || !parseFloat(f[6], mult)) {
            continue;
        }
        (void)rank;
        (void)rep;
        if (!safeToken(f[0]) || mult <= 0.0f) continue;
        const GoodInfo* info = findGood(goods, f[0]);
        if (!info) continue;
        Commodity c;
        c.nickname = f[0];
        c.nameId = info->nameId;
        c.idsName = info->idsName;
        c.idsInfo = info->idsInfo;
        c.basePrice = info->price;
        c.price = static_cast<int>(std::lround(static_cast<double>(info->price) * mult));
        if (c.price < 0) continue;
        c.minStock = static_cast<int>(minStock);
        c.maxStock = static_cast<int>(maxStock);
        c.multiplier = mult;
        c.baseSells = (flag == 0 && maxStock > 0);
        c.baseBuys = (flag == 1);
        out.push_back(std::move(c));
    }
    if (out.empty()) {
        if (error) *error = "no usable market entries for base: " + baseNick;
        return false;
    }
    return true;
}

bool loadMarket(Vfs& vfs, const std::string& baseNick, std::vector<Commodity>& out,
                std::string* error) {
    std::string marketIni, goodsIni;
    if (!vfs.readFile("DATA/EQUIPMENT/market_commodities.ini", marketIni, error) ||
        !vfs.readFile("DATA/EQUIPMENT/goods.ini", goodsIni, error)) {
        out.clear();
        return false;
    }
    return parseMarket(marketIni, goodsIni, baseNick, out, error);
}

int parseStartingCredits(const std::string& newCharacterIni) {
    IniDocument doc = IniDocument::parse(newCharacterIni);
    for (const IniSection& sec : doc.sections()) {
        if (lower(sec.name) != "package") continue;
        for (const IniEntry& e : sec.entries) {
            if (lower(e.key) != "money") continue;
            long long money = 0;
            if (parseInt(trim(e.value), money) && money > 0) return static_cast<int>(money);
        }
    }
    return 0;
}

int loadStartingCredits(Vfs& vfs) {
    std::string text;
    if (!vfs.readFile("DATA/CHARACTERS/newcharacter.ini", text)) return 0;
    return parseStartingCredits(text);
}

int parseCargoCapacity(const std::string& shiparchIni, const std::string& shipNick) {
    IniDocument doc = IniDocument::parse(shiparchIni);
    std::string want = lower(shipNick);
    for (const IniSection& sec : doc.sections()) {
        if (lower(sec.name) != "ship") continue;
        std::string nick;
        long long hold = 0;
        for (const IniEntry& e : sec.entries) {
            std::string k = lower(e.key);
            if (k == "nickname") nick = trim(e.value);
            else if (k == "hold_size") parseInt(trim(e.value), hold);
        }
        if (lower(nick) == want && hold > 0) return static_cast<int>(hold);
    }
    return 0;
}

int loadCargoCapacity(Vfs& vfs, const std::string& shipNick) {
    std::string text;
    if (!vfs.readFile("DATA/SHIPS/shiparch.ini", text)) return 0;
    return parseCargoCapacity(text, shipNick);
}

int cargoUsed(const PlayerState& s) {
    int n = 0;
    for (const auto& c : s.cargo) n += c.second;
    return n;
}

int cargoQty(const PlayerState& s, const std::string& good) {
    for (const auto& c : s.cargo) {
        if (c.first == good) return c.second;
    }
    return 0;
}

void addCargo(PlayerState& s, const std::string& good, int delta) {
    for (auto it = s.cargo.begin(); it != s.cargo.end(); ++it) {
        if (it->first != good) continue;
        it->second += delta;
        if (it->second <= 0) s.cargo.erase(it);
        return;
    }
    if (delta > 0) s.cargo.emplace_back(good, delta);
}

TradeResult buy(PlayerState& s, const std::vector<Commodity>& market,
                int cargoCapacity, int index, int qty, float priceMultiplier) {
    TradeResult r;
    r.qty = qty;
    if (index < 0 || index >= static_cast<int>(market.size())) {
        r.error = TradeError::InvalidIndex;
        return r;
    }
    const Commodity& c = market[static_cast<size_t>(index)];
    if (qty <= 0) {
        r.error = TradeError::InvalidQuantity;
        return r;
    }
    if (!c.baseSells) {
        r.error = TradeError::NotSoldHere;
        return r;
    }
    long long unit = std::llround(static_cast<double>(c.price) * priceMultiplier);
    if (unit < 0) unit = 0;
    long long cost = unit * qty;
    if (s.credits < cost) {
        r.error = TradeError::InsufficientCredits;
        return r;
    }
    if (cargoCapacity <= 0 || cargoUsed(s) + qty > cargoCapacity) {
        r.error = TradeError::CargoFull;
        return r;
    }
    s.credits -= cost;
    addCargo(s, c.nickname, qty);
    r.delta = -cost;
    return r;
}

TradeResult sell(PlayerState& s, const std::vector<Commodity>& market,
                 int index, int qty, float priceMultiplier) {
    TradeResult r;
    r.qty = qty;
    if (index < 0 || index >= static_cast<int>(market.size())) {
        r.error = TradeError::InvalidIndex;
        return r;
    }
    const Commodity& c = market[static_cast<size_t>(index)];
    if (qty <= 0) {
        r.error = TradeError::InvalidQuantity;
        return r;
    }
    if (!c.baseBuys) {
        r.error = TradeError::NotBoughtHere;
        return r;
    }
    if (cargoQty(s, c.nickname) < qty) {
        r.error = TradeError::NotEnoughCargo;
        return r;
    }
    long long unit = std::llround(static_cast<double>(c.price) * priceMultiplier);
    if (unit < 0) unit = 0;
    long long gain = unit * qty;
    s.credits += gain;
    addCargo(s, c.nickname, -qty);
    r.delta = gain;
    return r;
}

const char* tradeErrorText(TradeError e) {
    switch (e) {
        case TradeError::None: return "OK";
        case TradeError::InvalidIndex: return "Invalid commodity";
        case TradeError::NotSoldHere: return "Base does not sell this commodity";
        case TradeError::NotBoughtHere: return "Base does not buy this commodity";
        case TradeError::InvalidQuantity: return "Invalid quantity";
        case TradeError::InsufficientCredits: return "Insufficient credits";
        case TradeError::CargoFull: return "Cargo hold full";
        case TradeError::NotEnoughCargo: return "Not enough cargo";
    }
    return "Trade failed";
}

std::string serializeSave(const PlayerState& s) {
    std::ostringstream body;
    body << "version=8\n";
    body << "credits=" << s.credits << "\n";
    body << "cargo=";
    for (size_t i = 0; i < s.cargo.size(); ++i) {
        if (i) body << ';';
        body << s.cargo[i].first << ':' << s.cargo[i].second;
    }
    body << "\n";
    body << "system=" << s.system << "\n";
    body << "docked=" << (s.docked ? 1 : 0) << "\n";
    body << "station=" << (s.docked ? s.station : std::string()) << "\n";
    body << std::setprecision(9);
    body << "pos=" << s.pos[0] << ',' << s.pos[1] << ',' << s.pos[2] << "\n";
    body << "yaw=" << s.yaw << "\n";
    body << "pitch=" << s.pitch << "\n";
    body << "hull=" << s.hull << "\n";
    body << "shield=" << s.shield << "\n";
    const auto& m = s.mission;
    body << "mission_active=" << (m.active ? 1 : 0) << "\n";
    body << "mission_id=" << m.id << "\n";
    body << "mission_kind=" << m.kind << "\n";
    body << "mission_title=" << m.title << "\n";
    body << "mission_target=" << m.targetName << "\n";
    body << "mission_system=" << m.system << "\n";
    body << "mission_base=" << m.targetBase << "\n";
    body << "mission_count=" << m.targetCount << "\n";
    body << "mission_progress=" << m.progress << "\n";
    body << "mission_reward=" << m.reward << "\n";
    body << "mission_serial=" << m.serial << "\n";
    body << "mission_faction=" << m.faction << "\n";
    body << "audio_volume=" << s.audioVolume << "\n";
    body << "audio_muted=" << (s.audioMuted ? 1 : 0) << "\n";
    body << "ship=" << s.shipNick << "\n";
    body << "equip_gun=" << s.gunNick << "\n";
    body << "equip_shield=" << s.shieldNick << "\n";
    body << "reputation=";
    bool firstRep = true;
    for (const auto& [faction, rep] : s.reputation) {
        if (!firstRep) body << ';';
        firstRep = false;
        body << faction << ':' << rep;
    }
    body << "\n";
    body << "home_system=" << s.homeSystem << "\n";
    body << "home_station=" << s.homeStation << "\n";
    body << "deaths=" << s.deaths << "\n";
    body << "campaign_mission=" << s.campaignMission << "\n";
    body << "campaign_stage=" << s.campaignStage << "\n";
    body << "campaign_objective=" << s.campaignObjective << "\n";
    body << "campaign_triggers=" << s.campaignActiveTriggers << "\n";
    body << "campaign_pending=" << s.campaignPendingPopup << "\n";
    std::string prefix = body.str();
    std::ostringstream out;
    out << prefix << "checksum=" << std::hex << std::setw(16) << std::setfill('0')
        << fnv1a(prefix) << "\n";
    return out.str();
}

bool parseSave(const std::string& data, PlayerState& out) {
    // Locate checksum line and verify it covers the exact preceding bytes.
    const std::string marker = "checksum=";
    size_t ck = data.rfind(marker);
    if (ck == std::string::npos) return false;
    if (ck != 0 && data[ck - 1] != '\n') return false;
    size_t ckEnd = data.find('\n', ck);
    std::string ckValue;
    if (ckEnd == std::string::npos) {
        ckValue = trim(std::string_view(data).substr(ck + marker.size()));
    } else {
        ckValue = trim(std::string_view(data).substr(ck + marker.size(), ckEnd - ck - marker.size()));
        for (size_t i = ckEnd; i < data.size(); ++i) {
            if (data[i] != '\n' && data[i] != '\r' && data[i] != ' ' && data[i] != '\t')
                return false;
        }
    }
    if (ckValue.size() != 16) return false;
    uint64_t claimed = 0;
    for (char ch : ckValue) {
        claimed <<= 4;
        if (ch >= '0' && ch <= '9') claimed |= static_cast<unsigned>(ch - '0');
        else if (ch >= 'a' && ch <= 'f') claimed |= static_cast<unsigned>(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F') claimed |= static_cast<unsigned>(ch - 'A' + 10);
        else return false;
    }
    if (claimed != fnv1a(data.substr(0, ck))) return false;

    std::vector<std::pair<std::string, std::string>> fields;
    std::string prefix = data.substr(0, ck);
    size_t start = 0;
    while (start < prefix.size()) {
        size_t nl = prefix.find('\n', start);
        std::string line = nl == std::string::npos ? prefix.substr(start)
                                                    : prefix.substr(start, nl - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) {
            size_t eq = line.find('=');
            if (eq == std::string::npos || eq == 0) return false;
            size_t keyDot = line.find('=', eq + 1);
            if (keyDot != std::string::npos) return false;
            fields.emplace_back(trim(std::string_view(line).substr(0, eq)),
                                trim(std::string_view(line).substr(eq + 1)));
        }
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    auto get = [&](const std::string& key, std::string& val) {
        int count = 0;
        for (const auto& f : fields) {
            if (f.first == key) {
                val = f.second;
                ++count;
            }
        }
        return count == 1;
    };
    static const char* kKeys[] = {"version", "credits", "cargo", "system", "docked",
                                  "station", "pos", "yaw", "pitch", "hull", "shield"};
    std::vector<std::string> vals;
    vals.reserve(11);
    for (const char* k : kKeys) {
        std::string v;
        if (!get(k, v)) return false;
        vals.push_back(v);
    }
    const bool v8 = (vals[0] == "8");
    const bool v7 = (vals[0] == "7" || v8);
    const bool v6 = (vals[0] == "6" || v7);
    const bool v5 = (vals[0] == "5" || v6);
    const bool v4 = (vals[0] == "4" || v5);
    const bool v3 = (vals[0] == "3" || v4);
    const bool v2 = (vals[0] == "2" || v3);
    if (vals[0] != "1" && !v2) return false;
    if (fields.size() != (v8 ? 37u : (v7 ? 34u : (v6 ? 32u : (v5 ? 29u : (v4 ? 27u : (v3 ? 24u : (v2 ? 22u : 11u)))))))) return false;
    long long credits = 0;
    if (!parseInt(vals[1], credits) || credits < 0) return false;

    PlayerState s;
    s.credits = credits;
    if (!vals[2].empty()) {
        for (const std::string& item : split(vals[2], ';')) {
            size_t colon = item.find(':');
            if (colon == std::string::npos) return false;
            std::string good = item.substr(0, colon);
            std::string qtyStr = item.substr(colon + 1);
            long long qty = 0;
            if (!safeToken(good) || !parseInt(qtyStr, qty) || qty <= 0 ||
                qty > 1000000) {
                return false;
            }
            if (cargoQty(s, good) != 0) return false;
            s.cargo.emplace_back(good, static_cast<int>(qty));
        }
    }
    s.system = vals[3];
    if (!safeToken(s.system)) return false;
    if (vals[4] != "0" && vals[4] != "1") return false;
    s.docked = (vals[4] == "1");
    s.station = vals[5];
    if (s.docked) {
        if (!safeToken(s.station)) return false;
    } else if (!s.station.empty()) {
        return false;
    }
    std::vector<std::string> p = split(vals[6], ',');
    if (p.size() != 3) return false;
    for (int i = 0; i < 3; ++i) {
        if (!parseFloat(p[static_cast<size_t>(i)], s.pos[i])) return false;
    }
    if (!parseFloat(vals[7], s.yaw) || !parseFloat(vals[8], s.pitch) ||
        !parseFloat(vals[9], s.hull) || !parseFloat(vals[10], s.shield)) {
        return false;
    }
    if (s.hull < 0.0f || s.shield < 0.0f) return false;
    if (v2) {
        static const char* kMissionKeys[] = {
            "mission_active", "mission_id", "mission_kind", "mission_title",
            "mission_target", "mission_system", "mission_base", "mission_count",
            "mission_progress", "mission_reward", "mission_serial"};
        std::string v[11];
        for (int i = 0; i < 11; ++i) {
            if (!get(kMissionKeys[i], v[i])) return false;
        }
        auto missionToken = [](const std::string& t) {
            if (t.size() > 96) return false;
            for (char c : t) {
                if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' ||
                      c == '.'))
                    return false;
            }
            return true;
        };
        auto missionTitle = [](const std::string& t) {
            if (t.empty() || t.size() > 128) return false;
            for (char c : t) {
                if (!(std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == ':' ||
                      c == '-' || c == '_' || c == '.'))
                    return false;
            }
            return true;
        };
        auto& m = s.mission;
        if (v[0] != "0" && v[0] != "1") return false;
        m.active = (v[0] == "1");
        long long id = 0, kind = 0, count = 0, progress = 0, reward = 0, serial = 0;
        if (!parseInt(v[1], id) || !parseInt(v[2], kind) || !parseInt(v[7], count) ||
            !parseInt(v[8], progress) || !parseInt(v[9], reward) || !parseInt(v[10], serial)) {
            return false;
        }
        if (id < 0 || kind < 0 || kind > 2 || count < 0 || count > 100 || progress < 0 ||
            progress > count || reward < 0 || reward > 1000000000000LL || serial < 0) {
            return false;
        }
        m.id = static_cast<int>(id);
        m.kind = static_cast<int>(kind);
        m.targetCount = static_cast<int>(count);
        m.progress = static_cast<int>(progress);
        m.reward = reward;
        m.serial = static_cast<int>(serial);
        if (m.active) {
            if (!missionTitle(v[3]) || !missionToken(v[4]) || !missionToken(v[5]))
                return false;
            m.title = v[3];
            m.targetName = v[4];
            m.system = v[5];
            if (m.kind == fldata::mission::Courier) {
                if (!missionToken(v[6])) return false;
                m.targetBase = v[6];
            } else if (!v[6].empty()) {
                return false;
            }
            if (m.kind != fldata::mission::Courier && m.targetCount == 0) return false;
            if (m.kind == fldata::mission::Courier && m.targetCount != 0) return false;
        } else if (!v[3].empty() || !v[4].empty() || !v[5].empty() || !v[6].empty() ||
                   id != 0 || count != 0 || progress != 0 || reward != 0) {
            return false;
        }
    }
    if (v3) {
        std::string volStr, mutedStr;
        if (!get("audio_volume", volStr) || !get("audio_muted", mutedStr)) return false;
        float vol = 0.0f;
        if (!parseFloat(volStr, vol) || !(vol >= 0.0f && vol <= 1.0f)) return false;
        if (mutedStr != "0" && mutedStr != "1") return false;
        s.audioVolume = vol;
        s.audioMuted = (mutedStr == "1");
    }
    if (v4) {
        std::string ship, gun, shield;
        if (!get("ship", ship) || !get("equip_gun", gun) || !get("equip_shield", shield)) return false;
        if (!safeToken(ship) || (!gun.empty() && !safeToken(gun)) ||
            (!shield.empty() && !safeToken(shield))) {
            return false;
        }
        s.shipNick = ship;
        s.gunNick = gun;
        s.shieldNick = shield;
    }
    if (v5) {
        std::string missionFaction, reputation;
        if (!get("mission_faction", missionFaction) || !get("reputation", reputation)) return false;
        if (!missionFaction.empty() &&
            (missionFaction.size() > 96 || !safeToken(missionFaction))) {
            return false;
        }
        s.mission.faction = missionFaction;
        if (!reputation.empty()) {
            for (const std::string& item : split(reputation, ';')) {
                size_t colon = item.find(':');
                if (colon == std::string::npos) return false;
                std::string faction = item.substr(0, colon);
                float rep = 0.0f;
                if (!safeToken(faction) || faction.size() > 96 ||
                    !parseFloat(item.substr(colon + 1), rep) ||
                    !(rep >= -1.0f && rep <= 1.0f)) {
                    return false;
                }
                if (s.reputation.count(faction) != 0) return false;
                s.reputation[faction] = rep;
            }
        }
    }
    if (v6) {
        std::string homeSystem, homeStation, deathsStr;
        if (!get("home_system", homeSystem) || !get("home_station", homeStation) ||
            !get("deaths", deathsStr)) {
            return false;
        }
        if (!safeToken(homeSystem) ||
            (!homeStation.empty() && !safeToken(homeStation))) {
            return false;
        }
        long long deaths = 0;
        if (!parseInt(deathsStr, deaths) || deaths < 0 || deaths > 1000000000LL) return false;
        s.homeSystem = homeSystem;
        s.homeStation = homeStation;
        s.deaths = static_cast<int>(deaths);
    } else {
        s.homeSystem = s.system;
        s.homeStation = s.docked ? s.station : std::string();
        s.deaths = 0;
    }
    if (v7) {
        std::string campaignMission, campaignStage;
        if (!get("campaign_mission", campaignMission) ||
            !get("campaign_stage", campaignStage)) {
            return false;
        }
        long long stage = 0;
        if (campaignMission.empty() || campaignMission.size() > 32 ||
            !safeToken(campaignMission) || !parseInt(campaignStage, stage) ||
            stage < 0 || stage > 4) {
            return false;
        }
        s.campaignMission = campaignMission;
        s.campaignStage = static_cast<int>(stage);
        if (v8) {
            std::string objective, triggers, pending;
            if (!get("campaign_objective", objective) ||
                !get("campaign_triggers", triggers) ||
                !get("campaign_pending", pending)) {
                return false;
            }
            auto listOk = [](const std::string& text) {
                if (text.empty()) return true;
                for (const std::string& item : split(text, ',')) {
                    if (!safeToken(item)) return false;
                }
                return true;
            };
            if ((!objective.empty() && !safeToken(objective)) ||
                !listOk(triggers)) {
                return false;
            }
            if (!pending.empty()) {
                auto parts = split(pending, ':');
                if (parts.size() != 4 || !(parts[0] == "popup" || parts[0] == "offer" ||
                                           parts[0] == "subtitle") ||
                    !(parts[1].empty() || safeToken(parts[1]))) {
                    return false;
                }
                long long a = 0, b = 0;
                if (!parseInt(parts[2], a) || !parseInt(parts[3], b) ||
                    a < -1 || b < -1) {
                    return false;
                }
            }
            s.campaignObjective = objective;
            s.campaignActiveTriggers = triggers;
            s.campaignPendingPopup = pending;
        }
    } else {
        s.campaignMission = "M01A";
        s.campaignStage = 0;
    }
    out = std::move(s);
    return true;
}

DeathPenalty applyDeathPenalty(PlayerState& s) {
    DeathPenalty p;
    p.creditsLost = s.credits / 10;
    s.credits -= p.creditsLost;
    p.cargoUnitsLost = cargoUsed(s);
    s.cargo.clear();
    ++s.deaths;
    return p;
}

}  // namespace fldata::trade
