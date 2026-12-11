#pragma once
#include "hit_visual_record.hpp"
#include <mutex>
#include <atomic>
#include <sstream>

namespace standalone::hit_visuals {
struct EmitterSample {
    Key key{};
    unsigned ordinal{};
    Id group{},frame{};
    Id slot{},trace{},pellet{};
    unsigned generation{};
    const char* source{"observer"};
    int next{-1},fourth{-1};
    Id tick{},caller{},attempt{};
    Vec world{};
    std::array<float,4> rotation{};
    int returnedOut{-1};
    int nativeLine{};
    Id ownerSlot{};
    unsigned ownerGeneration{};
    int ownerMatchesVictim{-1};
    Id ownerActorSlot{};
    unsigned ownerActorGeneration{};bool candidateLive{};
    std::array<unsigned,4> producerSites{};
};
inline std::mutex sampleMutex;
enum class SampleLane : unsigned {Scoped,Observer,Nearby};
constexpr unsigned LaneCapacity=256;
inline std::array<std::array<EmitterSample,LaneCapacity>,3> samples{};
inline std::array<Id,3> laneWrites{};
inline Id serviceFrame{};
struct HitWindow {
    Id ticket{},trace{},at{};
    Vec point{};
    Key key{};
    unsigned spawns{},unreadable{},nearby{},scopedCalls{};
    Id victimSlot{};
    unsigned victimGeneration{};
};
constexpr Id CandidateMs=hit_candidates::StockWindowMs;
inline std::array<HitWindow,96> windows{};
inline Id windowWrites{},activeEvictions{},candidateCalls{};
inline std::atomic<Id> watchUntil{};
inline void OpenWindow(Id ticket,Id trace,Id now,Vec point,Id victimSlot,unsigned victimGeneration){
    std::lock_guard lock(sampleMutex);
    for(auto& w:windows)if(w.ticket==ticket){
        if(trace)w.trace=trace;
        return;
    }
    auto& row=windows[windowWrites++%windows.size()];
    if(row.ticket&&now>=row.at&&now-row.at<=CandidateMs)++activeEvictions;
    row={ticket,trace,now,point};
    row.victimSlot=victimSlot;row.victimGeneration=victimGeneration;
    watchUntil.store((std::max)(watchUntil.load(),now+CandidateMs),std::memory_order_release);
}
inline void ScopedEntry(Id trace,Id ticket,Id now){
    std::lock_guard lock(sampleMutex);
    for(auto& w:windows)if(w.ticket&&now>=w.at&&now-w.at<=CandidateMs&&
        ((trace&&w.trace==trace)||(ticket&&w.ticket==ticket)))++w.scopedCalls;
}
inline void SignWindow(Id ticket,const Key& key){
    std::lock_guard lock(sampleMutex);
    for(auto& w:windows)if(w.ticket==ticket){
        w.key=key;
        for(auto& s:samples[unsigned(SampleLane::Nearby)])if(s.pellet==ticket){s.key=key;s.trace=w.trace;}
        return;
    }
}
inline void StoreEmitter(EmitterSample sample,SampleLane lane){
    auto i=unsigned(lane);
    sample.frame=serviceFrame;
    samples[i][laneWrites[i]++%LaneCapacity]=sample;
}
inline void RecordEmitter(EmitterSample sample,SampleLane lane=SampleLane::Scoped){
    std::lock_guard lock(sampleMutex);
    StoreEmitter(sample,lane);
}
template<class Producer> inline void NearbySpawn(EmitterSample sample,bool located,Producer producer){
    std::lock_guard lock(sampleMutex);
    sample.attempt=++candidateCalls;
    bool sampled=false;
    for(auto& w:windows){
        if(!w.ticket||sample.tick<w.at||sample.tick-w.at>CandidateMs)continue;
        ++w.spawns;
        if(!located){++w.unreadable;continue;}
        float squared=0;
        for(unsigned i=0;i<3;++i){const float d=sample.world[i]-w.point[i];squared+=d*d;}
        if(!(squared<=4.f))continue;
        if(!sampled){sample.producerSites=producer();sampled=true;}
        sample.ownerMatchesVictim=sample.ownerActorSlot&&sample.ownerActorGeneration&&w.victimSlot&&w.victimGeneration
            ?int(sample.ownerActorSlot==w.victimSlot&&sample.ownerActorGeneration==w.victimGeneration):-1;
        ++w.nearby;sample.key=w.key;sample.trace=w.trace;sample.pellet=w.ticket;
        StoreEmitter(sample,SampleLane::Nearby);
    }
}
inline bool CompanionAtImpact(Id ticket,Id now,Id group,const Vec& impact){
    std::unique_lock lock(sampleMutex,std::try_to_lock);if(!lock)return false;
    for(const auto& s:samples[unsigned(SampleLane::Nearby)]){
        if(!s.candidateLive||s.pellet!=ticket||s.frame!=serviceFrame||s.tick!=now||s.group==group)continue;
        float d2{};for(unsigned i=0;i<3;++i){const auto d=s.world[i]-impact[i];d2+=d*d;}
        if(d2<=.0001f)return true;
    }
    return false;
}
template<class Live> inline void SampleFrame(Id frame,Live live){
    std::lock_guard lock(sampleMutex);
    serviceFrame=frame;
    for(auto& lane:samples)for(auto& s:lane){
        if(!s.group||frame<=s.frame||frame-s.frame>4)continue;
        auto* alive=frame-s.frame==1?&s.next:frame-s.frame==4?&s.fourth:nullptr;
        if(alive&&*alive<0)*alive=live(s.slot,s.generation,s.group)?1:0;
    }
}
inline std::string EmitterStatus(){
    std::ostringstream o;
    std::vector<EmitterSample> snapshot;
    snapshot.reserve(3*LaneCapacity);
    decltype(windows) hits{};
    decltype(laneWrites) counts{};
    Id windowCount{},earlyLoss{};
    {std::lock_guard lock(sampleMutex);
        for(unsigned i=0;i<samples.size();++i)for(const auto& s:samples[i])
            if(s.group&&(i!=unsigned(SampleLane::Nearby)||s.key.damage))snapshot.push_back(s);
        counts=laneWrites;hits=windows;windowCount=windowWrites;earlyLoss=activeEvictions;
    }
    o<<"{\"total\":"<<counts[0]+counts[1]+counts[2]<<",\"retention\":{";
    constexpr const char* names[]={"scoped","observer","nearby"};
    for(unsigned i=0;i<counts.size();++i){
        if(i)o<<',';
        o<<'\"'<<names[i]<<"\":{\"written\":"<<counts[i]<<",\"overwritten\":"<<(counts[i]>LaneCapacity?counts[i]-LaneCapacity:0)<<'}';
    }
    o<<"},\"windowOverwrites\":"<<(windowCount>hits.size()?windowCount-hits.size():0)
     <<",\"activeWindowEvictions\":"<<earlyLoss<<",\"signedWindows\":[";
    bool first=true;
    for(const auto& w:hits)if(w.key.damage){
        if(!first)o<<',';first=false;
        o<<"{\"ticket\":"<<w.ticket<<",\"trace\":"<<w.trace<<",\"damageSerial\":"<<w.key.damage
         <<",\"hostBoot\":"<<w.key.scope.hostBoot<<",\"guestBoot\":"<<w.key.scope.guestBoot
         <<",\"startMs\":"<<w.at<<",\"worldPoint\":["<<w.point[0]<<','<<w.point[1]<<','<<w.point[2]
         <<"],\"outsideSpawnCalls\":"<<w.spawns<<",\"poseUnreadable\":"<<w.unreadable<<",\"nearbyCandidates\":"<<w.nearby<<",\"scopedCalls\":"<<w.scopedCalls<<'}';
    }
    o<<"],\"rows\":[";
    bool comma=false;
    for(const auto& s:snapshot){
        if(!s.group)continue;
        const auto& k=s.key;
        if(comma)o<<',';
        comma=true;
        o<<"{\"hostBoot\":"<<k.scope.hostBoot<<",\"guestBoot\":"<<k.scope.guestBoot<<",\"run\":"<<k.scope.run
         <<",\"encounter\":"<<k.scope.encounter<<",\"hostShot\":"<<(k.host?"true":"false")
         <<",\"spawner\":"<<k.target.spawner<<",\"occurrence\":"<<k.target.occurrence
         <<",\"hostEnemy\":"<<k.target.hostId<<",\"guestEnemy\":"<<k.target.guestId<<",\"ownerGeneration\":"<<k.generation
         <<",\"damageSerial\":"<<k.damage<<",\"child\":"<<k.child<<",\"ordinal\":"<<s.ordinal
         <<",\"trace\":"<<s.trace<<",\"pellet\":"<<s.pellet<<",\"source\":\""<<s.source<<"\""
         <<",\"resource\":"<<s.group<<",\"frame\":"<<s.frame<<",\"slot\":"<<s.slot
         <<",\"generation\":"<<s.generation<<",\"atMs\":"<<s.tick<<",\"callerRva\":"<<s.caller<<",\"stockLine\":"<<s.nativeLine
         <<",\"returnedOut\":"<<(s.returnedOut<0?"null":s.returnedOut?"true":"false")<<",\"candidateCall\":"<<s.attempt
         <<",\"candidateWorld\":["<<s.world[0]<<','<<s.world[1]<<','<<s.world[2]<<"],\"candidateRotation\":["<<s.rotation[0]<<','<<s.rotation[1]<<','<<s.rotation[2]<<','<<s.rotation[3]<<']'
         <<",\"aliveNext\":"<<s.next<<",\"aliveFourth\":"<<s.fourth;
        if(s.attempt){
            o<<",\"spawnOwnerSlot\":"<<s.ownerSlot<<",\"spawnOwnerGeneration\":"<<s.ownerGeneration
             <<",\"spawnOwnerMatchesVictim\":"<<s.ownerMatchesVictim<<",\"producerRvas\":[";
            bool firstSite=true;
            for(const auto site:s.producerSites)if(site){if(!firstSite)o<<',';firstSite=false;o<<site;}
            o<<']';
        }
        o<<'}';
    }
    o<<"]}";
    return o.str();
}
}
