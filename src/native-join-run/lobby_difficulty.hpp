#pragma once
#include "../run-join/native-encounter-join/join_core.hpp"
#include "../run-join/native-world-import/world_target.hpp"

namespace native_join::lobby_difficulty {
using Values=std::array<std::int32_t,6>;
// Host order: preset, player, enemies, allies, resources, stealth.
// The retail menu puts stealth immediately before resources in memory.
inline constexpr std::array<std::uintptr_t,6> Offsets{0x40c8,0x4824,0x4828,0x482c,0x4834,0x4830};

inline bool FromHost(int mode,const encounter_join::HostRules* rules,const world_import::Settings* board,Values& out) {
    if(!rules||!board||mode<0||mode>1||!encounter_join::ValidRules(*rules)||!world_import::ValidSettings(*board))return false;
    if(rules->mode!=static_cast<std::uint32_t>(mode)||board->mode!=rules->mode||rules->seed!=board->seed||
       rules->runTemplate!=board->runTemplate||rules->preset!=static_cast<std::int32_t>(board->difficulty))return false;
    Values wanted{};
    wanted[0]=rules->preset;
    for(std::size_t i=0;i<board->axes.size();++i){
        wanted[i+1]=rules->preset==6?rules->axes[i]:rules->preset;
        if(wanted[i+1]!=static_cast<std::int32_t>(board->axes[i]))return false;
    }
    out=wanted;
    return true;
}

// Owned only by the native menu thread. Retain the pre-join values across the
// character and summary callbacks so Back restores fields still owned by this join.
struct Pending {
    std::uintptr_t manager{};
    Values original{},installed{};
    std::array<bool,6> owned{};

    template<class Read,class Write> bool Restore(std::uintptr_t at,Read read,Write write) {
        if(!manager)return true;
        if(!at||at!=manager)return false;
        bool complete=true;
        for(std::size_t i=0;i<Offsets.size();++i){
            if(!owned[i])continue;
            std::int32_t value{};
            const auto address=at+Offsets[i];
            if(!read(address,value)){complete=false;continue;}
            if(value==installed[i]&&value!=original[i]){
                if(!write(address,original[i])||!read(address,value)||value!=original[i]){complete=false;continue;}
            }
            owned[i]=false;
        }
        if(complete)*this={};
        return complete;
    }

    template<class Read,class Write> bool Install(std::uintptr_t at,const Values& wanted,Read read,Write write) {
        if(!at||(manager&&at!=manager)||wanted[0]<0||wanted[0]>6)return false;
        Values current{};
        for(std::size_t i=0;i<Offsets.size();++i){
            if(i&&(wanted[i]<0||wanted[i]>5||(wanted[0]!=6&&wanted[i]!=wanted[0])))return false;
            if(!read(at+Offsets[i],current[i])||current[i]<0||current[i]>6)return false;
        }
        if(!manager){manager=at;original=current;}
        for(std::size_t i=0;i<Offsets.size();++i){
            if(current[i]==wanted[i])continue;
            const auto address=at+Offsets[i];
            const auto previousInstalled=installed[i];
            const bool previousOwner=owned[i];
            if(!write(address,wanted[i])){
                // Our earlier successful write still owns the slot if this one failed.
                std::int32_t actual{};
                if(read(address,actual)&&actual==wanted[i]){installed[i]=wanted[i];owned[i]=true;}
                else{installed[i]=previousInstalled;owned[i]=previousOwner;}
                Restore(at,read,write);
                return false;
            }
            installed[i]=wanted[i];owned[i]=true;
        }
        Values checked{};
        for(std::size_t i=0;i<Offsets.size();++i){
            if(!read(at+Offsets[i],checked[i])||checked[i]!=wanted[i]){
                Restore(at,read,write);
                return false;
            }
        }
        return true;
    }
};
}
