#pragma once

#include <string>
#include <string_view>

namespace fldata {
class Vfs;
namespace newgame {

struct NewCharacter {
    std::string package;
    std::string ship;
    std::string loadout;
    long long money = 0;
    std::string base;
    std::string pilot;
    std::string faction;
    std::string repGroup;
};

bool parseNewCharacter(std::string_view text, NewCharacter& out,
                       std::string* error = nullptr);
bool loadNewCharacter(Vfs& vfs, NewCharacter& out,
                      std::string* error = nullptr);

}  // namespace newgame
}  // namespace fldata
