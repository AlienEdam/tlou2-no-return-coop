#pragma once
#include "trace_text.hpp"
#include "camera_history.hpp"
#include "rescue_camera_trace.hpp"
#include "lib/join-run/native_memory.hpp"
#include <ostream>
#include <bit>

namespace standalone::impact {
namespace mem=native_join::native;
inline std::atomic<Id> routeRun{},routeRoom{};
inline void (*renderTap)(Id){};
inline void (*stamp)(Row&){};
inline void (*observe)(Row&){};
inline Row Begin(Site site,Id caller=0){
    Row r{};r.site=site;r.caller=caller;r.index=~0u;
    if(ring.enabled&&stamp)stamp(r);
    return r;
}
inline void Save(Row& r,bool trigger=false,bool contact=false,bool release=false,const camera_history::Details& detail={},bool captured=false){
    if(!stamp||!ring.enabled)return;
    const auto error=GetLastError();
    if(observe)observe(r);
    if(!captured)camera_history::Capture(r,trigger,contact,release,detail);
    ring.Put(r,trigger,contact,release);SetLastError(error);
}
inline void Binding(Id scope,Id episode,Id wire,Id move,Id action,unsigned generation,unsigned seat,unsigned direction,bool ended,
                    Row* deferredCamera=nullptr){
    if(!stamp||!ring.enabled||!action||!generation)return;
    const auto error=GetLastError();
    auto r=Begin(ended?Site::Release:Site::Binding);
    r.episode=episode;r.wire=wire;r.cast.action=action;r.cast.generation=generation;r.cast.move=move;
    r.direction=direction;r.scope=scope;r.seat=seat+1;
    // Keep the impact journal's original stamp, observer and commit order.
    // The owner can copy that exact row without publishing to a second queue.
    Save(r,seat==1,false,ended,{},deferredCamera!=nullptr);
    if(deferredCamera&&camera_history::On())*deferredCamera=r;
    SetLastError(error);
}
inline Pose ReadPose(Id p,unsigned lens=0){
    Pose v{};
    if(p&&mem::Read(p,v.position)&&mem::Read(p+16,v.rotation)){
        v.valid=true;if(lens)v.lens=mem::Read(p+lens,v.fov);
    }
    return v;
}
inline void Input(Id player,unsigned pad,Id joy){
    if(!stamp||!ring.enabled||!joy)return;
    const auto error=GetLastError();
    auto r=Begin(Site::Input,0x81f2b8);r.target=player;r.index=pad;
    r.known=mem::Read(joy,r.input[0])&&mem::Read(joy+4,r.input[1])&&
        mem::Read(joy+0x18,r.input[2])&&mem::Read(joy+0x1c,r.input[3]);
    Save(r);SetLastError(error);
}
inline constexpr char fields[]="serial tick us utcMs frame render gapMs site request parent caller hit scope run encounter host direction episode wire action generation move definition eventRow roles slots generations seats lives tested subject context indices destination manager target cue scaleBits anchor result known skipped reason controller selector next blendBits phaseBits stack matches inputBits beforeBits afterBits function nextPc thread seat";
inline void EncodeRow(auto& out,const Row& r){
    const auto array=[&](const auto& a){
        out<<'[';bool sep=false;for(auto x:a){if(sep)out<<',';sep=true;
            if constexpr(std::is_same_v<decltype(x),float>)out<<std::bit_cast<unsigned>(x);else out<<x;
        }out<<']';
    };
    const auto pose=[&](const Pose& p){
        if(!p.valid){out<<"null";return;}
        out<<'[';array(p.position);out<<',';array(p.rotation);out<<',';
        if(p.lens)out<<std::bit_cast<unsigned>(p.fov);else out<<"null";out<<']';
    };
    const auto& c=r.cast;
    out<<'['<<r.serial<<','<<r.tick<<','<<r.us<<','<<r.utc<<','<<r.frame<<','<<r.render<<','<<r.gap
       <<",\""<<Names[unsigned(r.site)]<<"\","<<r.request<<','<<r.parent<<','<<r.caller<<','<<r.hit<<','<<r.scope
       <<','<<r.run<<','<<r.room<<','<<r.host<<','<<r.direction<<','<<r.episode<<','<<r.wire<<','<<c.action<<','<<c.generation
       <<','<<c.move<<','<<c.definition<<','<<c.row<<',';array(c.ids);out<<',';array(c.slots);out<<',';array(c.generations);
    out<<',';array(c.seats);out<<',';array(c.lives);out<<','<<unsigned(r.role)<<','<<r.subject<<','<<r.context<<',';
    array(r.indices);out<<','<<r.index<<','<<r.manager<<','<<r.target<<','<<r.cue<<','<<std::bit_cast<unsigned>(r.scale)
        <<','<<r.anchor<<','<<r.result<<','<<r.known<<','<<r.skipped<<",\""<<Reasons[unsigned(r.reason)]<<"\","
        <<r.controller<<','<<r.selector<<','<<r.next<<','<<std::bit_cast<unsigned>(r.blend)<<','<<std::bit_cast<unsigned>(r.phase)
        <<','<<r.stack<<','<<r.matches<<',';array(r.input);out<<',';pose(r.before);out<<',';pose(r.after);
    out<<','<<r.function<<','<<r.pc<<','<<r.thread<<','<<r.seat<<']';
}
inline void Status(std::ostream& out){
    if(!ring.enabled)return;
    rescue_camera_trace::history.Json(out);
    const auto snapshot=ring.Read();
    out<<",\"impactFeedback\":{\"fromMs\":"<<snapshot.begin<<",\"throughMs\":"<<snapshot.end
       <<",\"writerDropsLifetime\":"<<snapshot.lost<<",\"bankReusesLifetime\":"<<snapshot.rotations<<",\"readerSkips\":"<<snapshot.readerSkips
       <<",\"fields\":\""<<fields<<"\",\"rows\":[";
    TraceText rows;
    rows.text.reserve(snapshot.rows.size()*384);
    for(const auto& r:snapshot.rows){
        if(!rows.text.empty())rows<<',';
        EncodeRow(rows,r);
    }
    out<<rows.text<<"]}";
}
}
