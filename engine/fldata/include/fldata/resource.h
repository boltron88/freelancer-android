#pragma once

// Freelancer resource DLL string-table / infocard reader.
//
// Parses PE resource sections only; never loads or executes DLL code.
// Library order follows freelancer.ini: resources.dll is library 0, then each
// [Resources] DLL entry in order. A global string/infocard id is
// libraryIndex * 0x10000 + localResourceId.

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fldata {

class Vfs;

namespace resource {

constexpr int kStringsPerBlock = 16;
constexpr int kLibraryStride = 0x10000;

struct NameResolver {
    // Global string id -> UTF-8 name text (RT_STRING resources).
    std::unordered_map<int, std::string> names;
    // Global id -> present RT_HTML infocard resource.
    std::unordered_set<int> infocards;
    // Global id -> plain text extracted from RT_HTML/RDL infocards.
    std::unordered_map<int, std::string> infocardText;
    std::vector<std::string> libraries;
    std::vector<std::string> warnings;

    // Returns the real UTF-8 name, or fallback when absent/empty.
    std::string resolveName(int idsName, const std::string& fallback) const;
    bool hasInfocard(int idsInfo) const;
    // Real UTF-8 plain text of an RT_HTML infocard, or fallback when absent/empty.
    std::string resolveInfocard(int idsInfo, const std::string& fallback = {}) const;
};

// Parses one PE image's resource tree and adds RT_STRING/RT_HTML entries under
// libraryIndex. Malformed data is ignored with a warning; never throws.
bool parseResourceDll(const std::string& peBytes, int libraryIndex, NameResolver& out);

// Parses [Resources] DLL entries in order (does not include implicit
// resources.dll, which callers add as library index 0).
std::vector<std::string> parseResourceDllList(const std::string& iniText);

// Reads EXE/freelancer.ini and the resource DLLs through vfs.
bool loadNameResolver(Vfs& vfs, NameResolver& out, std::string* error = nullptr);

// Retail goods.ini commodity entries omit ids_name. Match nickname to the
// loaded string-table names (or return nickname when unresolved).
std::string resolveCommodityName(const NameResolver& res, const std::string& nickname);

}  // namespace resource
}  // namespace fldata
