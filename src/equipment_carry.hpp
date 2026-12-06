#pragma once
#include "lib/run-join/encounter-join/weapon_art_catalog.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

namespace standalone::equipment {
using GearId=std::uint64_t;
inline constexpr unsigned HolsterSlots=4,CarryLimit=12;
struct CarriedItem {
    GearId weapon{},socket{};
    bool operator==(const CarriedItem&)const=default;
};
struct Carry {
    bool valid{};
    std::uint8_t slotMask{},count{};
    std::array<GearId,HolsterSlots> holsters{};
    std::array<CarriedItem,CarryLimit> worn{};
    bool operator==(const Carry&)const=default;
    GearId Socket(GearId id)const{
        for(unsigned i=0;i<count;++i)if(worn[i].weapon==id)return worn[i].socket;
        return 0;
    }
    bool Selected(GearId id)const{
        return id&&std::find(holsters.begin(),holsters.end(),id)!=holsters.end();
    }
    bool Sane()const{
        if(!valid||slotMask>=1u<<HolsterSlots||count>CarryLimit)return false;
        for(unsigned i=0;i<HolsterSlots;++i){
            const auto id=holsters[i];
            if(id&&(!(slotMask&(1u<<i))||!encounter_join::FindWeaponArt(id)))return false;
        }
        for(unsigned i=0;i<count;++i){
            const auto row=worn[i];
            if(!row.socket||!encounter_join::FindWeaponArt(row.weapon)||(i&&worn[i-1].weapon>=row.weapon))return false;
        }
        return true;
    }
};
enum class CarryAction {None,Select,Stow,Remove,Hide};
struct CarryChange {CarryAction action{};unsigned slot{};GearId weapon{},socket{};};
// Both handed holsters are authored by the local weapon/rig pair. Retain the
// descriptor for the side which actually matches the remote attachment point.
template<class Build> bool BuildMatchingStow(unsigned preferred,GearId socket,Build build){
    return socket&&preferred<=1&&(build(preferred)==socket||build(1u-preferred)==socket);
}
template<class Owned> CarryChange NextCarry(const Carry& wanted,const Carry& seen,GearId hand,Owned owned){
    if(!wanted.Sane()||!seen.Sane())return {};
    for(unsigned i=0;i<HolsterSlots;++i)
        if((wanted.slotMask&seen.slotMask&(1u<<i))&&!wanted.holsters[i]&&seen.holsters[i])
            return {CarryAction::Select,i,0,0};
    for(unsigned i=0;i<seen.count;++i){
        const auto id=seen.worn[i].weapon;
        if(id!=hand&&wanted.slotMask==15&&!wanted.Socket(id)&&owned(id))return {CarryAction::Hide,0,id,0};
        // An unknown owner slot may still own this weapon. Only a complete
        // observation authorizes retiring a foreign item from the replica.
        if(id!=hand&&wanted.slotMask==15&&!seen.Selected(id)&&!wanted.Selected(id)&&!wanted.Socket(id))
            return {CarryAction::Remove,0,id,0};
    }
    for(unsigned i=0;i<HolsterSlots;++i)
        if((wanted.slotMask&seen.slotMask&(1u<<i))&&wanted.holsters[i]!=seen.holsters[i])
            return {CarryAction::Select,i,wanted.holsters[i],0};
    for(unsigned i=0;i<wanted.count;++i){
        const auto row=wanted.worn[i];
        if(row.weapon!=hand&&seen.Socket(row.weapon)!=row.socket)
            return {CarryAction::Stow,0,row.weapon,row.socket};
    }
    return {};
}
inline CarryChange NextCarry(const Carry& wanted,const Carry& seen,GearId hand){
    return NextCarry(wanted,seen,hand,[](GearId){return false;});
}
}
