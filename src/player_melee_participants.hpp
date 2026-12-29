#pragma once
#include "defender_snapshot.hpp"
#include "victim_roots.hpp"
#include "melee_arguments.hpp"

namespace standalone::player_melee_participants {
namespace snapshot=r25_defender_snapshot;
namespace mem=native_join::native;
using victim_roots::Pair;
using Pin=encounter_start_pin::Target;
inline constexpr std::array Pins{
    Pin{"script submits the completed melee search",0xe7a1e4,16,0xd3f6664d354cc3f2ULL},
    Pin{"stock script assigns attacker and defender rows",0xe7a0e4,30,0xfee625ad8e8a27f5ULL},
    Pin{"stock script stores the selected move",0xe7a10e,14,0xd0adc74b33283fbeULL},
    Pin{"script cursor and argument storage",0xe79efc,43,0x509786d5bf2ffa3dULL},
    Pin{"stock preparation skips completed rows",0xe5266c,208,0xadbfd5ec4b740912ULL},
    Pin{"script jump into the participant search",0xe41bf3,72,0x5b7aa493a85f86d1ULL},
    Pin{"action tick searches for a continuation",0xefb282,16,0x625262fa4dd194ffULL},
    Pin{"continuation copies and preserves participant roles",0xefaf60,115,0x837ecb4c5636a9f4ULL},
    Pin{"continuation stores the owning action",0xefb015,13,0x56ba70be88ba735eULL},
    Pin{"continuation selects its candidate group",0xe52a40,19,0x71c4393f9d44d308ULL},
    Pin{"melee script accepts either occupied role",0xe79fea,40,0xd1312f10a8ab7c41ULL},
    Pin{"empty melee participant adds no search row",0xe51500,30,0x5d882fcd336456c3ULL},
    Pin{"melee script skips an absent defender after selection",0xe7a230,16,0x58879df44652a11eULL}
};
struct Rows {
    std::uintptr_t attacker{},defender{};
    bool operator==(const Rows&)const=default;
};
inline Rows Roles(std::uintptr_t list,bool soleAttacker=false){
    unsigned count{};std::uint8_t first{},second{};
    if(!list||!mem::Read(list+0x49c0,count)||!mem::Read(list+snapshot::RowBytes,first))return {};
    if(soleAttacker)return count==1&&first==1?Rows{list,0}:Rows{};
    if(count!=2||!mem::Read(list+snapshot::RowStride+snapshot::RowBytes,second))return {};
    const auto next=list+snapshot::RowStride;
    if(first==1&&second==2)return {list,next};
    if(first==2&&second==1)return {next,list};
    return {};
}
inline bool Owned(std::uintptr_t row,const guest_combat::Actor& actor,std::uintptr_t body){
    mem::Handle found{};
    return row&&mem::Read(row+snapshot::HandleOffset,found)&&found.generation==actor.handle.generation&&
        mem::Resolve(found)==body&&actor.Matches(body);
}
inline bool Prepared(std::uintptr_t row){
    std::uint8_t ready{};return row&&mem::Read(row+0x1266,ready)&&ready==1;
}
// The normal continuation selector dereferences the sole attacker's prepared
// handle. A partner action can still tick after its replay reservation expires.
inline bool CanSelectSoloContinuation(std::uintptr_t params,r24_melee_owner::PrepareFn prepare){
    if(!params)return true;
    const auto list=params+0x40;
    const auto row=Roles(list,true).attacker;
    if(!row)return true;
    mem::Handle input{};
    if(!mem::Read(row+snapshot::HandleOffset,input))return false;
    const auto actor=mem::Resolve(input);
    if(!actor)return false;
    if(Prepared(row)||actor!=mem::Player(1)||actor==mem::Player(0))return true;
    // Stock can replace a valid partner handle with an empty cached entry
    // during preparation. Preserve that decision by declining the search.
    std::uint32_t mode{};
    if(!prepare||!mem::Read(params+0x4a58,mode))return false;
    prepare(reinterpret_cast<void*>(list),mode);
    mem::Handle ready{};
    return Roles(list,true).attacker==row&&Prepared(row)&&mem::Read(row+snapshot::HandleOffset,ready)&&
           ready.generation==input.generation&&mem::Resolve(ready)==actor&&mem::Player(1)==actor;
}
// True only where stock's own row lookup returns no actor. Unlike mem::Resolve,
// stock still returns an actor that is being removed.
inline bool NoStockActor(std::uintptr_t row){
    mem::Handle handle{};
    if(!row||!mem::Read(row+snapshot::HandleOffset,handle))return false;
    if(!handle.slot||!handle.generation)return true;
    return snapshot::ReadSource(row).state==snapshot::OwnerState::Retired;
}
// Stock takes the attacker row's actor without a check. Its preparation can swap
// the partner copy's actor for that copy's own empty record. Run the preparation
// first, stock skips finished rows, and report an attacker that is gone.
template<class AttackerRow,class IsPartner,class Prepare>
bool PreparationLosesPartner(std::uintptr_t params,AttackerRow attackerRow,IsPartner isPartner,Prepare prepare){
    if(!params)return false;
    const auto list=params+0x40;
    const std::uintptr_t row=attackerRow(list);
    mem::Handle handle{};
    std::uint32_t mode{};
    if(!row||Prepared(row)||!mem::Read(row+snapshot::HandleOffset,handle)||
       !isPartner(mem::Resolve(handle))||!mem::Read(params+0x4a58,mode))return false;
    prepare(reinterpret_cast<void*>(list),mode);
    return attackerRow(list)==row&&NoStockActor(row);
}
inline bool Empty(std::uintptr_t row){
    return row&&snapshot::ReadSource(row).state==snapshot::OwnerState::Empty;
}
inline bool OwnScriptArgs(std::uintptr_t params,const std::uint64_t* args){
    melee_arguments::Cursor actual{};
    return args&&params>=0x10038&&mem::Read(params-0x38,actual)&&actual.values==args&&actual.length==8&&actual.position==8;
}
inline bool OwnContinuation(std::uintptr_t params,std::uintptr_t ticking){
    std::uintptr_t parent{};std::uint64_t explicitMove{};
    return ticking&&params&&mem::Read(params,parent)&&parent==ticking&&
        mem::Read(params+0x4a40,explicitMove)&&!explicitMove;
}
struct Copies {std::uintptr_t row{},source{};const char* refusal{};};
enum class State {Ready,Repaired,Unavailable};
enum class PartnerRole {Attacker,Defender,SoleAttacker};
// The copy observer supplies the actual native source of the partner's row.
// The stock routine marks each completed row. Find skips rewriting those rows.
template<class Bound,class Prepare>
State PreparePair(std::uintptr_t params,const Pair& p,std::uint64_t name,Copies& copied,Bound bound,Prepare prepare,
                  PartnerRole role=PartnerRole::Attacker){
    const bool solo=role==PartnerRole::SoleAttacker;
    const auto list=params+0x40;const auto rows=Roles(list,solo);
    std::uint64_t selected{};std::uint32_t mode{};
    copied={};
    const auto refuse=[&](const char* reason){copied.refusal=reason;return State::Unavailable;};
    if(!params||!rows.attacker||!mem::Read(params+0x4a40,selected)||selected!=name||
       !mem::Read(params+0x4a58,mode)||!bound()||!Owned(rows.attacker,p.attacker,p.attackerBody)||
       (!solo&&!Owned(rows.defender,p.defender,p.defenderBody)))return refuse("initial script participants did not match");
    const bool attacking=role!=PartnerRole::Defender;
    const auto partnerRow=attacking?rows.attacker:rows.defender;
    const auto partnerBody=attacking?p.attackerBody:p.defenderBody;
    const auto& partner=attacking?p.attacker:p.defender;
    copied.row=partnerRow;prepare(reinterpret_cast<void*>(list),mode);copied.row=0;
    const auto pairStillReady=[&]{
        return Roles(list,solo)==rows&&Prepared(rows.attacker)&&bound()&&
            (solo||(Prepared(rows.defender)&&(attacking?Owned(rows.defender,p.defender,p.defenderBody):Owned(rows.attacker,p.attacker,p.attackerBody))));
    };
    if(!pairStillReady())return refuse("other participant or binding changed during preparation");
    if(Owned(partnerRow,partner,partnerBody))return State::Ready;
    const auto physical=mem::Player(0);
    const auto source=copied.source;
    const auto partnerSource=[&]{
        return physical&&mem::Player(0)==physical&&mem::Player(1)==partnerBody&&physical!=partnerBody&&
            source&&(source>partnerRow?source-partnerRow:partnerRow-source)>=snapshot::RowBytes&&
            snapshot::SelfSource(physical,partnerBody,source);
    };
    if(!partnerSource())return refuse("stock preparation used a different participant source");
    if(!Empty(source)||!Empty(partnerRow))return refuse("prepared partner row or source was occupied");
    alignas(16) snapshot::Locator locator{},again{};
    if(!mem::Read(partnerBody+0x100,locator)||!snapshot::UsableLocator(locator))return refuse("partner locator unavailable");
    if(!pairStillReady()||!partnerSource()||!Empty(source)||!Empty(partnerRow)||!partner.Matches(partnerBody)||
       !mem::Read(partnerBody+0x100,again)||again!=locator)return refuse("partner changed before participant restore");
    snapshot::StoreOwner(partnerRow,locator,partner.handle.slot,partner.handle.generation);
    if(!pairStillReady()||!Owned(partnerRow,partner,partnerBody))return refuse("partner row failed readback");
    return State::Repaired;
}
}
