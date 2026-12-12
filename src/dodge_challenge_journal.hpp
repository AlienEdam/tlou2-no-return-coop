#pragma once
#include <memory>
#include "assault_waves.hpp"
#include <atomic>
#include <deque>
#include <mutex>
namespace standalone::dodge_challenge {
using Id=std::uint64_t;
inline constexpr Id Counter=assault_waves::Sid("successful-dodge-count");
inline constexpr std::array Pins{
    encounter_start_pin::Target{"set-int32 first object write",0x1ffd5dc,24,0x29e992b6a03ce3c7ULL},
    encounter_start_pin::Target{"set-int32 fallback object write",0x1ffd5fd,24,0x325a7161aa072655ULL},
    encounter_start_pin::Target{"typed int32 write",0x1e21a40,24,0xe1028b1266cf5c52ULL},
    encounter_start_pin::Target{"property lookup and exact prior int32",0x1e21a52,65,0x372c9a688e64d720ULL},
    encounter_start_pin::Target{"script object's field lookup",0x1e1c9c0,24,0xac6fa389f86d2a27ULL}
};
struct Change {
    Id tick{},scope{},run{},encounter{},object{},event{},subject{},physicalId{},partnerId{};unsigned seat{};
    int before{},after{};bool observedBefore{};
};
template<class Read>
inline void EventSource(Change& c,Id fiber,Read read){
    const auto e=assault_waves::CurrentEvent(fiber,read);
    if(!assault_waves::Address(e,0x130)||!read(e,c.event))return;
    std::int16_t count{};encounter_start::Box arg{};
    if(read(e+0x128,count)&&count>0&&count<=16&&read(e+0x28,arg)&&arg.tag==7)c.subject=arg.payload;
    if(assault_waves::CurrentEvent(fiber,read)!=e)c.event=c.subject=0;
}
template<class Read>
inline void Before(Change& c,Id property,Id object,Id definition,Read read){
    Id actual{},type{},fields{};std::int16_t offset{};
    if(!definition||property!=Counter||object!=c.object||!read(definition,actual)||actual!=property||
       !read(definition+0x10,type)||type!=0xf9e1c08f4291a8dfULL||!read(definition+0x18,offset)||
       !read(object+0xa0,fields)||!fields)return;
    c.observedBefore=read(fields+static_cast<std::intptr_t>(offset),c.before);
}
class Journal {
    std::mutex lock_;std::deque<Change> rows_;
public:
    void Applied(const Change& c,bool success){
        if(!success||!c.scope||(c.seat!=1&&c.seat!=2)||(c.observedBefore&&c.before==c.after))return;
        std::lock_guard guard(lock_);
        if(rows_.size()==128)rows_.pop_front();
        rows_.push_back(c);
    }
    std::string Json(){
        struct Snapshot {
            decltype(rows_) rows;
        };
        auto snapshot=std::make_unique<Snapshot>();
        {
            std::lock_guard guard(lock_);
            snapshot->rows=rows_;
        }
        std::ostringstream out;out<<'[';bool first=true;
        for(const auto& c:snapshot->rows){
            if(!first)out<<',';first=false;
            out<<"{\"tick\":"<<c.tick<<",\"scope\":"<<c.scope<<",\"run\":"<<c.run<<",\"encounter\":"<<c.encounter
               <<",\"localSeat\":"<<c.seat<<",\"challengeObject\":"<<c.object<<",\"before\":";
            if(c.observedBefore)out<<c.before;else out<<"null";
            out<<",\"after\":"<<c.after<<",\"credited\":";
            if(c.observedBefore)out<<(c.after>c.before?"true":"false");else out<<"null";
            const char* eventName=c.event==assault_waves::Sid("player-dodge-end")?"player-dodge-end":
                c.event==assault_waves::Sid("player-dodge-start")?"player-dodge-start":
                c.event==assault_waves::Sid("melee-attack-hit")?"melee-attack-hit":c.event?"other":"unavailable";
            const char* subjectName=!c.subject?"unavailable":c.subject==assault_waves::Sid("player")?"script player":
                c.subject==c.physicalId?"physical actor":c.subject==c.partnerId?"partner actor":"other symbol";
            out<<",\"sourceEvent\":"<<c.event<<",\"sourceEventName\":\""<<eventName<<"\",\"eventSubject\":"<<c.subject
               <<",\"subjectKind\":\""<<subjectName<<"\",\"physicalId\":"<<c.physicalId<<",\"partnerId\":"<<c.partnerId<<'}';
        }
        out<<']';return out.str();
    }
};
inline Journal credits;
inline std::atomic_bool installed{};
using Write=std::uint8_t(__fastcall*)(Id,Id,int);
using Lookup=Id(__fastcall*)(Id,Id);
inline Write originalWrite{};
inline Lookup originalLookup{};
inline thread_local Change* sampling{};
inline Id __fastcall Field(Id object,Id property){
    const auto result=originalLookup(object,property);
    if(installed&&property==Counter&&sampling){
        const auto error=GetLastError();
        Before(*sampling,property,object,result,[](Id at,auto& value){return native_join::native::Read(at,value);});
        SetLastError(error);
    }
    return result;
}
}
