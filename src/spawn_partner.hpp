#pragma once
#include "motion_snapshot.hpp"
#include "session_evidence.hpp"
#include "lib/join-run/native_memory.hpp"

namespace standalone::spawn_partner {
using Id=std::uint64_t;
using native_join::native::Handle;
struct Pair {
    Id scope{},host{},guest{},session{},ticket{},lease{},look{};
    native_join::Place place{};
    Handle local{},partner{};
    bool operator==(const Pair&)const=default;
};
struct Sample {
    Pair pair{};
    Id received{},epoch{};
    unsigned stream{},life{},sequence{};
    evidence::Point point{};
    bool alive{},cached{};
};
inline MotionSnapshot<Sample> latest;
// Never relabel an undelivered old state with a new binding or encounter.
struct Publisher {
    Id epoch{},version{},lease{};
    unsigned sequence{};
    void Publish(const Sample& s){
        if(epoch!=s.epoch||sequence!=s.sequence){
            epoch=s.epoch;sequence=s.sequence;version=s.pair.scope;lease=s.pair.lease;
        }
        if(s.pair.scope==version&&s.pair.lease==lease)latest.Store(s);
    }
};
template<class Link,class Session,class Lease>
bool Matches(const Sample& s,const Link& link,Id version,Id now,const Session& session,const Lease& lease,
             Handle local,Handle partner){
    const auto& b=s.pair;
    return !native_join::practiceProfile&&link.host&&link.Fresh(now)&&link.hostBoot==b.host&&link.joinBoot==b.guest&&link.run==b.place.start&&
        session.isHost&&session.host==b.host&&session.guest==b.guest&&session.ticket==lease.ticket&&
        b==Pair{version,session.host,session.guest,session.serial,lease.ticket,lease.traceId,lease.look,
                lease.place,local,partner}&&lease.local==local&&lease.partner==partner;
}

// Only the player frame publishes. Raw coordinates come from the physical
// owner, before playback interpolation. A missing update withdraws the proof.
template<class Session,class Lease,class Remote>
Sample Capture(Id version,const Session& session,const Lease& lease,const Remote& r){
    if(!session.isHost||session.ticket!=lease.ticket||lease.place!=r.owner.place||lease.look!=r.owner.look)return {};
    Sample s{{version,session.host,session.guest,session.serial,session.ticket,lease.traceId,lease.look,
              lease.place,lease.local,lease.partner},r.received,r.spawnEpoch,r.owner.stream,r.lifeStartSeq,r.seq,
             {},r.ownerAlive,r.cachedLocator};
    const auto& p=r.ownerLocator.position;
    const auto& q=r.ownerLocator.rotation;
    if(native_join::ValidBody({{p[0],p[1],p[2],1,q[0],q[1],q[2],q[3]}}))s.point=evidence::Point::From(p);
    return s;
}
inline const char* CheckSample(const Sample& s,Id now){
    const auto& b=s.pair;
    if(!b.scope||!b.host||!b.guest||b.host==b.guest||!b.session||!b.ticket||!b.lease||!b.look||
       !b.place.start||!b.place.node||!b.place.sub||!b.local.slot||!b.local.generation||
       !b.partner.slot||!b.partner.generation||b.local.slot==b.partner.slot||
       !s.stream||!s.life||!s.sequence||!s.epoch)return "missing identity";
    if(!s.alive)return "dead owner";
    if(s.cached)return "cached position";
    if(!s.received||now<s.received||now-s.received>native_join::ReplicaReportMs)return "stale position";
    if(!s.point.known||!(std::abs(s.point.x)<100000&&std::abs(s.point.y)<100000&&std::abs(s.point.z)<100000))
        return "invalid position";
    return nullptr;
}
struct Probe {
    Sample sample{};
    Id stamp{},region{},pass{},locator{};
    void* vm{};
    const char* refused{};
    // Check both ends of the native locator call. No wait, network service or
    // dependence on the state of either journal.
    template<class Current,class Frame>
    Id Begin(void* context,Id key,Id state,Id now,Current current,Frame frame){
        *this={};vm=context;region=key;pass=state;
        stamp=latest.Read(sample);
        if(!vm||!key||state>2||!stamp)refused="missing probe";
        else if((refused=CheckSample(sample,now))==nullptr){
            if(!current(sample)||stamp!=latest.stamp.load())refused="unverified pair";
            else if(!(locator=frame(sample.point)))refused="missing locator";
        }
        return locator;
    }
    template<class Current>
    const char* Decide(void* context,Id key,Id state,Id frame,Id stock,Id p1,Id p2,Id now,Current current)const{
        if(!context||context!=vm||!key||key!=region||state!=pass||frame!=locator)return "changed probe";
        if(stock>1||p1>2||p2>2||state>2)return "invalid reply";
        if(state==2)return "stock retry";
        if(stock)return "stock occupied";
        if(refused)return refused;
        if(!frame||p2==2)return "unknown partner";
        if(!p2)return "partner outside";
        if(auto why=CheckSample(sample,now))return why;
        if(!current(sample)||stamp!=latest.stamp.load())return "changed sample or pair";
        return nullptr;
    }
};
inline thread_local Probe pending;
}
