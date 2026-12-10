#pragma once
#include "hit_visual_record.hpp"
#include <mutex>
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
};
inline std::mutex sampleMutex;
inline std::array<EmitterSample,256> samples{};
inline Id totalSamples{};
template<class Live> inline void SampleFrame(Id frame,Live live){
    std::lock_guard lock(sampleMutex);
    for(auto& s:samples){
        if(!s.group||frame<=s.frame||frame-s.frame>4)continue;
        auto* alive=frame-s.frame==1?&s.next:frame-s.frame==4?&s.fourth:nullptr;
        if(alive&&*alive<0)*alive=live(s.slot,s.generation,s.group)?1:0;
    }
}
inline void RecordEmitter(const EmitterSample& sample){
    std::lock_guard lock(sampleMutex);
    samples[totalSamples++%samples.size()]=sample;
}
inline std::string EmitterStatus(){
    std::ostringstream o;
    decltype(samples) snapshot;
    Id count{};
    {std::lock_guard lock(sampleMutex);snapshot=samples;count=totalSamples;}
    o<<"{\"total\":"<<count<<",\"rows\":[";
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
         <<",\"generation\":"<<s.generation<<",\"aliveNext\":"<<s.next<<",\"aliveFourth\":"<<s.fourth<<'}';
    }
    o<<"]}";
    return o.str();
}
}
