// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <ostream>

namespace standalone::host_timing {
using Point=std::array<float,3>;
using Feet=std::array<std::optional<Point>,2>;
struct Measurements {
    std::optional<std::uint32_t> body,animation;
    std::optional<std::int32_t> difference;
    std::uint64_t delay{},stallFrame{};
    std::optional<float> step;
    std::array<std::optional<float>,2> footTravel;
    Feet feet{};
    unsigned moving{},stalls{},started{},finished{},cut{},large{},missing{};
    bool matched{},stall{};
};
struct MotionMeter {
    struct Sample {std::uint64_t frame{},us{};Point p{};};
    std::array<Sample,13> window{};
    unsigned next{},moving{},stalls{};
    void Add(Sample s,Measurements& row){
        if(next&&window[(next-1)%window.size()].frame+1!=s.frame)next=0;
        window[next++%window.size()]=s;
        if(next>=window.size()){
            const auto& a=window[next%window.size()];const auto& b=s;
            const auto& p=window[(next+5)%window.size()];const auto& q=window[(next+6)%window.size()];
            if(b.us>a.us&&b.us-a.us<=400000&&q.us>p.us){
                const auto speed=[](const Sample& x,const Sample& y){
                    return 1.e6*std::hypot(y.p[0]-x.p[0],y.p[2]-x.p[2])/double(y.us-x.us);
                };
                const double v=speed(a,b);
                if(v>=.8&&v<=9.){
                    row.stallFrame=q.frame;row.stall=speed(p,q)<.1*v;
                    ++moving;if(row.stall)++stalls;
                }
            }
        }
    }
};
inline void WriteTiming(std::ostream& out,const Measurements& m){
    out<<",\"timing\":{\"mode\":\""<<(m.matched?"matched":"newest")<<"\",\"bodyCaptureUs\":";
    if(m.body)out<<*m.body;else out<<"null";
    out<<",\"animationCaptureUs\":";
    if(m.animation)out<<*m.animation;else out<<"null";
    out<<",\"bodyMinusAnimationUs\":";
    if(m.difference)out<<*m.difference;else out<<"null";
    out<<",\"displayDelayUs\":";if(m.body)out<<m.delay;else out<<"null";
    out<<",\"handbackStepM\":";
    if(m.step)out<<*m.step;else out<<"null";
    out<<",\"movingFrames\":"<<m.moving<<",\"stalledFrames\":"<<m.stalls<<",\"stallWindowFrame\":"<<m.stallFrame
       <<",\"stalled\":"<<(m.stall?"true":"false")<<",\"blendsStarted\":"<<m.started<<",\"blendsFinished\":"<<m.finished
       <<",\"blendsCutShort\":"<<m.cut<<",\"largeCorrections\":"<<m.large<<",\"missingHandbackRig\":"<<m.missing
       <<",\"footWorld\":[";
    for(unsigned i=0;i<2;++i){
        if(i)out<<',';
        if(m.feet[i]){const auto& p=*m.feet[i];out<<'['<<p[0]<<','<<p[1]<<','<<p[2]<<']';}else out<<"null";
    }
    out<<"],\"inferredPlantedTravelM\":[";
    for(unsigned i=0;i<2;++i){if(i)out<<',';if(m.footTravel[i])out<<*m.footTravel[i];else out<<"null";}
    out<<"]}";
}
}
