#pragma once
#include "retail_pins.hpp"
#include <atomic>
#include <mutex>
#include <sstream>

namespace standalone::prone_query {
using Word=std::uintptr_t;
struct Life {
    Word scope{},player{},slot{};unsigned generation{};
    bool operator==(const Life&)const=default;
    explicit operator bool()const{return scope&&player&&slot&&generation;}
};
struct Event {
    Life life{};
    Word at{},press{},episode{};
    unsigned controller{};
    const char* kind{};
};
inline std::mutex lock;
inline Event rows[32]{},physical{};
inline unsigned next{},serial{};
inline std::atomic<unsigned> missed{};
struct Observation {Word controller{},state{};unsigned id{};};
inline Observation observed[16]{};
inline void Note(const char* kind,unsigned id=0){
    auto& e=rows[next++%32];e=physical;e.at=GetTickCount64();e.kind=kind;e.controller=id;
}
inline void Select(Life life){
    if(physical.life==life)return;
    physical={};physical.life=life;
    for(auto& o:observed)o={};
}
inline void Seat(Life life){
    std::lock_guard guard(lock);Select(life);
}
inline void Clear(){Seat({});}
inline void Rescue(Word press,Life life){
    std::lock_guard guard(lock);Select(life);
    if(!life)return;
    if(physical.press!=press)for(auto& o:observed)o={};
    physical.press=press;physical.episode=0;Note("rescue committed");
}
inline void Player(Life life,Word episode,const char* event){
    std::lock_guard guard(lock);Select(life);
    if(!life)return;
    if(physical.episode&&episode!=physical.episode){
        physical.press=0;
        for(auto& o:observed)o={};
    }
    physical.episode=episode;
    if(event)Note(event);
}
// The query arguments do not prove which actor owns the controller. Its
// observations carry only nearby verified seat context. Never export pointers.
extern "C" Word NrObserveProne(Word controller,Word state,unsigned adjacent){
    std::unique_lock guard(lock,std::try_to_lock);
    if(!guard){++missed;return state;}
    Observation* found=nullptr;
    for(auto& candidate:observed){
        if(!candidate.controller||candidate.controller==controller){found=&candidate;break;}
    }
    // Preserve the established histories rather than thrashing when full.
    if(!found){++missed;return state;}
    auto& o=*found;
    const bool first=!o.controller;
    if(first)o={controller,0,++serial};
    if(first||o.state!=state){
        Note(state?(o.state?"state replaced":adjacent?"adjacent present":"exit present"):
                   (first?"initially absent":adjacent?"adjacent lost":"exit lost"),o.id);
        o.state=state;
    }
    return state;
}
inline std::string Json(){
    std::ostringstream s;
    s<<"{\"missed\":"<<missed.load()<<",\"events\":[";
    Event copy[32]{};unsigned count{};
    {std::lock_guard guard(lock);count=(std::min)(next,32u);
     for(unsigned i=0;i<count;++i)copy[i]=rows[(next-count+i)%32];}
    for(unsigned i=0;i<count;++i){
        const auto& e=copy[i];
        if(i)s<<',';
        s<<"{\"ms\":"<<e.at<<",\"controller\":"<<e.controller<<",\"event\":\""<<e.kind<<"\"";
        if(e.controller)s<<",\"ownerVerified\":false,\"nearbyPhysicalContext\":{";
        else s<<",\"verifiedPhysicalSeat\":{";
        s<<"\"scope\":"<<e.life.scope<<",\"physicalPlayer\":"<<e.life.player<<",\"generation\":"<<e.life.generation
         <<",\"episode\":"<<e.episode<<",\"lastRescue\":"<<e.press<<"}}";
    }
    return s.str()+"]}";
}
extern "C" {
    Word NrProneContinue{},NrAdjacentContinue{};
    bool NrProneExit(Word);
    bool NrProneAdjacent(Word);
}
inline decltype(&NrProneExit) originalExit{},originalAdjacent{};
template<class Hook> bool Prepare(Word base,Hook hook){
    using namespace retail::stability;
    if(!pin_match::Matches(base,ProneExit)||!pin_match::Matches(base,ProneAdjacent))return false;
    NrProneContinue=base+ProneExitResume;NrAdjacentContinue=base+ProneAdjacentResume;
    return hook(ProneExit.rva,&NrProneExit,originalExit)&&hook(ProneAdjacent.rva,&NrProneAdjacent,originalAdjacent);
}
}
