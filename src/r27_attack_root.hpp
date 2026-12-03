#pragma once
#include <windows.h>
#include "world-sync/native-enemy-candidate-v15/types.hpp"
#include "world-sync/native-enemy-candidate-v15/pose_wire.hpp"
#include "r97_roots.hpp"

namespace standalone::r27_attack_root {
struct Key {
    std::uint64_t scope{},spawner{};
    std::uint16_t ordinal{};
    std::uint64_t look{},episode{},name{},hostId{},guestId{};
    bool operator==(const Key&)const=default;
};

// The physical position and the final animation job have different sample times. An
// animation offset belongs to one signed attack and is evaluated on P1's source clock.
class History {
    struct Point {std::uint32_t us{};nr_enemy::Clock observed{};r97_roots::Pose pose{};};
    struct Track {
        Key key{};std::uint32_t generation{},lastUs{};std::uint64_t sequence{},lastObserved{};
        std::array<Point,32> points{};unsigned next{},count{};
    };
    mutable SRWLOCK lock_=SRWLOCK_INIT;
    std::array<Track,64> tracks_{};
    std::uint64_t scope_{};
    static constexpr std::uint64_t LifeMs=150;
public:
    bool Push(std::uint64_t scope,const nr_enemy::Sample& sample,std::uint64_t now){
        const auto& a=sample.attack;
        if(!scope||!a.episode||!sample.poseReady||!nr_enemy::Valid(sample))return false;
        const auto age=static_cast<std::uint64_t>(sample.age)+(sample.capturedUs-a.capturedUs)/1000u;
        if(age>LifeMs||now<=age)return false;
        const Key key{scope,sample.spawner,sample.occurrence,sample.look,a.episode,a.name,a.hostId,a.guestId};
        AcquireSRWLockExclusive(&lock_);
        struct Unlock {SRWLOCK* p;~Unlock(){ReleaseSRWLockExclusive(p);}} unlock{&lock_};
        if(scope<scope_)return false;
        if(scope!=scope_){for(auto& track:tracks_)track.key={};scope_=scope;}
        Track* chosen=nullptr;
        for(auto& track:tracks_){
            if(track.key==key){chosen=&track;break;}
            if(!chosen&&(!track.key.episode||(now>=track.lastObserved&&now-track.lastObserved>LifeMs)))chosen=&track;
        }
        if(!chosen)return false;
        auto& t=*chosen;
        if(t.key==key&&(sample.sequence<=t.sequence||static_cast<std::int32_t>(a.capturedUs-t.lastUs)<=0))return false;
        if(t.key!=key||t.generation!=a.generation){t.key=key;t.generation=a.generation;t.count=0;t.next=0;}
        t.sequence=sample.sequence;t.lastUs=a.capturedUs;t.lastObserved=now-age;
        t.points[t.next]={a.capturedUs,now-age,{{a.relative.position[0],a.relative.position[1],a.relative.position[2],1},a.relative.rotation}};
        t.next=(t.next+1)%static_cast<unsigned>(t.points.size());
        if(t.count<t.points.size())++t.count;
        return true;
    }

    bool At(const Key& key,std::uint32_t sourceUs,std::uint32_t boundUs,std::uint64_t now,r97_roots::Pose& out)const{
        if(!key.scope||!key.episode||static_cast<std::int32_t>(sourceUs-boundUs)<0||!TryAcquireSRWLockShared(&lock_))return false;
        struct Unlock {SRWLOCK* p;~Unlock(){ReleaseSRWLockShared(p);}} unlock{&lock_};
        if(scope_!=key.scope)return false;
        const Track* track=nullptr;
        for(const auto& entry:tracks_)if(entry.key==key){track=&entry;break;}
        if(!track)return false;
        const Point *before=nullptr,*after=nullptr;
        std::uint32_t ahead=UINT32_MAX,behind=UINT32_MAX;
        for(unsigned i=0;i<track->count;++i){
            const auto& p=track->points[i];
            if(now<p.observed||now-p.observed>LifeMs||static_cast<std::int32_t>(p.us-boundUs)<0)continue;
            const auto earlier=sourceUs-p.us,later=p.us-sourceUs;
            if(earlier<=INT32_MAX&&earlier<behind){behind=earlier;before=&p;}
            if(later<=INT32_MAX&&later<ahead){ahead=later;after=&p;}
        }
        if(!before)return false;
        if(behind==0){out=before->pose;return true;}
        if(after&&behind<=80000&&ahead<=80000&&behind+ahead<=80000){
            const float amount=static_cast<float>(behind)/static_cast<float>(behind+ahead);
            out={nr_enemy::pose::Lerp4(before->pose.position,after->pose.position,amount),
                 nr_enemy::pose::Nlerp(before->pose.rotation,after->pose.rotation,amount)};
            return true;
        }
        // Allow bounded holds at the edges. Never project a joint through a missing phase.
        if(behind<=35000&&behind<=ahead){out=before->pose;return true;}
        if(ahead<=20000){out=after->pose;return true;}
        return false;
    }
};
inline History history;
inline bool At(const Key& key,std::uint32_t sourceUs,std::uint32_t boundUs,std::uint64_t now,r97_roots::Pose& out){
    return history.At(key,sourceUs,boundUs,now,out);
}
}
