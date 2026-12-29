#include "fldata/resource.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>

namespace {

void put16(std::string& s, size_t off, uint16_t v) {
    s[off] = static_cast<char>(v & 0xFF);
    s[off + 1] = static_cast<char>((v >> 8) & 0xFF);
}
void put32(std::string& s, size_t off, uint32_t v) {
    s[off] = static_cast<char>(v & 0xFF);
    s[off + 1] = static_cast<char>((v >> 8) & 0xFF);
    s[off + 2] = static_cast<char>((v >> 16) & 0xFF);
    s[off + 3] = static_cast<char>((v >> 24) & 0xFF);
}
void putDirHeader(std::string& s, size_t off, uint16_t ids) {
    put16(s, off + 12, 0);
    put16(s, off + 14, ids);
}
void putEntry(std::string& s, size_t dirOff, uint32_t index, uint32_t id, uint32_t target) {
    put32(s, dirOff + 16 + index * 8, id);
    put32(s, dirOff + 16 + index * 8 + 4, target);
}

std::string utf16Block(const std::vector<std::string>& strings) {
    std::string out;
    for (size_t i = 0; i < 16; ++i) {
        uint16_t len = i < strings.size() ? static_cast<uint16_t>(strings[i].size()) : 0;
        out.push_back(static_cast<char>(len & 0xFF));
        out.push_back(static_cast<char>((len >> 8) & 0xFF));
        if (i < strings.size()) {
            for (char c : strings[i]) {
                out.push_back(c);
                out.push_back('\0');
            }
        }
    }
    return out;
}

std::string makeSyntheticDll() {
    const size_t rawBase = 0x200;
    std::string pe(rawBase + 0x1000, '\0');
    put32(pe, 0x3C, 0x80);
    put32(pe, 0x80, 0x00004550u);
    put16(pe, 0x84 + 2, 1);   // number of sections
    put16(pe, 0x80 + 20, 0xE0);  // size of optional header
    put16(pe, 0x80 + 24, 0x10B);  // PE32
    put32(pe, 0x80 + 24 + 92, 16);
    put32(pe, 0x80 + 24 + 96 + 16, 0x1000);  // resource RVA
    put32(pe, 0x80 + 24 + 96 + 20, 0x1000);  // resource size
    size_t sec = 0x80 + 24 + 0xE0;
    std::memcpy(pe.data() + sec, ".rsrc\0\0\0", 8);
    put32(pe, sec + 8, 0x1000);
    put32(pe, sec + 12, 0x1000);
    put32(pe, sec + 16, 0x1000);
    put32(pe, sec + 20, 0x200);

    std::string& r = pe;
    const size_t base = rawBase;
    // Root: RT_STRING -> 0x20, RT_HTML -> 0xE0
    putDirHeader(r, base, 2);
    putEntry(r, base, 0, 6, 0x80000020u);
    putEntry(r, base, 1, 23, 0x800000E0u);
    // RT_STRING: block 1 -> 0x50, block 2 -> 0x90
    putDirHeader(r, base + 0x20, 2);
    putEntry(r, base + 0x20, 0, 1, 0x80000050u);
    putEntry(r, base + 0x20, 1, 2, 0x80000090u);
    // block 1: lang 0x409 -> data entry 0xB0, lang 0 -> 0xC0
    putDirHeader(r, base + 0x50, 2);
    putEntry(r, base + 0x50, 0, 0x409, 0xB0u);
    putEntry(r, base + 0x50, 1, 0, 0xC0u);
    // block 2: only neutral -> 0xD0
    putDirHeader(r, base + 0x90, 1);
    putEntry(r, base + 0x90, 0, 0, 0xD0u);
    // data entries
    put32(r, base + 0xB0, 0x1200);
    put32(r, base + 0xB4, 0);
    put32(r, base + 0xC0, 0x1280);
    put32(r, base + 0xC4, 0);
    put32(r, base + 0xD0, 0x12C0);
    put32(r, base + 0xD4, 0);
    // RT_HTML id 100
    putDirHeader(r, base + 0xE0, 1);
    putEntry(r, base + 0xE0, 0, 100, 0x80000100u);
    putDirHeader(r, base + 0x100, 1);
    putEntry(r, base + 0x100, 0, 1033, 0x120u);
    put32(r, base + 0x120, 0x1300);
    put32(r, base + 0x124, 8);

    std::string s1033 = utf16Block({"", "New York", "Trenton"});
    s1033.resize(0x80, '\0');
    std::memcpy(&r[rawBase + 0x200], s1033.data(), s1033.size());
    put32(r, base + 0xB4, static_cast<uint32_t>(s1033.size()));
    std::string sNeutral = utf16Block({"NeutralName"});
    sNeutral.resize(0x40, '\0');
    std::memcpy(&r[rawBase + 0x280], sNeutral.data(), sNeutral.size());
    std::string sBlock2 = utf16Block({"", "", "NeutralBlock"});
    sBlock2.resize(0x40, '\0');
    std::memcpy(&r[rawBase + 0x2C0], sBlock2.data(), sBlock2.size());
    put32(r, base + 0xD0, 0x12C0);
    put32(r, base + 0xD4, static_cast<uint32_t>(sBlock2.size()));
    std::string html = "<p>Hello</p>";
    std::string htmlUtf16;
    for (char c : html) { htmlUtf16.push_back(c); htmlUtf16.push_back('\0'); }
    htmlUtf16.push_back('\0');
    htmlUtf16.push_back('\0');
    std::memcpy(&r[rawBase + 0x300], htmlUtf16.data(), htmlUtf16.size());
    put32(r, base + 0x120, 0x1300);
    put32(r, base + 0x124, static_cast<uint32_t>(htmlUtf16.size()));
    return pe;
}

}  // namespace

int main() {
    using namespace fldata::resource;
    NameResolver res;
    std::string dll = makeSyntheticDll();
    assert(parseResourceDll(dll, 0, res));
    assert(res.resolveName(0, "fallback") == "fallback");
    assert(res.resolveName(1, "fallback") == "New York");
    assert(res.resolveName(2, "fallback") == "Trenton");
    // Neutral fallback only when 1033 is absent; block 1's neutral table loses to 1033.
    assert(res.resolveName(18, "fallback") == "NeutralBlock");
    assert(res.resolveName(999, "fallback") == "fallback");
    NameResolver cn;
    cn.names[1] = "Boron";
    cn.names[2] = "Food Rations";
    cn.names[3] = "Basic Alloy";
    cn.names[4] = "Light Arms";
    assert(resolveCommodityName(cn, "commodity_boron") == "Boron");
    assert(resolveCommodityName(cn, "commodity_food") == "Food Rations");
    assert(resolveCommodityName(cn, "commodity_basic_alloys") == "Basic Alloy");
    assert(resolveCommodityName(cn, "commodity_sidearms") == "Light Arms");
    assert(resolveCommodityName(cn, "commodity_unknown") == "commodity_unknown");
    assert(res.hasInfocard(100));
    assert(res.hasInfocard(100 + 0x10000) == false);
    assert(!res.hasInfocard(101));
    // Second library offset: 0x10000 + 0 -> fallback unless present in lib 1.
    assert(res.resolveName(0x10000, "fallback") == "fallback");

    std::vector<std::string> list = parseResourceDllList(
        "freelancer.ini\n[Resources]\nDLL = InfoCards.dll ; comment\nDLL = NameResources.dll\n"
        "[Other]\nDLL = Ignore.dll\n");
    assert(list.size() == 2);
    assert(list[0] == "InfoCards.dll");
    assert(list[1] == "NameResources.dll");

    NameResolver bad;
    assert(!parseResourceDll("not a pe", 0, bad));
    assert(bad.resolveName(0, "x") == "x");
    std::cout << "resource_test ok\n";
    return 0;
}
