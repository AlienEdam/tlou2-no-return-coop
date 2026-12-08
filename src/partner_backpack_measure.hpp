// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_backpack_track.hpp"
#include "partner_backpack_evidence.hpp"
#include <algorithm>
#include <mutex>
#include <ostream>

namespace standalone::partner_backpack::measure {
using backpack_track::Point;
using backpack_track::Sample;
using backpack_track::Stage;
using Rows=std::array<float,12>;
inline float Dot(Point a,Point b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Point Cross(Point a,Point b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
inline float Distance(Point a,Point b){for(unsigned i=0;i<3;++i)a[i]-=b[i];return std::sqrt(Dot(a,a));}
// A skin matrix moves bind-space vertices. Recover the joint's bind-space
// origin from the inverse bind, then transform that point with the submitted rows.
inline bool SkinOrigin(const Rows& inverse,const Rows& skin,const std::array<float,16>& world,Point& out){
    const Point x{inverse[0],inverse[4],inverse[8]},y{inverse[1],inverse[5],inverse[9]},z{inverse[2],inverse[6],inverse[10]};
    const Point translation{-inverse[3],-inverse[7],-inverse[11]};
    const float determinant=Dot(x,Cross(y,z));
    if(!std::isfinite(determinant)||std::abs(determinant)<1.e-7f)return false;
    const Point bind{Dot(translation,Cross(y,z))/determinant,Dot(x,Cross(translation,z))/determinant,Dot(x,Cross(y,translation))/determinant};
    Point model{};
    for(unsigned i=0;i<3;++i)model[i]=Dot({skin[4*i],skin[4*i+1],skin[4*i+2]},bind)+skin[4*i+3];
    for(unsigned i=0;i<3;++i)out[i]=world[12+i]+world[i]*model[0]+world[4+i]*model[1]+world[8+i]*model[2];
    return backpack_track::Bounded(out,100000);
}
struct Distribution {
    std::array<float,512> recent{};std::uint64_t count{};float maximum{};
    void Add(float v){recent[count%recent.size()]=v;if(!count||v>maximum)maximum=v;++count;}
    void Write(std::ostream& out)const{
        if(!count){out<<"{\"n\":0,\"p50\":null,\"p90\":null,\"max\":null}";return;}
        auto values=recent;const auto n=static_cast<unsigned>((std::min<std::uint64_t>)(count,values.size()));
        std::sort(values.begin(),values.begin()+n);
        out<<"{\"n\":"<<count<<",\"p50\":"<<values[(n-1)/2]<<",\"p90\":"<<values[(9*n+9)/10-1]<<",\"max\":"<<maximum<<'}';
    }
};
struct Phase {
    Distribution physicalHeight,ownerHeight,observerHeight,relativeError,worldError;
    Sample local{},owner{},observer{},worstOwner{},worstObserver{};
};
inline std::mutex mutex;
inline std::array<Phase,4> phases{};
inline std::atomic<std::uint64_t> paletteReads[2]{},paletteMisses[2]{},floorMisses[2]{},unpaired{},clipStarts{},clipMisses{},proofs{};
inline std::atomic<std::uint64_t> paletteDispatches{},watchedSkinJobs{},matchingBuffers[2]{},rejectedPlan[2]{};
enum class WatchGate : unsigned { WornSurface,Rig,Joint,Models,WornReady,LooseReady,Count };
inline constexpr std::array watchNames{"wornSurfaceUnavailable","rigUnavailable","spineJointUnavailable","modelsUnavailable","wornReady","looseReady"};
static_assert(watchNames.size()==static_cast<unsigned>(WatchGate::Count));
inline std::array<std::array<std::atomic<std::uint64_t>,2>,watchNames.size()> watches{};
inline void WatchResult(WatchGate gate,unsigned seat){watches[static_cast<unsigned>(gate)][seat].fetch_add(1,std::memory_order_relaxed);}
inline void PointJson(std::ostream& out,const Point& p){out<<'['<<p[0]<<','<<p[1]<<','<<p[2]<<']';}
inline void SampleJson(std::ostream& out,const Sample& s){
    if(!s.drawn){out<<"null";return;}
    out<<"{\"loose\":"<<(s.loose?"true":"false")<<",\"relativeM\":";PointJson(out,s.relative);
    out<<",\"worldM\":";PointJson(out,s.world);out<<",\"floorY\":";
    if(s.floor)out<<s.world[1]-s.height;else out<<"null";out<<'}';
}
inline void Record(unsigned seat,const Sample& seen,const Sample& expected){
    std::unique_lock lock(mutex,std::try_to_lock);if(!lock)return;
    auto& p=phases[static_cast<unsigned>(seen.stage)];
    if(!seat){p.local=seen;if(seen.floor)p.physicalHeight.Add(seen.height);return;}
    p.observer=seen;if(seen.floor)p.observerHeight.Add(seen.height);
    if(!expected.drawn||expected.loose!=seen.loose||expected.stage!=seen.stage){++unpaired;return;}
    p.owner=expected;if(expected.floor)p.ownerHeight.Add(expected.height);
    const float distance=Distance(seen.relative,expected.relative);
    if(!p.relativeError.count||distance>p.relativeError.maximum){
        p.worstOwner=expected;p.worstObserver=seen;
    }
    p.relativeError.Add(distance);
    p.worldError.Add(Distance(seen.world,expected.world));
}
inline void Write(std::ostream& out){
    std::array<Phase,4> snapshot;{std::lock_guard lock(mutex);snapshot=phases;}
    out<<"{\"quantileWindow\":512,\"paletteDispatches\":"<<paletteDispatches.load()
       <<",\"watchedSkinJobs\":"<<watchedSkinJobs.load()<<",\"matchingBuffers\":["<<matchingBuffers[0]<<','<<matchingBuffers[1]
       <<"],\"rejectedPlan\":["<<rejectedPlan[0]<<','<<rejectedPlan[1]<<"],\"paletteReads\":["<<paletteReads[0]<<','<<paletteReads[1]
       <<"],\"paletteUnavailable\":["<<paletteMisses[0]<<','<<paletteMisses[1]<<"],\"floorUnavailable\":["
       <<floorMisses[0]<<','<<floorMisses[1]<<"],\"unpaired\":"<<unpaired<<",\"propClipStarts\":"<<clipStarts
       <<",\"propClipRefusals\":"<<clipMisses<<",\"lidMotionProofs\":"<<proofs<<",\"phases\":{";
    constexpr const char* names[]{"Worn","Opening","Holding","Returning"};
    for(unsigned i=0;i<snapshot.size();++i){
        if(i)out<<',';const auto& p=snapshot[i];out<<'"'<<names[i]<<"\":{\"physicalOwnerHeightM\":";p.physicalHeight.Write(out);
        out<<",\"ownerHeightM\":";p.ownerHeight.Write(out);out<<",\"observerHeightM\":";p.observerHeight.Write(out);
        out<<",\"ownerObserverDrawnDistanceM\":";p.relativeError.Write(out);out<<",\"worldDistanceM\":";p.worldError.Write(out);
        out<<",\"lastPhysical\":";SampleJson(out,p.local);out<<",\"lastOwner\":";SampleJson(out,p.owner);
        out<<",\"lastObserver\":";SampleJson(out,p.observer);
        out<<",\"worstPairedOwner\":";SampleJson(out,p.worstOwner);
        out<<",\"worstPairedObserver\":";SampleJson(out,p.worstObserver);out<<'}';
    }
    out<<"},\"watch\":{";
    for(unsigned i=0;i<watchNames.size();++i){
        if(i)out<<',';
        out<<'"'<<watchNames[i]<<"\":["<<watches[i][0]<<','<<watches[i][1]<<']';
    }
    out<<"},\"openGates\":";evidence::WriteGates(out);
    out<<",\"outfits\":";evidence::outfits.Write(out);
    out<<",\"ownerListsWithoutCraft\":";evidence::WriteOwnerLists(out);
    out<<",\"resources\":";evidence::resources.Write(out);out<<'}';
}
}
