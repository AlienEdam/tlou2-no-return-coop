#pragma once
#include "../src/coop_revive_target_policy.hpp"
#include <array>
#include <atomic>
#include <cstdio>
#include <stdexcept>

namespace r251_revive_target_tests {
namespace ai=standalone::coop_revive_target;
inline void Check(bool value,const char* name){if(!value)throw std::runtime_error(name);}
struct Handle{std::uintptr_t slot{};unsigned generation{},reserved{};};
struct Subject{std::uint64_t id{};};
struct Preference{
    std::uintptr_t component{555};std::uint64_t selected{11};bool wrote{},ignored{},swap{},failReadback{};
    bool ReadPreference(Subject,std::uintptr_t& c,std::uint64_t& id){
        if(wrote&&failReadback)return false;
        c=component;id=selected;return true;
    }
    bool RestorePreference(Subject,std::uintptr_t c,std::uint64_t id,Subject dest){
        if(component!=c||selected!=id||dest.id)return false;
        wrote=true;if(!ignored)selected=0;if(swap)++component;return true;
    }
};
inline void Run(){
    const auto p1=Subject{11},p2=Subject{22},npc=Subject{30};
    for(unsigned down:{1u,2u}){
        const auto patientId=down==1?p1.id:p2.id;
        Preference prior{};prior.selected=patientId;
        Check(ai::ClearPatientPreference(prior,npc,p1,p2,down)&&!prior.selected,"held patient preference was released");
        for(bool readError:{false,true}){
            Preference failed{};failed.selected=patientId;failed.ignored=true;failed.failReadback=readError;
            Check(!ai::ClearPatientPreference(failed,npc,p1,p2,down)&&failed.selected==patientId,"no cleared count on silent rejection");
        }
        Preference recycled{};recycled.selected=patientId;recycled.swap=true;
        Check(!ai::ClearPatientPreference(recycled,npc,p1,p2,down),"changed component cannot attest original was cleared");
        for(auto other:{std::uint64_t{0},std::uint64_t{900},down==1?p2.id:p1.id}){
            Preference kept{};kept.selected=other;
            Check(!ai::ClearPatientPreference(kept,npc,p1,p2,down)&&!kept.wrote,"standing or scripted preference preserved");
        }
        for(bool host:{false,true}){
            struct Sight{std::array<std::uint8_t,2>player{3,4};std::uint8_t target{};};
            const unsigned local=down==1?0:1,canonical=host?local:1-local;
            Sight seen{};seen.target=static_cast<std::uint8_t>(canonical);const auto standing=seen.player[1-canonical];
            ai::MaskSight(seen,host,down);
            Check(seen.target==255&&!seen.player[canonical]&&seen.player[1-canonical]==standing,"patient only in canonical wire order");
            seen.target=static_cast<std::uint8_t>(1-canonical);ai::MaskSight(seen,host,down);
            Check(seen.target==1-canonical,"standing target remains visible");
        }
    }
    Check(ai::Fresh(100,100)&&ai::Fresh(100,540)&&!ai::Fresh(100,541)&&!ai::Fresh(100,99),"stale or reversed lease rejected");
    std::puts("PASS r251 hostile targeting policy, exact preference readback, bilateral sight and expiry");
}
}
