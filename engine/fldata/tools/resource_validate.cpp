#include "fldata/ini.h"
#include "fldata/resource.h"
#include "fldata/vfs.h"

#include <filesystem>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct Count {
    int total = 0;
    int resolved = 0;
};

bool hasString(const fldata::resource::NameResolver& res, int id) {
    return !res.resolveName(id, "").empty();
}

int parseIds(const fldata::IniSection& sec, const char* key) {
    for (const auto& e : sec.entries) {
        if (e.key.size() == std::char_traits<char>::length(key)) {
            bool match = true;
            for (size_t i = 0; i < e.key.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(e.key[i])) !=
                    std::tolower(static_cast<unsigned char>(key[i]))) {
                    match = false;
                    break;
                }
            }
            if (!match) continue;
            try { return std::stoi(e.value); } catch (...) { return 0; }
        }
    }
    return 0;
}

std::string entryValue(const fldata::IniSection& sec, const char* key) {
    for (const auto& e : sec.entries) {
        if (e.key.size() == std::char_traits<char>::length(key)) {
            bool match = true;
            for (size_t i = 0; i < e.key.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(e.key[i])) !=
                    std::tolower(static_cast<unsigned char>(key[i]))) {
                    match = false;
                    break;
                }
            }
            if (match) return e.value;
        }
    }
    return {};
}

void countField(const fldata::resource::NameResolver& res, const fldata::IniSection& sec,
                const char* idKey, int total[2], int resolved[2], int fieldIdx) {
    if (!entryValue(sec, idKey).empty()) {
        ++total[fieldIdx];
        int id = parseIds(sec, idKey);
        bool ok = fieldIdx == 0 ? hasString(res, id)
                                : (id > 0 && res.hasInfocard(id));
        if (ok) ++resolved[fieldIdx];
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: resource_validate RETAIL_ROOT\n";
        return 1;
    }
    fldata::Vfs vfs(argv[1]);
    fldata::resource::NameResolver res;
    std::string err;
    if (!fldata::resource::loadNameResolver(vfs, res, &err)) {
        std::cerr << "loadNameResolver failed: " << err << "\n";
        for (const auto& w : res.warnings) std::cerr << "warning " << w << "\n";
        return 1;
    }
    std::cout << "libraries=" << res.libraries.size() << " names=" << res.names.size()
              << " infocards=" << res.infocards.size()
              << " warnings=" << res.warnings.size() << "\n";
    for (const auto& lib : res.libraries) std::cout << "library " << lib << "\n";
    for (const auto& w : res.warnings) std::cout << "warning " << w << "\n";
    for (const auto& kv : res.names) {
        if (kv.second == "New York" || kv.second == "Trenton" ||
            kv.second == "Battleship Missouri" || kv.second == "Liberty") {
            std::cout << "sample " << kv.first << " = " << kv.second << "\n";
        }
    }

    int sysTotal[2] = {0, 0}, sysResolved[2] = {0, 0};
    int baseTotal[2] = {0, 0}, baseResolved[2] = {0, 0};
    int shipTotal[2] = {0, 0}, shipResolved[2] = {0, 0};
    int equipTotal[2] = {0, 0}, equipResolved[2] = {0, 0};

    std::string root = vfs.root();
    fs::path systemsDir = fs::path(root) / "DATA" / "UNIVERSE" / "SYSTEMS";
    std::error_code ec;
    if (fs::exists(systemsDir, ec)) {
        for (auto it = fs::recursive_directory_iterator(systemsDir, ec);
             it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file()) continue;
            fs::path p = it->path();
            if (p.extension() != ".ini") continue;
            std::string stem = p.stem().string();
            std::string parent = p.parent_path().filename().string();
            std::string stemLower, parentLower;
            for (char c : stem) stemLower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
            for (char c : parent) parentLower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
            if (stemLower != parentLower) continue;
            std::string bytes;
            std::string rel = p.lexically_relative(root).generic_string();
            if (!vfs.readFile(rel, bytes)) continue;
            auto doc = fldata::IniDocument::parse(bytes);
            for (const auto& sec : doc.sections()) {
                std::string nameLower;
                for (char c : sec.name) nameLower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
                if (nameLower != "object") continue;
                countField(res, sec, "ids_name", sysTotal, sysResolved, 0);
                countField(res, sec, "ids_info", sysTotal, sysResolved, 1);
                if (!entryValue(sec, "base").empty()) {
                    countField(res, sec, "ids_name", baseTotal, baseResolved, 0);
                    countField(res, sec, "ids_info", baseTotal, baseResolved, 1);
                }
            }
        }
    }

    auto scanSections = [&](const char* relPath, const char* sectionName, int total[2], int resolved[2]) {
        std::string bytes;
        if (!vfs.readFile(relPath, bytes)) return;
        auto doc = fldata::IniDocument::parse(bytes);
        std::string want;
        for (char c : std::string(sectionName)) want.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        for (const auto& sec : doc.sections()) {
            std::string n;
            for (char c : sec.name) n.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
            if (n != want) continue;
            countField(res, sec, "ids_name", total, resolved, 0);
            countField(res, sec, "ids_info", total, resolved, 1);
        }
    };
    scanSections("DATA/SHIPS/shiparch.ini", "Ship", shipTotal, shipResolved);
    const char* equipFiles[] = {"DATA/EQUIPMENT/weapon_good.ini",
                                "DATA/EQUIPMENT/st_good.ini",
                                "DATA/EQUIPMENT/engine_good.ini",
                                "DATA/EQUIPMENT/misc_good.ini"};
    for (const char* f : equipFiles) scanSections(f, "Good", equipTotal, equipResolved);
    int commCount = 0, commNames = 0;
    std::string goodsText;
    if (vfs.readFile("DATA/EQUIPMENT/goods.ini", goodsText)) {
        auto doc = fldata::IniDocument::parse(goodsText);

        for (const auto& sec : doc.sections()) {
            std::string sn = sec.name;
            for (char& c : sn) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (sn != "good") continue;
            std::string cat = entryValue(sec, "category");
            for (char& c : cat) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (cat != "commodity") continue;
            ++commCount;
            std::string nick = entryValue(sec, "nickname");
            if (!nick.empty() &&
                fldata::resource::resolveCommodityName(res, nick) != nick)
                ++commNames;
        }
    }
    std::cout << "commodities entries " << commCount
              << " ids_name_fields 0/" << commCount
              << " ids_info_fields 0/" << commCount
              << " name_match " << commNames << "/" << commCount << "\n";

    auto print = [](const char* label, int total[2], int resolved[2]) {
        std::cout << label << " ids_name " << resolved[0] << "/" << total[0]
                  << " ids_info " << resolved[1] << "/" << total[1] << "\n";
    };
    print("system_objects", sysTotal, sysResolved);
    print("bases", baseTotal, baseResolved);
    print("ships", shipTotal, shipResolved);
    print("equipment", equipTotal, equipResolved);
    return 0;
}
