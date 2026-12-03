#pragma once
#include "enemy_death_presentation.hpp"
#include <array>
#include <algorithm>
#include <cstdint>
#include <mutex>
#include <sstream>
#include <vector>

namespace standalone::enemy_animation_samples {
// Both peers can select the same sparse sample despite packet loss or different frame rates.
// Mixing the sequence avoids always sampling the same enemy in a round-robin wave.
inline std::uint32_t Rank(std::uint32_t sequence){
    auto value=sequence;
    value=(value^(value>>16))*0x7feb352du;
    value=(value^(value>>15))*0x846ca68bu;
    return value^(value>>16);
}
inline bool Selected(std::uint32_t sequence){return sequence&&(Rank(sequence)&15u)==0;}
struct Sample {
    enemy_death::Room room{};
    std::uint64_t spawner{},hostId{},guestId{},fingerprint{};
    std::uint16_t occurrence{};
    std::uint32_t sequence{},captureUs{},stage{};
    bool operator==(const Sample&)const=default;
};
class Journal {
    struct Buffer {std::array<Sample,64> rows{};unsigned next{};};
    std::array<Buffer,3> buffers_{};
    struct Infected {
        Sample identity{};
        std::array<std::array<Sample,8>,3> stages{};
        std::uint64_t touched{};
        bool Matches(const Sample& s)const{
            return identity.room==s.room&&identity.spawner==s.spawner&&identity.occurrence==s.occurrence&&
                   identity.hostId==s.hostId&&identity.guestId==s.guestId;
        }
    };
    std::array<Infected,16> infected_{};
    std::uint64_t serial_{};
    std::mutex lock_;
    void RetainInfected(const Sample& s){
        auto actor=std::find_if(infected_.begin(),infected_.end(),[&](const auto& row){return row.Matches(s);});
        if(actor==infected_.end()){
            actor=std::min_element(infected_.begin(),infected_.end(),[](const auto& a,const auto& b){return a.touched<b.touched;});
            *actor={};actor->identity=s;
        }
        actor->touched=++serial_;
        auto& rows=actor->stages[s.stage-1];
        if(std::find(rows.begin(),rows.end(),s)!=rows.end())return;
        const auto empty=std::find_if(rows.begin(),rows.end(),[](const Sample& row){return !row.sequence;});
        if(empty!=rows.end()){*empty=s;return;}
        // The same source sequence ranks equally on both PCs, regardless of other enemies or drawing order.
        const auto worst=std::max_element(rows.begin(),rows.end(),[](const auto& a,const auto& b){return Rank(a.sequence)<Rank(b.sequence);});
        if(Rank(s.sequence)<Rank(worst->sequence))*worst=s;
    }
public:
    void Add(const Sample& s,bool infected=false){
        if(!Selected(s.sequence)||s.stage<1||s.stage>3||!s.room||!s.spawner||!s.hostId||!s.guestId||!s.fingerprint)return;
        std::lock_guard lock(lock_);
        if(infected)RetainInfected(s);
        auto& b=buffers_[s.stage-1];
        for(const auto& old:b.rows)if(s==old)return;
        b.rows[b.next++%b.rows.size()]=s;
    }
    std::string Json(){
        decltype(buffers_) copy;decltype(infected_) infected;
        {std::lock_guard lock(lock_);copy=buffers_;infected=infected_;}
        std::vector<Sample> saved;
        saved.reserve(3*64+infected.size()*3*8);
        for(const auto& buffer:copy)for(const auto& s:buffer.rows)if(s.sequence)saved.push_back(s);
        for(const auto& actor:infected)for(const auto& stage:actor.stages)for(const auto& s:stage)
            if(s.sequence&&std::find(saved.begin(),saved.end(),s)==saved.end())saved.push_back(s);
        std::ostringstream out;out<<'[';bool comma=false;
        for(const auto& s:saved){
            if(comma)out<<',';
            comma=true;
            out<<"{\"hostBoot\":"<<s.room.hostBoot<<",\"guestBoot\":"<<s.room.guestBoot
               <<",\"run\":"<<s.room.run<<",\"encounter\":"<<s.room.encounter<<",\"spawner\":"<<s.spawner
               <<",\"occurrence\":"<<s.occurrence<<",\"hostId\":"<<s.hostId<<",\"guestId\":"<<s.guestId
               <<",\"stage\":"<<s.stage<<",\"sequence\":"<<s.sequence<<",\"captureUs\":"<<s.captureUs
               <<",\"fingerprint\":"<<s.fingerprint<<'}';
        }
        out<<']';return out.str();
    }
};
}
