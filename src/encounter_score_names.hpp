#pragma once
#include "encounter_scoreboard.hpp"
#include <algorithm>
#include <cstring>
#include <string_view>
#include "lib/join-run/partner_outfits.hpp"

namespace standalone::scoreboard::section {
// The player-selection definitions pair each character with this name key.
// The signed final already carries both selected looks, including outfit variants.
struct Character {std::string_view family;const char* english;Id key;};
inline constexpr Character Characters[]{
    {"ellie","ELLIE",native_join::menu::Sid("PLAYER_SELECT_NAME_ELLIE")},
    {"abby","ABBY",native_join::menu::Sid("PLAYER_SELECT_NAME_ABBY")},
    {"dina","DINA",native_join::menu::Sid("PLAYER_SELECT_NAME_DINA")},
    {"joel","JOEL",native_join::menu::Sid("PLAYER_SELECT_NAME_JOEL")},
    {"lev","LEV",native_join::menu::Sid("PLAYER_SELECT_NAME_LEV")},
    {"tommy","TOMMY",native_join::menu::Sid("PLAYER_SELECT_NAME_TOMMY")},
    {"yara","YARA",native_join::menu::Sid("PLAYER_SELECT_NAME_YARA")},
    {"jesse","JESSE",native_join::menu::Sid("PLAYER_SELECT_NAME_JESSE")},
    {"manny","MANNY",native_join::menu::Sid("PLAYER_SELECT_NAME_MANNY")},
    {"mel","MEL",native_join::menu::Sid("PLAYER_SELECT_NAME_MEL")},
    {"marlene","MARLENE",native_join::menu::Sid("PLAYER_SELECT_NAME_MARLENE")},
    {"bill","BILL",native_join::menu::Sid("PLAYER_SELECT_NAME_BILL")},
};
inline const Character* CharacterFor(Id look){
    const auto* alternate=native_join::outfits::Alias(look);
    const auto* entry=nr::FindLook(alternate?alternate->base:look);
    if(!entry)return nullptr;
    const auto family=native_join::outfits::Family(entry->name);
    for(const auto& c:Characters)if(c.family==family)return &c;
    return nullptr;
}
using NameText=std::array<char,72>; // 64 UTF-8 bytes plus " (YOU)" and terminator
struct Column {
    NameText text{};
    const char* fallback{};
    bool operator==(const Column&)const=default;
};
using Headers=std::array<Column,2>;
template<class Lookup>
inline Headers ResolveHeaders(const Board& board,Seat local,Lookup lookup){
    Headers result{};
    const Character* first{};
    for(unsigned col=0;col<2;++col){
        const auto look=board.player[Index(col?Other(local):local)].look;
        const auto* character=CharacterFor(look);
        auto& name=result[col];
        if(!character){
            name.fallback=look?"unknown selected look":"missing selected look";
            strcpy_s(name.text.data(),name.text.size(),col?"PARTNER":"YOU");
        }else if(col&&character==first){
            name=result[0];
            strcat_s(result[0].text.data(),result[0].text.size()," (YOU)");
        }else{
            name.fallback=lookup(character->key,name.text);
            if(name.fallback)strcpy_s(name.text.data(),name.text.size(),character->english);
        }
        if(!col)first=character;
    }
    return result;
}
}
