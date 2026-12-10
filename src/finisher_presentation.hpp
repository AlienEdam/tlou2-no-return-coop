#pragma once
#include "hit_types.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <sstream>
#include <vector>

namespace standalone::finisher_presentation {
using Id=std::uint64_t;
inline std::atomic<bool> stageFirst{},ownsDeath{},noEmptyPose{};
struct Key {
    hits::Scope scope{};hits::Target target{};unsigned book{},generation{};
    bool operator==(const Key&)const=default;
};
struct Clip {
    Id action{},slot{},move{},clip{},started{},length{};unsigned generation{};Id component{};
    bool operator==(const Clip&)const=default;
};
struct Entry {
    Key key{};Id episode{},wire{},move{},arrival{},decision{},firstSettlement{},delay{},hit{},hold{},duration{};
    Clip clip{};const char* refusal{};const char* fallback{};
    bool transition{},accepted{},afterDebit{},beforeSettlement{},issued{},nativeZero{},expired{};
};
class Ledger {
    std::mutex lock_;
    std::array<Entry,1024> entries_{};
    Entry* Find(const hits::Scope& scope,Id wire){
        auto& e=entries_[wire%entries_.size()];
        return wire&&e.wire==wire&&e.key.scope==scope?&e:nullptr;
    }
public:
    void Receipt(Key key,Id episode,Id wire,Id move,Id arrival){
        if(!key.scope||!key.target||!key.book||!key.generation||!arrival||!wire)return;
        std::lock_guard g(lock_);if(Find(key.scope,wire))return;
        entries_[wire%entries_.size()]={key,episode,wire,move,arrival};
    }
    bool Pending(Key key,Id wire,Id now,bool settlement){
        std::lock_guard g(lock_);auto* e=Find(key.scope,wire);
        if(!e||e->key!=key)return false;
        if(settlement&&!e->firstSettlement)e->firstSettlement=now;
        if(!e->decision&&now>=e->arrival&&now-e->arrival<=500)return true;
        if(settlement&&!e->decision){e->decision=now;e->expired=true;e->refusal="original stage deadline expired";}
        return false;
    }
    void Inherit(hits::Scope scope,Id wire,Id arrival){
        std::lock_guard g(lock_);auto* e=Find(scope,wire);
        if(e&&arrival&&arrival<e->arrival)e->arrival=arrival;
    }
    void Decide(hits::Scope scope,Id wire,Id now,bool accepted,const char* reason,bool debit=false){
        std::lock_guard g(lock_);auto* e=Find(scope,wire);if(!e||e->decision)return;
        e->decision=now;e->accepted=accepted;e->afterDebit=accepted&&debit;e->refusal=accepted?nullptr:reason;
    }
    void SettledStage(Key key,Id wire,Id now,Id hit=0){
        std::lock_guard g(lock_);auto* e=Find(key.scope,wire);if(!e||e->key!=key||e->beforeSettlement)return;
        if(hit)e->hit=hit;
        e->beforeSettlement=!e->expired&&e->decision&&e->decision<=now;
        if(e->firstSettlement&&now>=e->firstSettlement)e->delay=now-e->firstSettlement;
    }
    void Started(Key key,Id episode,Id wire,Id move,Clip clip){
        if(!clip.action||!clip.generation||!clip.slot||!clip.clip||!clip.length||!clip.started)return;
        std::lock_guard g(lock_);auto& e=entries_[wire%entries_.size()];
        if(e.wire!=wire||e.key!=key)e={key,episode,wire,move,clip.started};
        if(!e.clip.action&&e.episode==episode&&e.move==move)e.clip=clip;
    }
    Entry Playing(Key key,Id wire){
        std::lock_guard g(lock_);Entry best{};
        for(const auto& e:entries_)if(e.key==key&&e.clip.action&&(!wire||wire==e.wire)&&e.wire>best.wire)best=e;
        return best;
    }
    bool Hold(const Entry& expected,Id hit,Id now,bool zero,const char* interrupted){
        std::lock_guard g(lock_);auto* e=Find(expected.key.scope,expected.wire);
        if(!e||e->key!=expected.key||e->clip!=expected.clip||e->issued||e->fallback||(hit&&e->hit&&e->hit!=hit))return false;
        if(hit)e->hit=hit;
        if(zero){e->nativeZero=true;if(e->hold)e->duration=now-e->hold;return true;}
        if(!interrupted&&(now<e->clip.started||now-e->clip.started>=e->clip.length+250))interrupted="clip deadline";
        if(interrupted){e->fallback=interrupted;if(e->hold)e->duration=now-e->hold;return false;}
        if(!e->hold)e->hold=now;e->duration=now-e->hold;return true;
    }
    void Issued(Key key,Id wire){
        std::lock_guard g(lock_);auto* e=Find(key.scope,wire);if(e&&e->key==key&&e->fallback)e->issued=true;
    }
    void Transition(hits::Scope scope,const hits::Target& target,unsigned book,unsigned gen,Id now){
        std::lock_guard g(lock_);for(auto& e:entries_)if(e.key.scope==scope&&e.key.target==target&&e.key.book==book&&e.key.generation==gen&&(e.hit||e.hold)){
            e.transition=true;if(e.hold&&!e.duration)e.duration=now-e.hold;
        }
    }
    Entry ForComponent(Id component,hits::Scope scope,Id now){
        std::lock_guard g(lock_);Entry found{};
        for(const auto& e:entries_)if(e.key.scope==scope&&e.clip.component==component&&!e.fallback&&!e.issued&&
           e.clip.action&&now>=e.clip.started&&now-e.clip.started<=e.clip.length+250&&e.wire>found.wire)found=e;
        return found;
    }
    void EndScope(hits::Scope scope,Id now){
        std::lock_guard g(lock_);
        for(auto& e:entries_)if(e.key.scope==scope&&e.clip.action&&!e.nativeZero&&!e.fallback&&!e.issued){
            e.fallback="encounter or connection ended";if(e.hold)e.duration=now-e.hold;
        }
    }
    std::string Json(){
        std::ostringstream out;std::vector<Id> delays;unsigned before{},after{},refused{};bool comma=false;
        out<<"{\"kills\":[";std::lock_guard g(lock_);
        for(const auto& e:entries_)if(e.wire&&(e.hit||e.firstSettlement||e.beforeSettlement)){
            before+=e.beforeSettlement;after+=e.afterDebit;refused+=e.refusal!=nullptr;
            if(e.firstSettlement&&e.beforeSettlement)delays.push_back(e.delay);
            if(comma)out<<',';comma=true;
            out<<"{\"run\":"<<e.key.scope.run<<",\"encounter\":"<<e.key.scope.encounter<<",\"hostBoot\":"<<e.key.scope.hostBoot
              <<",\"guestBoot\":"<<e.key.scope.guestBoot<<",\"hostId\":"<<e.key.target.hostId<<",\"guestId\":"<<e.key.target.guestId
              <<",\"book\":"<<e.key.book<<",\"generation\":"<<e.key.generation<<",\"episode\":"<<e.episode<<",\"wire\":"<<e.wire
              <<",\"hit\":"<<e.hit<<",\"refusal\":\""<<(e.refusal?e.refusal:"")<<"\",\"held\":"<<(e.hold!=0)
              <<",\"rosterTransition\":"<<e.transition<<",\"nativeZero\":"<<e.nativeZero<<",\"fallbackIssued\":"<<e.issued<<",\"reason\":\""<<(e.fallback?e.fallback:"")
              <<"\",\"holdMs\":"<<e.duration<<",\"delayMs\":"<<e.delay<<'}';
        }
        std::sort(delays.begin(),delays.end());
        out<<"],\"decidedBeforeSettlement\":"<<before<<",\"acceptedAfterOwnDebit\":"<<after<<",\"refused\":"<<refused
          <<",\"delayP50Ms\":"<<(delays.empty()?0:delays[(delays.size()-1)/2])<<",\"delayMaxMs\":"<<(delays.empty()?0:delays.back())<<'}';
        return out.str();
    }
};
inline Ledger ledger;
inline bool Melee(hits::BlowCause cause){return cause==hits::BlowCause::Melee||cause==hits::BlowCause::Finisher;}
inline bool SameSample(Id cachedHandle,unsigned cachedGeneration,Id cachedEpoch,Id handle,unsigned generation,Id epoch){
    return handle&&generation&&epoch&&cachedHandle==handle&&cachedGeneration==generation&&cachedEpoch==epoch;
}
enum class Gap {Startup,Refused,Missing,Relocation};
inline std::atomic<Id> gaps[4]{},durationMs[4]{},lastRefused{};
inline std::string Gaps(){
    std::ostringstream out;out<<'{';const char* reasons[]{"startup","refusedStage","missingClip","relocation"};
    for(unsigned i=0;i<4;++i){if(i)out<<',';out<<'"'<<reasons[i]<<"\":{\"draws\":"<<gaps[i]<<",\"durationMs\":"<<durationMs[i]<<'}';}
    out<<'}';return out.str();
}
}
