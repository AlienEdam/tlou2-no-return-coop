#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

namespace nr_infected_clips {
struct Definition { const char* name; std::uint32_t source; };
inline constexpr Definition Definitions[] = {
    {"anim-runr-stlkr-shared", 0x2696d0b4u}, {"anim-stalker", 0x74ee4562u}
};
constexpr unsigned Count = 2;
inline unsigned Index(std::uint32_t source) {
    for(unsigned i=0;i<Count;++i) if(Definitions[i].source==source) return i;
    return Count;
}

// Animation workers publish only IDs and counters. A game-frame callback owns
// polling and at most one successful native want for each of the two packages.
class Banks {
    struct Clip { std::atomic<std::uint64_t> name{}; std::atomic<bool> resolved{},resolvedReady{}; };
    struct Bank {
        std::array<Clip,128> clips{};
        std::atomic<std::uint64_t> misses{},rejectedCandidates{},afterReady{},untracked{},resolved{},resolvedReady{};
        std::atomic<std::uint64_t> lastMiss{};
        std::atomic<bool> held{},resident{},alreadyResident{},unknown{};
        std::uint64_t nextPoll{}; // Game-frame thread only.
        Clip* Find(std::uint64_t name,bool insert) {
            const auto index=static_cast<std::size_t>(name^(name>>32));
            for(std::size_t i=0;i<clips.size();++i){
                auto& clip=clips[(index+i)%clips.size()];
                auto value=clip.name.load(std::memory_order_relaxed);
                if(!value&&insert&&clip.name.compare_exchange_strong(value,name,std::memory_order_relaxed))return &clip;
                if(value==name)return &clip;
                if(!value)return nullptr;
            }
            return nullptr;
        }
    };
    std::array<Bank,Count> banks_{};
public:
    void Missing(std::uint32_t source,std::uint64_t clip,std::string_view exactPackage,bool rejected,std::uint64_t now) {
        const auto i=Index(source);
        if(i==Count||!clip||!now||exactPackage!=Definitions[i].name)return;
        auto& bank=banks_[i];
        ++bank.misses;
        if(rejected)++bank.rejectedCandidates;
        if(bank.resident.load(std::memory_order_relaxed))++bank.afterReady;
        if(!bank.Find(clip,true))++bank.untracked;
        auto last=bank.lastMiss.load(std::memory_order_relaxed);
        while(now>last&&!bank.lastMiss.compare_exchange_weak(last,now,std::memory_order_release,std::memory_order_relaxed)){}
    }
    void Resolved(std::uint32_t source,std::uint64_t name) {
        const auto i=Index(source);
        if(i==Count||!name)return;
        auto& bank=banks_[i];
        if(!bank.lastMiss.load(std::memory_order_acquire))return;
        if(auto* clip=bank.Find(name,false)){
            if(!clip->resolved.exchange(true,std::memory_order_relaxed))++bank.resolved;
            if(bank.resident.load(std::memory_order_relaxed)&&!clip->resolvedReady.exchange(true,std::memory_order_relaxed))++bank.resolvedReady;
        }
    }
    template<class Assets> void Poll(bool ordinaryGuestEncounter,std::uint64_t now,Assets& assets) {
        if(!ordinaryGuestEncounter)return;
        for(unsigned i=0;i<Count;++i){
            auto& bank=banks_[i];
            const auto last=bank.lastMiss.load(std::memory_order_acquire);
            if(!last||now<last||now-last>2000||now<bank.nextPoll)continue;
            bank.nextPoll=now+1000;
            const char* name=Definitions[i].name;
            const int state=assets.LoadedNamed(name);
            bank.resident.store(state==1,std::memory_order_relaxed);
            if(state==1){
                bank.unknown=false;
                if(!bank.held.load())bank.alreadyResident=true;
            }
            if(state!=0||bank.held.load())continue;
            const int result=assets.WantNamed(name);
            if(result==1){bank.held=true;bank.unknown=false;}
            else if(result==0){bank.unknown=true;bank.nextPoll=now+30000;}
        }
    }
    std::string Json() const {
        std::string out="[";
        for(unsigned i=0;i<Count;++i){
            const auto& b=banks_[i];
            const auto flag=[](bool value){return value?"true":"false";};
            if(i)out+=",";
            out+=std::string("{\"package\":\"")+Definitions[i].name+"\",\"misses\":"+std::to_string(b.misses.load())+
                ",\"rejectedCandidates\":"+std::to_string(b.rejectedCandidates.load())+",\"missesWhileResident\":"+std::to_string(b.afterReady.load())+
                ",\"distinctResolved\":"+std::to_string(b.resolved.load())+",\"distinctResolvedWhileResident\":"+std::to_string(b.resolvedReady.load())+
                ",\"untrackedMisses\":"+std::to_string(b.untracked.load())+",\"wantHeld\":"+flag(b.held.load())+
                ",\"resident\":"+flag(b.resident.load())+",\"seenResidentWithoutWant\":"+flag(b.alreadyResident.load())+
                ",\"unknownPackage\":"+flag(b.unknown.load())+"}";
        }
        return out+"]";
    }
};
inline Banks banks;
}
