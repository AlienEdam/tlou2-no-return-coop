#pragma once
#include "lib/method6/enemy/runner_combat.hpp"
#include <array>
#include <cstdint>
#include <string_view>

// The stock lines of the voice wheel. Both PCs hold the same list, so a message
// names an event and a clip, and anything outside the list is refused.
namespace standalone::voice_lines {
using Id=std::uint64_t;
using nr_runner::Sid;
constexpr unsigned Characters=12,Slots=8;
constexpr std::uint8_t Mode=5; // Marks a wheel line in a sound message. Other kinds use 0 to 3.
inline constexpr std::array<Id,Characters> Speakers{Sid("ellie"),Sid("abby"),Sid("dina"),Sid("joel"),Sid("lev"),Sid("tommy"),
    Sid("yara"),Sid("jesse"),Sid("manny"),Sid("mel"),Sid("marlene"),Sid("bill")};
struct Line {std::uint8_t character{},slot{};const char* label{};Id event{},take{};};
inline constexpr Line Lines[]{
#define VOICE_LINE(character,slot,label,event,clip) {character,slot,label,event,Sid(clip)},
#include "voice_lines.inc"
#undef VOICE_LINE
};
inline constexpr const Line* Find(Id event,Id take){
    for(const auto& l:Lines)if(l.event==event&&l.take==take)return &l;
    return nullptr;
}
inline constexpr const Line* First(unsigned character,unsigned slot){
    for(const auto& l:Lines)if(l.character==character&&l.slot==slot)return &l;
    return nullptr;
}
// The separate Emote Wheel adds two spoken Ellie clips with its own archive. The partner
// may not have that archive and hears the stock line instead.
inline constexpr const Line* Spoken(Id event,Id take){
    if(take==Sid("ell-gam-joe-school-fight-corridor-sp-002")||take==Sid("ell-gam-efp-motel-bloater-post-combat-pickup-sp-010"))
        return First(0,3);
    return Find(event,take);
}
inline constexpr const char* Label(unsigned character,unsigned slot){
    const auto* l=First(character,slot);return l?l->label:"";
}
// A different clip than last time, when there is one.
inline const Line* Choose(unsigned character,unsigned slot,unsigned random,Id last){
    std::array<const Line*,4> found{};unsigned n{};
    for(const auto& l:Lines)if(l.character==character&&l.slot==slot&&n<found.size())found[n++]=&l;
    if(!n)return nullptr;
    auto i=random%n;
    if(n>1&&found[i]->take==last)i=(i+1)%n;
    return found[i];
}
}
