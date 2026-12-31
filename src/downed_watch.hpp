// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <ostream>
#include "posture_trace.hpp"

// r815 play 5: a downed player lost camera and movement, and nothing was
// recorded past the first 1.5 s. This reads the whole down and 5 s after it.
namespace standalone::downed_watch {
using Id=std::uint64_t;
inline constexpr Id Every=100,After=5000,Stuck=60000;
inline constexpr int Flat=1; // coop_revive_play::retail::Prone
// Joypad::DisableCommands keeps one list per kind and priority on the
// controller. Kind 1 allows only its names. Kind 2 blocks its names.
inline constexpr std::uintptr_t Controllers=0x4250bb8,First=0x520,Stride=0x2570,Player=2;
inline constexpr std::array<std::uintptr_t,2> Sets{0x18d0,0x18d8};
inline constexpr unsigned Names=54;
struct Limit {
    int kind{-1},priority{-1};unsigned count{};
    bool camera{},move{};
    bool operator==(const Limit&)const=default;
};
struct Limits {
    std::array<std::array<Limit,4>,2> rows{};
    std::array<int,2> count{-1,-1};
};
// A count of -1 means unreadable, which is different from no limits.
template<class Read> Limits ReadLimits(std::uintptr_t image,Id camera,Id move,Read read){
    Limits out{};std::uintptr_t manager{};
    if(!image||!read(image+Controllers,manager)||!manager)return out;
    const auto pad=manager+First+Player*Stride;
    for(unsigned s=0;s<Sets.size();++s){
        std::uintptr_t set{};int count{};
        if(!read(pad+Sets[s],set)||!set||!read(set+0x20,count)||count<0||count>4)continue;
        bool whole=true;
        for(int i=0;i<count;++i){
            std::uintptr_t at{};auto& row=out.rows[s][i];std::array<Id,Names> names{};int used{};
            whole=read(set+8*i,at)&&at&&read(at,row.kind)&&read(at+4,row.priority)&&read(at+0x1b8,used)&&
                used>=0&&used<=int(Names)&&read(at+8,names);
            if(!whole)break;
            row.count=unsigned(used);
            for(int n=0;n<used;++n){row.camera|=names[n]==camera;row.move|=names[n]==move;}
        }
        if(whole)out.count[s]=count;
    }
    return out;
}
struct Row {
    Id tick{},episode{},binding{};
    bool down{},helped{},restoring{},check{},defer{},presenting{},focused{},viewRead{};
    int posture{-1},camera{-1},move{-1};
    unsigned keys{};int mouseX{},mouseY{};
    // What the game received since the last row. The pointer above can stand
    // still while the mouse moves, because the game holds it.
    long gameX{},gameY{};unsigned gameMoves{},gameKeys{},gamePackets{};
    std::array<float,3> body{},view{},forward{};
    Limits limits{};
    posture_trace::State stance{};
    std::array<int,3> mayStand{-1,-1,-1}; // Player, room to stand, room to crouch.
};
struct Journal {
    static constexpr unsigned Limit=2048;
    bool enabled{};
    std::mutex lock;
    std::array<Row,Limit> rows{};
    Id count{},next{},until{},episode{},binding{},downAt{};
    // Script frame only. Says whether this frame should be read.
    bool Due(Id now,bool down,Id ep,Id bind){
        if(!enabled)return false;
        if(down){downAt=now;until=now+After;episode=ep;binding=bind;}
        if(!until||now>until||now<next)return false;
        next=now+Every;return true;
    }
    void Put(Row r){
        // r842 play: revived, still prone, and free only a minute later.
        if(!r.down&&r.posture==Flat&&r.tick<downAt+Stuck)until=r.tick+After;
        r.episode=episode;r.binding=binding;std::lock_guard guard(lock);rows[count++%Limit]=r;}
    void Json(std::ostream& out){
        struct Copy {decltype(rows) r;Id total;};
        auto copy=std::make_unique<Copy>();
        {std::lock_guard guard(lock);copy->r=rows;copy->total=count;}
        const auto vec=[&](const std::array<float,3>& v){
            out<<'[';
            for(unsigned i=0;i<3;++i){if(i)out<<',';if(std::isfinite(v[i]))out<<v[i];else out<<"null";}
            out<<']';
        };
        out<<"{\"enabled\":"<<enabled<<",\"total\":"<<copy->total<<",\"everyMs\":"<<Every<<",\"rows\":[";
        const Id begin=copy->total>Limit?copy->total-Limit:0;
        for(Id i=begin;i<copy->total;++i){
            const auto& r=copy->r[i%Limit];
            out<<(i==begin?"":",")<<"{\"tick\":"<<r.tick<<",\"episode\":"<<r.episode<<",\"binding\":"<<r.binding
               <<",\"down\":"<<r.down<<",\"helped\":"<<r.helped<<",\"restoring\":"<<r.restoring<<",\"check\":"<<r.check
               <<",\"defer\":"<<r.defer<<",\"presenting\":"<<r.presenting<<",\"focused\":"<<r.focused<<",\"posture\":"<<r.posture
               <<",\"cameraActive\":"<<r.camera<<",\"moveActive\":"<<r.move<<",\"keys\":"<<r.keys
               <<",\"mouse\":["<<r.mouseX<<','<<r.mouseY<<"],\"game\":["<<r.gameX<<','<<r.gameY<<','<<r.gameMoves<<','<<r.gameKeys<<','<<r.gamePackets<<"],\"body\":";
            vec(r.body);out<<",\"viewRead\":"<<r.viewRead<<",\"view\":";vec(r.view);out<<",\"forward\":";vec(r.forward);
            // Each limit: kind, priority, names, holds camera, holds move.
            out<<",\"limits\":[";
            for(unsigned s=0;s<2;++s){
                out<<(s?",":"")<<"{\"count\":"<<r.limits.count[s]<<",\"rows\":[";
                for(int n=0;n<r.limits.count[s];++n){
                    const auto& l=r.limits.rows[s][n];
                    out<<(n?",":"")<<'['<<l.kind<<','<<l.priority<<','<<l.count<<','<<l.camera<<','<<l.move<<']';
                }
                out<<"]}";
            }
            out<<"],\"wanted\":["<<r.stance.before<<','<<r.stance.wanted<<"],\"prone\":";
            posture_trace::Journal::Write(out,r.stance.prone);
            out<<",\"mayStand\":["<<r.mayStand[0]<<','<<r.mayStand[1]<<','<<r.mayStand[2]<<"]}";
        }
        out<<"]}";
    }
};
inline Journal journal;
}
