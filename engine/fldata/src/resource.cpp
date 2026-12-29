#include "fldata/resource.h"

#include "fldata/ini.h"
#include "fldata/vfs.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace fldata {
namespace resource {

namespace {

constexpr uint32_t kRtString = 6;
constexpr uint32_t kRtHtml = 23;
constexpr uint32_t kDirString = 0x80000000u;
constexpr uint32_t kLangEnglish = 0x409u;
constexpr uint32_t kLangNeutral = 0x0u;
constexpr uint64_t kMaxResourceSize = 64ull * 1024ull * 1024ull;

struct Section {
    uint32_t va = 0;
    uint32_t size = 0;
    uint32_t raw = 0;
    uint32_t rawSize = 0;
};

template <typename T>
bool readAt(const std::string& data, size_t offset, T& out) {
    if (offset > data.size() || data.size() - offset < sizeof(T)) return false;
    std::memcpy(&out, data.data() + offset, sizeof(T));
    return true;
}

std::string utf16leToUtf8(const std::string& bytes, size_t offset, size_t byteCount,
                          bool stripBom) {
    if (offset > bytes.size() || bytes.size() - offset < byteCount) return {};
    const auto* p = reinterpret_cast<const unsigned char*>(bytes.data() + offset);
    size_t units = byteCount / 2;
    if (stripBom && units > 0 && p[0] == 0xFF && p[1] == 0xFE) {
        p += 2;
        --units;
    }
    std::string out;
    for (size_t i = 0; i < units; ++i) {
        uint32_t c = static_cast<uint32_t>(p[i * 2]) |
                     (static_cast<uint32_t>(p[i * 2 + 1]) << 8);
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < units) {
            uint32_t c2 = static_cast<uint32_t>(p[(i + 1) * 2]) |
                          (static_cast<uint32_t>(p[(i + 1) * 2 + 1]) << 8);
            if (c2 >= 0xDC00 && c2 <= 0xDFFF) {
                c = 0x10000 + ((c - 0xD800) << 10) + (c2 - 0xDC00);
                ++i;
            } else {
                c = 0xFFFD;
            }
        } else if (c >= 0xD800 && c <= 0xDFFF) {
            c = 0xFFFD;
        }
        if (c <= 0x7F) {
            out.push_back(static_cast<char>(c));
        } else if (c <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (c >> 6)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else if (c <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (c >> 12)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (c >> 18)));
            out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
    }
    return out;
}

struct PeInfo {
    std::vector<Section> sections;
    uint32_t rsrcRva = 0;
    uint32_t rsrcSize = 0;
    uint32_t rsrcOff = 0;
};

bool parsePe(const std::string& pe, PeInfo& info, std::string& error) {
    uint32_t peOff = 0;
    if (!readAt(pe, 0x3C, peOff)) {
        error = "truncated DOS header";
        return false;
    }
    uint32_t sig = 0;
    if (!readAt(pe, peOff, sig) || sig != 0x00004550u) {
        error = "missing PE signature";
        return false;
    }
    uint16_t numSections = 0, optionalSize = 0;
    if (!readAt(pe, peOff + 6, numSections) || !readAt(pe, peOff + 20, optionalSize)) {
        error = "truncated COFF header";
        return false;
    }
    if (numSections == 0 || numSections > 96 || optionalSize < 2) {
        error = "invalid section count";
        return false;
    }
    size_t optOff = static_cast<size_t>(peOff) + 24;
    uint16_t magic = 0;
    if (!readAt(pe, optOff, magic)) {
        error = "truncated optional header";
        return false;
    }
    size_t ddOff = 0;
    uint32_t numDirs = 0;
    if (magic == 0x10Bu) {
        ddOff = optOff + 96;
        if (!readAt(pe, optOff + 92, numDirs)) {
            error = "truncated optional header";
            return false;
        }
    } else if (magic == 0x20Bu) {
        ddOff = optOff + 112;
        if (!readAt(pe, optOff + 108, numDirs)) {
            error = "truncated optional header";
            return false;
        }
    } else {
        error = "unknown optional header magic";
        return false;
    }
    if (numDirs < 3) {
        error = "no resource data directory";
        return false;
    }
    if (!readAt(pe, ddOff + 16, info.rsrcRva) || !readAt(pe, ddOff + 20, info.rsrcSize)) {
        error = "truncated data directory";
        return false;
    }
    if (info.rsrcRva == 0 || info.rsrcSize == 0 || info.rsrcSize > kMaxResourceSize) {
        error = "empty resource directory";
        return false;
    }
    size_t secOff = optOff + optionalSize;
    for (uint16_t i = 0; i < numSections; ++i) {
        size_t off = secOff + static_cast<size_t>(i) * 40;
        Section s;
        if (!readAt(pe, off + 8, s.size) || !readAt(pe, off + 12, s.va) ||
            !readAt(pe, off + 16, s.rawSize) || !readAt(pe, off + 20, s.raw)) {
            error = "truncated section table";
            return false;
        }
        info.sections.push_back(s);
    }
    auto rvaToOff = [&](uint32_t rva) -> uint32_t {
        for (const Section& s : info.sections) {
            uint32_t span = std::max(s.size, s.rawSize);
            if (rva >= s.va && rva - s.va < span) {
                uint32_t delta = rva - s.va;
                uint64_t off = static_cast<uint64_t>(s.raw) + delta;
                if (delta < s.rawSize && off < pe.size()) return static_cast<uint32_t>(off);
            }
        }
        return UINT32_MAX;
    };
    uint32_t off = rvaToOff(info.rsrcRva);
    if (off == UINT32_MAX) {
        error = "resource directory outside image";
        return false;
    }
    info.rsrcOff = off;
    return true;
}

bool mapRva(const std::string& pe, const PeInfo& info, uint32_t rva, uint32_t size,
            size_t& out) {
    if (rva == 0 || size == 0) return false;
    for (const Section& s : info.sections) {
        uint32_t span = std::max(s.size, s.rawSize);
        if (rva < s.va || rva - s.va >= span) continue;
        uint32_t delta = rva - s.va;
        if (delta > s.rawSize || size > s.rawSize - delta) return false;
        uint64_t off = static_cast<uint64_t>(s.raw) + delta;
        if (off + size > pe.size()) return false;
        out = static_cast<size_t>(off);
        return true;
    }
    return false;
}

struct LangEntry {
    uint32_t lang = 0;
    uint32_t rva = 0;
    uint32_t size = 0;
};

bool readDirCounts(const std::string& pe, size_t dirOff, uint32_t& named, uint32_t& ids) {
    uint16_t n = 0, i = 0;
    if (!readAt(pe, dirOff + 12, n) || !readAt(pe, dirOff + 14, i)) return false;
    named = n;
    ids = i;
    return named + ids <= 65536;
}

bool readTreeEntry(const std::string& pe, size_t dirOff, uint32_t index, uint32_t& name,
                   uint32_t& data) {
    size_t off = dirOff + 16 + static_cast<size_t>(index) * 8;
    return readAt(pe, off, name) && readAt(pe, off + 4, data);
}

void collectLanguages(const std::string& pe, const PeInfo& info, uint32_t dirRel,
                      std::vector<LangEntry>& out, int depth) {
    if (depth > 8) return;
    size_t dirOff = static_cast<size_t>(info.rsrcOff) + dirRel;
    uint32_t named = 0, ids = 0;
    if (!readDirCounts(pe, dirOff, named, ids)) return;
    for (uint32_t i = 0; i < named + ids; ++i) {
        uint32_t name = 0, data = 0;
        if (!readTreeEntry(pe, dirOff, i, name, data)) continue;
        if ((name & kDirString) != 0) continue;
        if ((data & kDirString) != 0) {
            collectLanguages(pe, info, data & 0x7FFFFFFFu, out, depth + 1);
            continue;
        }
        size_t entryOff = static_cast<size_t>(info.rsrcOff) + data;
        LangEntry le;
        le.lang = name;
        if (!readAt(pe, entryOff, le.rva) || !readAt(pe, entryOff + 4, le.size)) continue;
        out.push_back(le);
    }
}

const LangEntry* pickLanguage(const std::vector<LangEntry>& entries) {
    const LangEntry* firstNeutral = nullptr;
    const LangEntry* firstAny = nullptr;
    for (const auto& e : entries) {
        if (e.lang == kLangEnglish) return &e;
        if (e.lang == kLangNeutral && !firstNeutral) firstNeutral = &e;
        if (!firstAny) firstAny = &e;
    }
    return firstNeutral ? firstNeutral : firstAny;
}

std::string trimCopy(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' ||
                          s.front() == '\n')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' ||
                          s.back() == '\n')) {
        s.remove_suffix(1);
    }
    return std::string(s);
}

}  // namespace

std::string NameResolver::resolveName(int idsName, const std::string& fallback) const {
    auto it = names.find(idsName);
    if (it != names.end() && !it->second.empty()) return it->second;
    return fallback;
}

bool NameResolver::hasInfocard(int idsInfo) const {
    return infocards.find(idsInfo) != infocards.end();
}

std::string NameResolver::resolveInfocard(int idsInfo, const std::string& fallback) const {
    auto it = infocardText.find(idsInfo);
    if (it != infocardText.end() && !it->second.empty()) return it->second;
    return fallback;
}


std::string plainTextFromHtml(const std::string& html) {
    std::string text;
    text.reserve(html.size());
    bool inTag = false;
    for (size_t i = 0; i < html.size(); ++i) {
        char c = html[i];
        if (!inTag) {
            if (c == '<') { inTag = true; text.push_back(' '); continue; }
            if (c == '&') {
                size_t semi = html.find(';', i + 1);
                if (semi != std::string::npos && semi - i <= 10) {
                    std::string ent = html.substr(i + 1, semi - i - 1);
                    if (ent == "amp") text.push_back('&');
                    else if (ent == "lt") text.push_back('<');
                    else if (ent == "gt") text.push_back('>');
                    else if (ent == "quot") text.push_back('"');
                    else if (ent == "apos") text.push_back('\'');
                    else if (ent == "nbsp") text.push_back(' ');
                    else text.append(html, i, semi - i + 1);
                    i = semi;
                    continue;
                }
            }
            if (c == '\r' || c == '\n' || c == '\t') { text.push_back(' '); continue; }
            if (c == '\0') continue;
            text.push_back(c);
        } else if (c == '>') {
            inTag = false;
            text.push_back(' ');
        }
    }
    std::string out;
    bool space = true;
    for (unsigned char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!space) { out.push_back(' '); space = true; }
            continue;
        }
        if (c < 0x20) continue;
        out.push_back(static_cast<char>(c));
        space = false;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::string decodeInfocardPayload(const std::string& payload) {
    if (payload.empty()) return {};
    bool utf16 = false;
    if (payload.size() >= 2 && static_cast<unsigned char>(payload[0]) == 0xFF &&
        static_cast<unsigned char>(payload[1]) == 0xFE) {
        utf16 = true;
    } else if (payload.size() >= 4 && payload[1] == 0) {
        utf16 = true;
    }
    std::string decoded = utf16
        ? utf16leToUtf8(payload, 0, payload.size() & ~static_cast<size_t>(1), !utf16 ? false : true)
        : payload;
    // RDL/HTML markup: keep text nodes only.
    size_t nul = decoded.find('\0');
    if (nul != std::string::npos) decoded.resize(nul);
    return plainTextFromHtml(decoded);
}

bool parseResourceDll(const std::string& peBytes, int libraryIndex, NameResolver& out) {
    PeInfo info;
    std::string error;
    if (!parsePe(peBytes, info, error)) {
        out.warnings.push_back("resource DLL " + std::to_string(libraryIndex) + ": " + error);
        return false;
    }
    struct TypeEntry {
        uint32_t type = 0;
        uint32_t dirRel = 0;
    };
    std::vector<TypeEntry> types;
    {
        uint32_t named = 0, ids = 0;
        if (!readDirCounts(peBytes, info.rsrcOff, named, ids)) {
            out.warnings.push_back("resource DLL " + std::to_string(libraryIndex) +
                                   ": invalid root resource directory");
            return false;
        }
        for (uint32_t i = 0; i < named + ids; ++i) {
            uint32_t name = 0, data = 0;
            if (!readTreeEntry(peBytes, info.rsrcOff, i, name, data)) continue;
            if ((name & kDirString) != 0 || (data & kDirString) == 0) continue;
            if (name != kRtString && name != kRtHtml) continue;
            types.push_back({name, data & 0x7FFFFFFFu});
        }
    }
    bool ok = true;
    for (const TypeEntry& type : types) {
        size_t typeDirOff = static_cast<size_t>(info.rsrcOff) + type.dirRel;
        uint32_t named = 0, ids = 0;
        if (!readDirCounts(peBytes, typeDirOff, named, ids)) {
            out.warnings.push_back("resource DLL " + std::to_string(libraryIndex) +
                                   ": invalid type directory");
            ok = false;
            continue;
        }
        for (uint32_t i = 0; i < named + ids; ++i) {
            uint32_t name = 0, data = 0;
            if (!readTreeEntry(peBytes, typeDirOff, i, name, data)) continue;
            if ((name & kDirString) != 0 || (data & kDirString) == 0) continue;
            uint32_t localId = name;
            uint32_t subRel = data & 0x7FFFFFFFu;
            std::vector<LangEntry> entries;
            collectLanguages(peBytes, info, subRel, entries, 0);
            const LangEntry* chosen = pickLanguage(entries);
            if (!chosen) continue;
            size_t payloadOff = 0;
            if (!mapRva(peBytes, info, chosen->rva, chosen->size, payloadOff)) {
                out.warnings.push_back("resource DLL " + std::to_string(libraryIndex) +
                                       ": resource data outside image (id " +
                                       std::to_string(localId) + ")");
                ok = false;
                continue;
            }
            std::string payload = peBytes.substr(payloadOff, chosen->size);
            if (type.type == kRtString) {
                if (localId == 0) continue;
                size_t pos = 0;
                for (int slot = 0; slot < kStringsPerBlock; ++slot) {
                    uint16_t len = 0;
                    if (pos + 2 > payload.size() || !readAt(payload, pos, len)) {
                        if (pos < payload.size()) {
                            out.warnings.push_back(
                                "resource DLL " + std::to_string(libraryIndex) +
                                ": truncated string block " + std::to_string(localId));
                            ok = false;
                        }
                        break;
                    }
                    pos += 2;
                    size_t bytes = static_cast<size_t>(len) * 2;
                    if (bytes > payload.size() - pos) {
                        out.warnings.push_back("resource DLL " + std::to_string(libraryIndex) +
                                               ": truncated string entry in block " +
                                               std::to_string(localId));
                        ok = false;
                        break;
                    }
                    if (len > 0) {
                        int localStringId =
                            static_cast<int>((localId - 1) * kStringsPerBlock + slot);
                        int globalId = libraryIndex * kLibraryStride + localStringId;
                        out.names[globalId] =
                            utf16leToUtf8(payload, pos, bytes, false);
                    }
                    pos += bytes;
                }
            } else if (type.type == kRtHtml) {
                if (localId > 0 && chosen->size > 0) {
                    int globalId = libraryIndex * kLibraryStride + static_cast<int>(localId);
                    out.infocards.insert(globalId);
                    std::string plain = decodeInfocardPayload(payload);
                    if (!plain.empty()) out.infocardText[globalId] = std::move(plain);
                }
            }
        }
    }
    return ok;
}

std::vector<std::string> parseResourceDllList(const std::string& iniText) {
    std::vector<std::string> dlls;
    IniDocument doc = IniDocument::parse(iniText);
    for (const IniSection& section : doc.sections()) {
        if (section.name != "Resources") continue;
        for (const IniEntry& entry : section.entries) {
            if (entry.key != "DLL") continue;
            std::string dll = trimCopy(entry.value);
            if (!dll.empty()) dlls.push_back(dll);
        }
    }
    return dlls;
}

bool loadNameResolver(Vfs& vfs, NameResolver& out, std::string* error) {
    out.names.clear();
    out.infocards.clear();
    out.infocardText.clear();
    out.libraries.clear();
    out.warnings.clear();
    std::string iniText;
    std::string readError;
    if (!vfs.readFile("EXE/freelancer.ini", iniText, &readError)) {
        if (error) *error = "cannot read EXE/freelancer.ini: " + readError;
        return false;
    }
    std::vector<std::string> dlls;
    dlls.push_back("resources.dll");
    for (std::string& d : parseResourceDllList(iniText)) dlls.push_back(d);
    bool any = false;
    for (size_t i = 0; i < dlls.size(); ++i) {
        std::string dllBytes;
        std::string dllError;
        std::string path = "EXE/" + dlls[i];
        if (!vfs.readFile(path, dllBytes, &dllError)) {
            out.warnings.push_back("missing resource DLL " + path);
            continue;
        }
        out.libraries.push_back(dlls[i]);
        if (parseResourceDll(dllBytes, static_cast<int>(i), out)) any = true;
    }
    if (!any) {
        if (error) *error = "no readable resource libraries";
        return false;
    }
    return true;
}

namespace {

std::string normalizeToken(std::string_view s) {
    std::string out;
    for (unsigned char c : s)
        if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

std::string singular(std::string s) {
    if (s.size() > 3 && s.back() == 's') s.pop_back();
    return s;
}

const char* commodityAlias(const std::string& nick) {
    static const char* kAlias[][2] = {
        {"food", "foodrations"},
        {"moxfuel", "mox"},
        {"sidearms", "lightarms"},
        {"tradelaneparts", "gatelaneparts"},
        {"hightempalloys", "hightemperaturealloy"},
        {"alienartifacts", "artifacts"},
    };
    for (const auto& a : kAlias)
        if (nick == a[0]) return a[1];
    return nullptr;
}

}  // namespace

std::string resolveCommodityName(const NameResolver& res, const std::string& nickname) {
    if (nickname.empty()) return nickname;
    std::string nick = normalizeToken(nickname);
    const std::string prefix = "commodity";
    if (nick.rfind(prefix, 0) == 0 && nick.size() > prefix.size())
        nick = nick.substr(prefix.size());
    const char* alias = commodityAlias(nick);
    const std::string target = alias ? alias : nick;
    const std::string targetSing = singular(target);
    std::string prefixMatch;
    int prefixMatches = 0;
    for (const auto& kv : res.names) {
        const std::string norm = normalizeToken(kv.second);
        if (norm == target) return kv.second;
        if (norm.size() > 3 && singular(norm) == targetSing) return kv.second;
        if (target.size() >= 4 && norm.rfind(target, 0) == 0) {
            prefixMatch = kv.second;
            ++prefixMatches;
        }
    }
    if (!alias && prefixMatches == 1) return prefixMatch;
    return nickname;
}

}  // namespace resource
}  // namespace fldata
