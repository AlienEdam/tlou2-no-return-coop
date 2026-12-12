#pragma once
#include "paired_body_placement.hpp"
#include "placement_owner_clock.hpp"
#include <atomic>
#include <mutex>
#include <map>
#include <iomanip>
#include <sstream>

namespace standalone::finisher_draw {
using Id=std::uint64_t;
struct Evidence {
    Id frame{},source{},firstBadFrame{};
    double matchedMs{};
    float metres{},degrees{};
    bool bad{},confirmed{};
    void Observe(Id next,const placement_clock::Match& pair){
        if(!next||next<=frame||!pair.sourceUs||pair.sourceUs<=source||pair.localMs<=matchedMs)return;
        const auto pose=[](const auto& p){return pair_alignment::FromNative(
            {p.position[0],p.position[1],p.position[2],1},p.rotation);};
        const auto copy=pose(pair.copy),owner=pose(pair.owner);
        if(!r97_commands::ValidRoot(copy)||!r97_commands::ValidRoot(owner)){bad=confirmed=false;return;}
        paired_body::Difference(copy,owner,metres,degrees);
        const bool mismatch=degrees>100.f;
        confirmed=bad&&mismatch&&pair.localMs-matchedMs<=50.;
        firstBadFrame=mismatch?(confirmed?firstBadFrame:next):0;
        frame=next;source=pair.sourceUs;matchedMs=pair.localMs;bad=mismatch;
    }
};
struct Key {
    Id scope{},episode{},slot{},victimSlot{};unsigned gen{},victimGen{};
    bool operator==(const Key&)const=default;
};
struct Watch {Key key{};Id epoch{};};
inline std::atomic<Watch> published{};
inline Id nextEpoch{}; // signed stage service is serialized
inline std::mutex mutex;
inline Id observedEpoch{},at{};
inline Evidence latest{};
inline std::array<std::atomic<Id>,2> starts{},contactWaits{},handbacks{};
inline Key returned{}; // script thread only
inline std::array<std::map<std::string,Id>,2> waits;
inline std::mutex waitsMutex;
inline void Wait(bool host,const char* reason){
    std::lock_guard lock(waitsMutex);
    ++waits[host][reason?reason:"unspecified"];
}
inline bool Start(const Key& key){
    const auto old=published.load();
    if(old.key==key)return false;
    published.store({key,++nextEpoch});return true;
}
inline void Observe(const Watch& w,Id frame,Id now,const placement_clock::Match& sample){
    std::unique_lock lock(mutex,std::try_to_lock);
    if(!lock||published.load().epoch!=w.epoch)return;
    if(observedEpoch!=w.epoch){latest={};observedEpoch=w.epoch;}
    const auto previous=latest.frame;latest.Observe(frame,sample);if(previous!=latest.frame)at=now;
}
inline bool Confirmed(Key key,Id now){
    const auto watch=published.load();if(watch.key!=key||!watch.epoch)return false;
    std::unique_lock lock(mutex,std::try_to_lock);
    return lock&&watch.epoch==observedEpoch&&latest.confirmed&&now>=at&&now-at<=50;
}
inline std::string Json(){
    decltype(waits) reasons;
    {std::lock_guard lock(waitsMutex);reasons=waits;}
    std::ostringstream out;out<<"[";
    for(unsigned i=0;i<2;++i){
        if(i)out<<',';
        out<<"{\"observer\":\""<<(i?"host":"guest")<<"\",\"starts\":"<<starts[i].load()
           <<",\"contactWaits\":"<<contactWaits[i].load()<<",\"drawHandbacks\":"<<handbacks[i].load()<<",\"waitsByReason\":{";
        {bool comma=false;
         for(const auto& [reason,count]:reasons[i]){if(comma)out<<',';comma=true;out<<std::quoted(reason)<<':'<<count;}}
        out<<"}}";
    }
    out<<']';return out.str();
}
}
