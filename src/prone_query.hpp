#pragma once
#include "retail_pins.hpp"
#include <atomic>
#include <mutex>
#include <sstream>

namespace standalone::prone_query {
using Word=std::uintptr_t;
struct Event {
    Word at{},player{},press{},episode{};
    unsigned generation{},controller{};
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
inline void Rescue(Word press,Word player,unsigned generation){
    std::lock_guard guard(lock);
    physical.press=press;physical.player=player;physical.generation=generation;physical.episode=0;
    Note("rescue committed");
}
inline void Player(Word player,unsigned generation,Word episode,const char* event){
    std::lock_guard guard(lock);
    physical.player=player;physical.generation=generation;physical.episode=episode;
    if(event)Note(event);
}
// Query workers never wait for the status reader. Controller tokens distinguish
// observations from the physical seat context without exporting addresses.
extern "C" Word NrObserveProne(Word controller,Word state,unsigned adjacent){
    std::unique_lock guard(lock,std::try_to_lock);
    if(!guard){++missed;return state;}
    auto& o=observed[(controller>>5)%16];
    const bool first=o.controller!=controller;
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
        s<<"{\"ms\":"<<e.at<<",\"physicalPlayer\":"<<e.player<<",\"generation\":"<<e.generation
         <<",\"episode\":"<<e.episode<<",\"lastRescue\":"<<e.press<<",\"controller\":"<<e.controller
         <<",\"event\":\""<<e.kind<<"\"}";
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
