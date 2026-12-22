#pragma once
#include "trace_options.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <ostream>
#include <type_traits>
#include <algorithm>

namespace standalone::evidence {
using Id=std::uint64_t;
struct Point {
    float x{},y{},z{};
    bool known{};
    bool operator==(const Point&)const=default;
    template<class V> static Point From(const V& v){
        if(!std::isfinite(v[0])||!std::isfinite(v[1])||!std::isfinite(v[2]))return {};
        return {v[0],v[1],v[2],true};
    }
    float Distance(Point p)const{
        return std::hypot(x-p.x,y-p.y,z-p.z);
    }
    void Json(std::ostream& o)const{
        if(!known)o<<"null";else o<<'['<<x<<','<<y<<','<<z<<']';
    }
};
inline void Distance(std::ostream& o,Point a,Point b){
    if(a.known&&b.known&&std::isfinite(a.Distance(b)))o<<a.Distance(b);else o<<"null";
}
// All writers, including native callbacks, abandon a contested slot. Serialize
// a private snapshot, never the live array under the writer lock.
template<class Row,unsigned N> struct History {
    std::mutex guard;
    std::array<Row,N> rows{};
    unsigned count{};
    std::atomic<unsigned> missed{};
    template<class Fn> bool Edit(Fn edit){
        std::unique_lock lock(guard,std::try_to_lock);
        if(!lock){++missed;return false;}
        edit();return true;
    }
    void Add(Row e){Edit([&]{rows[count++%N]=e;});}
    void Json(std::ostream& out){
        unsigned end;
        std::array<Row,N> copy;
        {std::lock_guard lock(guard);copy=rows;end=count;}
        const unsigned start=end>N?end-N:0;
        out<<"{\"missed\":"<<missed.load()<<",\"overwritten\":"<<start<<",\"records\":[";
        for(unsigned i=start;i<end;++i){if(i!=start)out<<',';copy[i%N].Json(out);}
        out<<"]}";
    }
};
struct Write {
    Id at{},actor{},caller{};const char* writer{};
    Point before{},target{};
    void Json(std::ostream& o)const{
        o<<"{\"at\":"<<at<<",\"actor\":"<<actor<<",\"writer\":\""<<writer<<"\",\"callerRva\":"<<caller<<",\"from\":";
        before.Json(o);o<<",\"to\":";target.Json(o);o<<",\"distance\":";Distance(o,before,target);o<<'}';
    }
};
inline History<Write,256> physical;
inline History<Write,64> jumps;
struct Spawn {
    Id scope{},spawner{},ordinal{},hostId{},localId{},at{},sampleAt{};
    bool host{};
    Point position{},p1{},p2{},sample{};
    Id constructorAt{};
    Point constructor{};
    bool repair{};
    void Json(std::ostream& o)const{
        o<<"{\"scope\":"<<scope<<",\"spawner\":"<<spawner<<",\"occurrence\":"<<ordinal<<",\"hostId\":"<<hostId
         <<",\"localId\":"<<localId<<",\"at\":"<<at<<",\"host\":"<<host<<",\"position\":";
        position.Json(o);o<<",\"player\":";p1.Json(o);o<<",\"partner\":";p2.Json(o);
        o<<",\"playerDistance\":";Distance(o,position,p1);o<<",\"partnerDistance\":";Distance(o,position,p2);
        o<<",\"firstSampleAt\":"<<sampleAt<<",\"firstHostSample\":";sample.Json(o);
        o<<",\"constructorAt\":"<<constructorAt<<",\"constructorPosition\":";constructor.Json(o);
        o<<",\"repair\":"<<repair<<",\"firstLandingAt\":"<<(host?0:at)<<",\"firstLanding\":";
        (host?Point{}:position).Json(o);
        o<<",\"placementError\":";Distance(o,position,sample);o<<'}';
    }
};
struct Spawns:History<Spawn,256> {
    void Constructor(Spawn e,bool repair){
        e.constructorAt=e.at;e.constructor=e.position;e.repair=repair;
        e.at=0;e.position={};Note(e);
    }
    template<class Key,class Position> void Landing(Id scope,const Key& key,Id local,Id host,Id now,const Position& position){
        const auto point=Point::From(position);
        if(point.known)Note({scope,key.spawner,key.occurrence,host,local,now,0,false,point});
    }
    // Cache recent sample slots to avoid a roster scan on each motion packet.
    std::array<unsigned,128> samples{};
    // The first packet can precede construction or arrive after the first draw.
    void Note(Spawn e){
        if(!trace_options::placement)return;
        Edit([&]{
            auto& slot=samples[(e.spawner^e.ordinal)%samples.size()];
            if(e.sampleAt&&slot){
                const auto& old=rows[slot-1];
                if(old.sampleAt&&old.scope==e.scope&&old.spawner==e.spawner&&old.ordinal==e.ordinal&&
                   old.hostId==e.hostId&&(!old.localId||!e.localId||old.localId==e.localId))return;
            }
            for(unsigned i=0;i<(std::min)(count,256u);++i){
                auto& r=rows[(count-1-i)%256];
                if(r.scope!=e.scope||r.spawner!=e.spawner||r.ordinal!=e.ordinal||r.host!=e.host||
                   (r.hostId&&e.hostId&&r.hostId!=e.hostId)||(r.localId&&e.localId&&r.localId!=e.localId))continue;
                if(e.sampleAt)slot=(count-1-i)%256+1;
                if(e.hostId&&!r.hostId)r.hostId=e.hostId;
                if(e.localId&&!r.localId)r.localId=e.localId;
                if(e.constructorAt&&!r.constructorAt){
                    r.constructorAt=e.constructorAt;r.constructor=e.constructor;r.repair=e.repair;
                }
                if(e.at&&!r.at){r.at=e.at;r.localId=e.localId;r.position=e.position;r.p1=e.p1;r.p2=e.p2;}
                if(e.sampleAt&&!r.sampleAt){r.sampleAt=e.sampleAt;r.sample=e.sample;}
                return;
            }
            if(e.sampleAt)slot=count%256+1;
            rows[count++%256]=e;
        });
    }
};
inline Spawns spawns;
}
