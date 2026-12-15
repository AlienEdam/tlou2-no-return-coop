#pragma once
#include <cstdint>
#include <span>
#include "infected_archetype.hpp"
#include "melee_move_reach.hpp"

namespace standalone::stalker_swings {
using Id=std::uint64_t;
// The stalker's six authored three-metre sweeps and the two stages of each follow-up.
struct Sweep {Id idle,approach,strike,tell,combo;float reachMetres;};
consteval Sweep StockSweep(Id idle,Id approach,const char* move,Id tell,Id combo){
    return {idle,approach,infected_archetype::Sid(move),tell,combo,melee_move_reach::NamedMetres(move)};
}
inline constexpr auto LeftDownward=StockSweep(0x314cfeff650b5efcULL,0x5d377598f0f227fcULL,"npc-stalker-3m-lt-downward-sweep-a-swing",0x0d49db421a8a7f49ULL,0x2c64be24ae99b940ULL);
inline constexpr auto LeftAcross=StockSweep(0x3dbf2ea3590b5b4cULL,0x6e0bf92fefed1e6cULL,"npc-stalker-3m-lt-horiz-sweep-a-swing",0x03afa6e5d7513579ULL,0x2326b6658db2a8f0ULL);
inline constexpr auto LeftUp=StockSweep(0x84aeb0379eb760a3ULL,0x853a3c012fd776ddULL,"npc-stalker-3m-lt-upward-sweep-a-swing",0xede89f61f3563ffaULL,0x393339ca89654531ULL);
inline constexpr auto RightDown=StockSweep(0xc67a280704ac2862ULL,0x23dc86d5924c4e36ULL,"npc-stalker-3m-rt-downward-sweep-a-swing",0x58ad2b358e56b413ULL,0x876487bc46c87b0eULL);
inline constexpr auto RightAcross=StockSweep(0xadf8f715b08c0fb6ULL,0x30d7a88a715780eaULL,"npc-stalker-3m-rt-horiz-sweep-a-swing",0x116dcf63997fdcc7ULL,0x16e3fcb48484dd92ULL);
inline constexpr auto RightUp=StockSweep(0xee38594e36115ff5ULL,0x3eeffabdefe3b1f3ULL,"npc-stalker-3m-rt-upward-sweep-a-swing",0x457f11048388d920ULL,0x45d2e2489f6ba583ULL);
inline constexpr Sweep Sweeps[]={LeftDownward,LeftAcross,LeftUp,RightDown,RightAcross,RightUp};
constexpr const Sweep* FamilyForStrike(Id strike){
    for(const auto& sweep:Sweeps)if(sweep.strike==strike)return &sweep;
    return nullptr;
}
constexpr Id FirstStrike(Id root){
    for(const auto& s:Sweeps)if(root==s.idle||root==s.approach)return s.strike;
    return 0;
}
constexpr Id ComboSwing(Id tell){
    for(const auto& s:Sweeps)if(tell==s.tell)return s.combo;
    return 0;
}
constexpr bool ComboTell(Id name){return ComboSwing(name)!=0;}
constexpr bool Matches(Id root,unsigned stage,Id prior,Id name){
    const auto first=FirstStrike(root);
    if(!first||!name)return false;
    if(!stage)return !prior&&name==root;
    if(stage==1)return prior==root&&name==first;
    if(stage%2)return name==ComboSwing(prior);
    if(!ComboTell(name))return false;
    if(stage==2)return prior==first;
    for(const auto& s:Sweeps)if(prior==s.combo)return true;
    return false;
}
// R108 receivers accept these four exact sequences when P2 is the physical victim.
inline constexpr Id LeftDown[]={LeftDownward.idle,LeftDownward.strike};
inline constexpr Id RightHorizontal[]={RightAcross.idle,RightAcross.strike};
inline constexpr Id LeftHorizontal[]={LeftAcross.idle,LeftAcross.strike};
inline constexpr Id RightUpCombo[]={RightUp.idle,RightUp.strike,RightDown.tell,RightDown.combo,LeftUp.tell,LeftUp.combo};
constexpr std::span<const Id> Sequence(Id root){
    if(root==LeftDown[0])return LeftDown;
    if(root==RightHorizontal[0])return RightHorizontal;
    if(root==LeftHorizontal[0])return LeftHorizontal;
    if(root==RightUpCombo[0])return RightUpCombo;
    return {};
}
constexpr bool LegacyStage(Id root,unsigned stage,Id prior,Id name){
    const auto sequence=Sequence(root);
    return stage<sequence.size()&&sequence[stage]==name&&(!stage?!prior:sequence[stage-1]==prior);
}
// A signed first sweep can arrive after its registered windup has ended locally.
// The right-up combo also has a recorded follow-up that starts this way.
constexpr bool RecordedIdle(Id root,unsigned stage,Id previous,Id name){
    if(stage==1&&previous==root){
        for(const auto& sweep:Sweeps)if(root==sweep.idle&&name==sweep.strike)return true;
    }
    // These three opening/branch combinations are the physical player's consecutive
    // selections in the saved r242 run. Each recovery still needs its own signed predecessor.
    if(root==LeftDownward.idle&&stage==2&&previous==LeftDownward.strike&&name==LeftUp.tell)return true;
    if(root==LeftDownward.idle&&stage==3&&previous==LeftUp.tell&&name==LeftUp.combo)return true;
    Id tell{};
    if(root==LeftDownward.idle||root==LeftUp.idle)tell=LeftAcross.tell;
    else if(root==RightAcross.idle)tell=RightUp.tell;
    if(tell&&stage==2&&previous==FirstStrike(root)&&name==tell)return true;
    if(tell&&stage==3&&previous==tell&&name==ComboSwing(tell))return true;
    return root==RightUpCombo[0]&&stage==3&&LegacyStage(root,stage,previous,name);
}
}
