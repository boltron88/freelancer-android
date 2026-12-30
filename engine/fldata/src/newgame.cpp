#include "fldata/newgame.h"

#include "fldata/ini.h"
#include "fldata/vfs.h"

#include <cctype>
#include <cstdlib>

namespace fldata {
namespace newgame {
namespace {

std::string lowerAscii(std::string_view value) {
    std::string out(value);
    for (char& c : out) {
        c = static_cast<char>(
            std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string trim(std::string_view value) {
    std::size_t b = value.find_first_not_of(" \t\r\n");
    if (b == std::string_view::npos) return {};
    std::size_t e = value.find_last_not_of(" \t\r\n");
    return std::string(value.substr(b, e - b + 1));
}

}  // namespace

bool parseNewCharacter(std::string_view text, NewCharacter& out,
                       std::string* error) {
    out = NewCharacter{};
    IniDocument doc = IniDocument::parse(text);
    if (!doc.diagnostics().empty()) {
        if (error) {
            const auto& d = doc.diagnostics().front();
            *error = std::to_string(d.line) + ": " + d.message;
        }
        return false;
    }
    for (const auto& section : doc.sections()) {
        const std::string name = lowerAscii(section.name);
        if (name == "pilot") {
            for (const auto& e : section.entries) {
                const std::string k = lowerAscii(e.key);
                if (k == "nickname") out.pilot = trim(e.value);
            }
        } else if (name == "package") {
            for (const auto& e : section.entries) {
                const std::string k = lowerAscii(e.key);
                if (k == "nickname") out.package = trim(e.value);
                else if (k == "ship") out.ship = trim(e.value);
                else if (k == "loadout") out.loadout = trim(e.value);
                else if (k == "money") out.money = std::strtoll(trim(e.value).c_str(), nullptr, 10);
            }
        } else if (name == "faction") {
            for (const auto& e : section.entries) {
                const std::string k = lowerAscii(e.key);
                if (k == "rep_group") out.repGroup = trim(e.value);
                else if (k == "base") out.base = trim(e.value);
                else if (k == "nickname") out.faction = trim(e.value);
            }
        }
    }
    if (out.base.empty() || out.ship.empty()) {
        if (error) *error = "newcharacter missing base or ship";
        return false;
    }
    return true;
}

bool loadNewCharacter(Vfs& vfs, NewCharacter& out, std::string* error) {
    std::string text;
    if (!vfs.readFile("DATA/CHARACTERS/newcharacter.ini", text)) {
        if (error) *error = "cannot read DATA/CHARACTERS/newcharacter.ini";
        return false;
    }
    return parseNewCharacter(text, out, error);
}

}  // namespace newgame
}  // namespace fldata
