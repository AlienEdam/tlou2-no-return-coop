#pragma once
#include "r97_commands.hpp"
#include "ordinary_transition.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <sstream>

namespace standalone::infected_playback_trace {
using Id=std::uint64_t;
enum class Stage {Captured, Received, Applied, Blended, Missing, Rig, Time, Root, SharedMeleeRoot};
struct Point {Id tick{};std::uint32_t sourceUs{};};
struct Row {
    enemy_death::Identity body{};
    bool host{};
    Id touched{},captured{},received{},applied{},interpolated{},missing{},rig{},time{},roots{},maxGapMm{};
    Point peak{},lastPose{},nearestPose{};
    Id sharedMeleeFrames{},firstSharedTick{},lastSharedTick{},lastSharedMove{};
};
inline Id Distance(Id a,Id b){return a>b?a-b:b-a;}
class Journal {
    static constexpr unsigned Limit=64;
    std::array<Row,Limit> saved_{};
    std::array<unsigned,32> active_{};
    unsigned count_{};
    Id serial_{};
    std::mutex lock_;
    std::atomic<Id> skipped_{};
    static void Nearest(Row& r,Point p){
        if(r.peak.tick&&p.tick&&(!r.nearestPose.tick||Distance(p.tick,r.peak.tick)<Distance(r.nearestPose.tick,r.peak.tick)))
            r.nearestPose=p;
    }
public:
    void Bind(std::span<const r97_commands::Actor> jobs,bool host,Id scope){
        std::lock_guard guard(lock_);
        const unsigned oldCount=count_;
        count_=0;
        for(const auto& job:jobs){
            if(!job.ordinaryTwin||job.human||job.key.scope!=scope||count_==active_.size())continue;
            const enemy_death::Identity id{job.room,scope,job.key.spawner,host?job.id:job.peerId,host?job.peerId:job.id,
                                          job.look,job.key.occurrence,job.actor,job.generation};
            if(!id)continue;
            auto matches=[&](const Row& row){return row.host==host&&row.body==id;};
            unsigned index=count_<oldCount?active_[count_]:Limit;
            if(index==Limit||!matches(saved_[index])){
                auto at=std::find_if(saved_.begin(),saved_.end(),matches);
                if(at==saved_.end()){
                    at=std::min_element(saved_.begin(),saved_.end(),[](const Row& a,const Row& b){return a.touched<b.touched;});
                    *at={};at->body=id;at->host=host;
                }
                index=static_cast<unsigned>(at-saved_.begin());
            }
            saved_[index].touched=++serial_;
            active_[count_++]=index;
        }
    }
    // Animation and network callbacks only read the supplied identity and update a fixed-size row.
    // They drop a contended observation. The existing status writer takes a copy for formatting.
    template<class Map> void Note(const Map& m,bool host,Stage stage,Point at,Id detail=0){
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard){skipped_.fetch_add(1,std::memory_order_relaxed);return;}
        for(unsigned n=0;n<count_;++n){
            auto& r=saved_[active_[n]];const auto& k=r.body;
            if(r.host!=host||k.scope!=m.scope||k.actor!=m.actor||k.generation!=m.generation||k.look!=m.look||
               k.spawner!=m.spawner||k.occurrence!=m.occurrence||k.hostId!=(host?m.id:m.peerId)||k.guestId!=(host?m.peerId:m.id))continue;
            switch(stage){
            case Stage::Captured: ++r.captured;break;
            case Stage::Received: ++r.received;break;
            case Stage::Blended: ++r.interpolated;[[fallthrough]];
            case Stage::Applied: ++r.applied;r.lastPose=at;Nearest(r,at);break;
            case Stage::Missing: ++r.missing;break;
            case Stage::Rig: ++r.rig;break;
            case Stage::Time: ++r.time;break;
            case Stage::SharedMeleeRoot:
                ++r.sharedMeleeFrames;
                if(!r.firstSharedTick||at.tick<r.firstSharedTick)r.firstSharedTick=at.tick;
                if(at.tick>=r.lastSharedTick){r.lastSharedTick=at.tick;r.lastSharedMove=detail;}
                break;
            case Stage::Root:
                ++r.roots;
                if(!r.peak.tick||detail>r.maxGapMm){
                    r.maxGapMm=detail;r.peak=at;r.nearestPose={};Nearest(r,r.lastPose);
                }
                break;
            }
            return;
        }
    }
    std::string Json(){
        decltype(saved_) rows;
        {std::lock_guard guard(lock_);rows=saved_;}
        std::ostringstream out;
        out<<"{\"skippedBusy\":"<<skipped_.load(std::memory_order_relaxed)<<",\"actors\":[";
        bool comma=false;
        for(const auto& r:rows){
            if(!r.body)continue;
            if(comma)out<<',';
            comma=true;
            const auto& k=r.body;
            out<<"{\"hostBoot\":"<<k.room.hostBoot<<",\"guestBoot\":"<<k.room.guestBoot<<",\"run\":"<<k.room.run<<",\"encounter\":"<<k.room.encounter
               <<",\"book\":"<<k.room.book<<",\"spawner\":"<<k.spawner<<",\"occurrence\":"<<k.occurrence<<",\"hostId\":"<<k.hostId<<",\"guestId\":"<<k.guestId
               <<",\"role\":\""<<(r.host?"host":"guest")<<"\",\"captured\":"<<r.captured<<",\"received\":"<<r.received<<",\"applied\":"<<r.applied
               <<",\"interpolated\":"<<r.interpolated<<",\"missingFreshPose\":"<<r.missing<<",\"rigRefused\":"<<r.rig<<",\"timeRefused\":"<<r.time
               <<",\"physicalMeleeRootFrames\":"<<r.sharedMeleeFrames<<",\"firstPhysicalRootTick\":"<<r.firstSharedTick
               <<",\"lastPhysicalRootTick\":"<<r.lastSharedTick<<",\"lastPhysicalRootMove\":"<<r.lastSharedMove
               <<",\"rootChecks\":"<<r.roots<<",\"maxRemainingMm\":"<<r.maxGapMm<<",\"rootTickAtPeak\":"<<r.peak.tick<<",\"rootSourceUs\":"<<r.peak.sourceUs
               <<",\"nearestPoseTick\":"<<r.nearestPose.tick<<",\"nearestPoseSourceUs\":"<<r.nearestPose.sourceUs<<'}';
        }
        out<<"],\"transitions\":"<<ordinary_transition::journal.Json()<<'}';return out.str();
    }
};
inline Journal journal;
}

