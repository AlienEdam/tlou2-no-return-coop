#pragma once
#include "runner_landing_names.hpp"
#include "infected_archetype.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace standalone::runner_swing {
using Id=std::uint64_t;
inline constexpr Id RunningSwingEntry=0x5ddbc369556b8ed2ULL;
struct RunnerSwing {Id idle,running,strike;float reachMetres;};
// The cooked move and attacker track both name the distance variant. Read a whole
// metre token from the authored move name once, when building the catalogue.
constexpr float NamedMetres(std::string_view name){
    while(!name.empty()){
        const auto split=name.find('-');
        const auto part=name.substr(0,split);
        if(part.size()>1&&part.back()=='m'){
            float metres{},scale=1.f;bool fractional=false,valid=true;
            for(const char c:part.substr(0,part.size()-1)){
                if(c=='.'&&!fractional){fractional=true;continue;}
                if(c<'0'||c>'9'){valid=false;break;}
                const float digit=static_cast<float>(c-'0');
                if(fractional){scale*=0.1f;metres+=digit*scale;}
                else metres=metres*10.f+digit;
            }
            if(valid&&metres>0.f)return metres;
        }
        if(split==std::string_view::npos)break;
        name.remove_prefix(split+1);
    }
    return 0.f;
}
consteval RunnerSwing StockSwing(Id idle,Id running,const char* move){
    return {idle,running,infected_archetype::Sid(move),NamedMetres(move)};
}
// Each running opening and its strike occurred on the same native runner in the paired reference.
inline constexpr std::array<RunnerSwing,6> RunnerSwings{{
    StockSwing(0xa660caf10af65bc3ULL,0x47e83685417cb440ULL,"npc-infected-runner-lt-foot-3m-downward-swing-a"),
    StockSwing(0xc81ec7315a56e424ULL,0xbcb3723ffe2af5a5ULL,"npc-infected-runner-lt-foot-3m-upward-swing-a"),
    StockSwing(0x0ccc8fdff17e9f1fULL,0x68e865becaa27f24ULL,"npc-infected-runner-lt-foot-3m-horiz-swing-a"),
    StockSwing(0x0677e62a24430d69ULL,0xb3d2439ff4f499d2ULL,"npc-infected-runner-rt-foot-3m-downward-swing-a"),
    StockSwing(0x7269f88a73286476ULL,0x09fb8fc5557ba51bULL,"npc-infected-runner-rt-foot-3m-upward-swing-a"),
    StockSwing(0x4f0fbf524eb5cc69ULL,RunningSwingEntry,"npc-infected-runner-rt-foot-3m-horiz-swing-a")
}};
inline constexpr const RunnerSwing* FamilyForStrike(Id strike){
    for(const auto& swing:RunnerSwings)if(swing.strike==strike)return &swing;
    return nullptr;
}
inline constexpr Id RunnerStrikeFor(Id opening){
    for(const auto& swing:RunnerSwings)if(opening==swing.idle||opening==swing.running)return swing.strike;
    return 0;
}
// The physical victim's game selected both children from the same runner strike.
// A reaction is specific to the actual hit. A matching strike name alone never predicts it.
struct ContactBranches {Id strike,followThrough,reaction;};
inline constexpr std::array<ContactBranches,19> RecordedContacts{{
    {0x48726a7cd24c41cbULL,0xab0dbe977b723c5cULL,0xa419336ce991c1caULL}, // left horizontal
    {0x48726a7cd24c41cbULL,0xab0dbe977b723c5cULL,0xd3fd43e4db39f9dfULL},
    {0xb95b3c9ad7f94698ULL,0x1f3a601e8cd977e7ULL,0xae8998c235d2da8bULL}, // right upward
    {0x5771dde51b8a3c62ULL,0x2fb0340edaf024f1ULL,0x9214a7b25ba05f8eULL}, // left upward
    {0x8bb7f6044577ad54ULL,0xb668af467acc419cULL,0xff227be817fa2385ULL}, // right upward combo
    {0x48ebb3dfdceac2d1ULL,0x2efe097dad457406ULL,0xe7752d3d9e160a0eULL}, // right downward
    {0xdfa2ba6576015fd1ULL,0x89eda898c566a4e2ULL,0x592208b2b6e612ceULL}, // right horizontal
    {0xdfa2ba6576015fd1ULL,0x89eda898c566a4e2ULL,0xa419336ce991c1caULL},
    {0xd6c1766b77db7d59ULL,0x16ed111bb537a0c1ULL,0xa1ed03547d532a5aULL}, // left horizontal combo
    {0x69544574eecbac3fULL,0xed8198b8875fed4cULL,0xd3fd43e4db39f9dfULL}, // left downward
    // Additional physical selections recovered from Brewery, Shipping Yard and Overlook.
    {0x48726a7cd24c41cbULL,0xab0dbe977b723c5cULL,0x263f5e3ecb5a4dd4ULL},
    {0x48ebb3dfdceac2d1ULL,0x2efe097dad457406ULL,0x592206b2b6e60f68ULL},
    {0x48ebb3dfdceac2d1ULL,0x2efe097dad457406ULL,0xa1ed03547d532a5aULL},
    {0x69544574eecbac3fULL,0xed8198b8875fed4cULL,0x0a0391994e3ab4b0ULL},
    {0x8bb7f6044577ad54ULL,0xb668af467acc419cULL,0x9214a7b25ba05f8eULL},
    {0x97fce4b9e79e3266ULL,0xd9d5506048225b06ULL,0xae8998c235d2da8bULL}, // left upward combo
    {0xdfa2ba6576015fd1ULL,0x89eda898c566a4e2ULL,0x44ee49facdf3b14bULL},
    {0xdfa2ba6576015fd1ULL,0x89eda898c566a4e2ULL,0x45ab7961a6229c20ULL},
    {0xdfa2ba6576015fd1ULL,0x89eda898c566a4e2ULL,0x592206b2b6e60f68ULL},
}};
inline constexpr auto OriginalContacts=std::span{RecordedContacts}.first<10>();
enum class ContactPart {Other,Reaction,FollowThrough};
inline constexpr ContactPart Part(Id name,std::span<const ContactBranches> choices){
    for(const auto& item:choices){
        if(item.reaction==name)return ContactPart::Reaction;
        if(item.followThrough==name)return ContactPart::FollowThrough;
    }
    return ContactPart::Other;
}
inline constexpr Id FollowThroughFor(Id strike){
    for(const auto& landing:Landings)if(landing.strike==strike)return landing.follow;
    return 0;
}
inline constexpr bool StandingFlinch(Id name){
    return std::binary_search(StandingFlinches.begin(),StandingFlinches.end(),name);
}
inline constexpr ContactPart Part(Id name){
    if(StandingFlinch(name))return ContactPart::Reaction;
    for(const auto& landing:Landings)if(landing.follow==name)return ContactPart::FollowThrough;
    return ContactPart::Other;
}
inline constexpr bool SupportedContact(Id parent,Id follow,Id reaction){
    return follow&&FollowThroughFor(parent)==follow&&StandingFlinch(reaction);
}
inline constexpr bool Recorded(Id parent,Id contact,Id reaction,std::span<const ContactBranches> choices=RecordedContacts){
    for(const auto& item:choices)
        if(item.strike==parent&&item.followThrough==contact&&item.reaction==reaction)return true;
    return false;
}
}
