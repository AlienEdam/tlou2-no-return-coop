#pragma once
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string>
#include "native-join-run/body.hpp"

namespace standalone::body_read {
using native_join::Body;
// Retail +0x133db30 composes the actor's parent locator with its local locator
// and adds the two positions with all four lanes. An actor attached to a parent
// object reads back w near 2, and a rotated parent also leaks its rotation term
// into that lane. R7's encounter play: P2's own position failed
// validation for 8,373 frames, so P2 never reported a ready body and neither PC
// created a partner. The w lane carries no position, so it is fixed at 1, as the
// earlier online pose decoders already do.
enum Fault : unsigned {Unresolved,Exception,Moved,NonFinite,Range,Rotation,FaultCount};
inline constexpr std::array<const char*,FaultCount> Names{"unresolved","exception","moved","nonFinite","range","rotation"};
inline bool LaneNeedsFix(const Body& b){return !(std::abs(b.v[3])<=1.01f);}
inline void FixLane(Body& b){b.v[3]=1.f;}
// After FixLane. Returns FaultCount when the body is valid.
inline Fault Classify(const Body& b) {
    for(float v:b.v)if(!std::isfinite(v))return NonFinite;
    for(unsigned i=0;i<3;++i)if(std::abs(b.v[i])>100000.f)return Range;
    const auto& p=b.v;const float n=p[4]*p[4]+p[5]*p[5]+p[6]*p[6]+p[7]*p[7];
    return n>0.95f&&n<1.05f?FaultCount:Rotation;
}
struct Counters {
    std::atomic<std::uint64_t> reads{},valid{},laneFixed{};
    std::array<std::atomic<std::uint64_t>,FaultCount> faults{};
    std::atomic<unsigned> lastFault{FaultCount};
    std::array<std::atomic<std::uint32_t>,8> lastBad{},lastRawLane{};
    void Read(){reads.fetch_add(1,std::memory_order_relaxed);}
    void Lane(const Body& raw){
        laneFixed.fetch_add(1,std::memory_order_relaxed);
        for(unsigned i=0;i<8;++i)lastRawLane[i]=std::bit_cast<std::uint32_t>(raw.v[i]);
    }
    void Fail(Fault f,const Body* b=nullptr){
        faults[f].fetch_add(1,std::memory_order_relaxed);lastFault=f;
        if(b)for(unsigned i=0;i<8;++i)lastBad[i]=std::bit_cast<std::uint32_t>(b->v[i]);
    }
    void Ok(){valid.fetch_add(1,std::memory_order_relaxed);}
    static std::string Floats(const std::array<std::atomic<std::uint32_t>,8>& a){
        std::string s="[";
        for(unsigned i=0;i<8;++i){
            const float f=std::bit_cast<float>(a[i].load());
            if(i)s+=',';
            s+=std::isfinite(f)?std::to_string(f):std::string("null");
        }
        return s+"]";
    }
    std::string Json() const {
        std::string out="{\"reads\":"+std::to_string(reads.load())+",\"valid\":"+std::to_string(valid.load())+
            ",\"laneFixed\":"+std::to_string(laneFixed.load());
        for(unsigned i=0;i<FaultCount;++i)out+=",\""+std::string(Names[i])+"\":"+std::to_string(faults[i].load());
        const auto f=lastFault.load();
        out+=",\"lastFault\":\""+std::string(f<FaultCount?Names[f]:"none")+"\",\"lastBad\":"+Floats(lastBad)+
            ",\"lastRawLane\":"+Floats(lastRawLane);
        return out+"}";
    }
};
inline Counters local;
}
