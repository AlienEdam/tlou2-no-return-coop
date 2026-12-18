// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "rescue_camera_trace.hpp"
#include "rescue_speech.hpp"
#include <cmath>
#include <numbers>
#include <string_view>

namespace standalone::solo_rescue {
using Id=std::uint64_t;
namespace camera=rescue_camera_trace;
struct Life {
    Id actor{},slot{};unsigned generation{};
    bool operator==(const Life&)const=default;
    explicit operator bool()const{return actor&&slot&&generation;}
};
struct Pose {float x{},y{},z{},yaw{};bool valid{};};
struct Track {Id action{},clip{},generation{};};
struct Cast {
    Life player{},enemy{},helper{};
    Pose p{},e{},h{};
    Track playerMove{},enemyMove{},helperMove{};
};
struct Line {
    Id request{},tick{},speaker{},event{},vox{},take{},subtitle{},start{},end{},result{};
    const char* outcome{"requested"};
};
struct Grab {
    Id id{},begin{},frame{},approach{},start{},sync{},saved{},escape{},terminal{},release{},until{};
    Cast held{},entry{},pair{},victim{},self{};
    Life approaching{};
    Pose placement{},candidatePose{};
    Id candidate{};
    const char* reason{"open"};
    Id sets{},renders{},lastSet{},reset{},returned{},input{},steer{},steerFrame{},steerRender{},prev{},prevManager{};
    std::array<float,4> orientation{};
    Id lineCount{},overflow{},misses{};
    std::array<Line,24> lines{};
    camera::Key Key()const{return {id,id,1,true};}
    void Resume(){if(candidate){candidate=steer=steerFrame=steerRender=0;}}
    bool Active()const{return id&&!until;}
    bool Contains(Id tick)const{return id&&tick>=begin&&(!until||tick<=until);}
    void View(const camera::Sample& s){
        if(!Contains(s.tick)||s.life!=held.player.generation||s.seat!=held.player.slot)return;
        const std::string_view event(s.event);
        if(event=="set"&&s.owner==1&&!s.skipped){++sets;lastSet=s.tick;}
        if(event=="reset"&&s.owner==1&&!s.skipped&&s.known&&s.result&&
           (!reset||reset<lastSet)){reset=s.tick;returned=0;}
        if(event=="update-return"&&s.owner==1&&reset&&!returned&&s.tick>=reset)returned=s.tick;
        if(event=="input"&&s.owner==1){
            const float x=s.values[2],y=s.values[3];
            input=s.known&&std::isfinite(x)&&std::isfinite(y)&&std::hypot(x,y)>.1f?s.tick:0;
        }
        if(event!="render")return;
        ++renders;
        if(!s.known){prev=input=0;return;}
        float dot{},a{},b{};
        for(unsigned i=0;i<4;++i){
            dot+=orientation[i]*s.values[i];a+=orientation[i]*orientation[i];b+=s.values[i]*s.values[i];
        }
        // A candidate, never proof of causality. Require a fresh physical look sample
        // between adjacent valid renders of this viewport, ignoring quaternion sign.
        const Id exitTick=release?release:candidate;
        if(!steer&&exitTick&&input>=exitTick&&input>=prev&&prev&&prevManager==s.manager&&
           s.tick>=input&&s.tick-prev<=100&&a>.98f&&a<1.02f&&b>.98f&&b<1.02f&&dot*dot<a*b*.999999f){
            steer=s.tick;steerFrame=s.frame;steerRender=renders;
        }
        prev=s.tick;prevManager=s.manager;orientation=s.values;input=0;
    }
};
inline constexpr unsigned Capacity=32;
inline std::array<Grab,Capacity> grabs{};
inline Id count{};
inline std::atomic<Id> drops{},watching{};
inline std::atomic_flag busy{};
struct Guard {
    bool held=!busy.test_and_set(std::memory_order_acquire);
    Guard(){if(!held)++drops;}
    ~Guard(){if(held)busy.clear(std::memory_order_release);}
};
inline Grab& Current(){return grabs[count%Capacity];}
// Called under the same non-waiting guard from the constructor and frame sampler.
inline void Finish(Grab& g,Id now,const char* why,Pose placement={},bool released=false){
    if(!g.Active())return;
    if(!released)g.Resume();
    g.reason=why;g.until=now+3000;
    if(released){g.release=now;g.placement=placement;}
    camera::solo.End(g.Key(),now,why);
    watching=0;
}
inline Grab& Open(const Cast& c,Id now,Id frame){
    auto& old=Current();
    if(old.Active()&&old.held.player==c.player&&old.held.enemy==c.enemy&&
       ((!old.escape&&!old.saved&&!old.terminal)||old.held.playerMove.generation==c.playerMove.generation)){
        old.Resume();
        if(old.held.playerMove.generation!=c.playerMove.generation)old.held=c;
        return old;
    }
    Finish(old,now,"superseded");
    ++count;auto& g=Current();g={};g.id=count;g.begin=now;g.frame=frame;g.held=c;
    camera::solo.Begin(g.Key(),now);watching=count;
    return g;
}
enum class Stage {Intro,Sync,Saved,Self,Terminal};
inline void Action(Grab& g,Stage stage,const Cast& c,Id now){
    if(!g.Active()||now<g.begin||g.held.enemy!=c.enemy||g.held.player!=c.player)return;
    g.Resume();
    if(stage==Stage::Self){if(!g.escape){g.escape=now;g.self=c;}return;}
    if(stage==Stage::Terminal){if(!g.terminal)g.terminal=now;return;}
    if(stage==Stage::Saved){if(!g.saved){g.saved=now;g.victim=c;}return;}
    if(!c.helper||c.helper==c.player||c.helper==c.enemy)return;
    if(stage==Stage::Intro&&(!g.start||(!g.saved&&!g.sync&&g.entry.helperMove.generation!=c.helperMove.generation))){
        g.start=now;g.entry=c;
    }
    if(stage==Stage::Sync&&!g.sync){
        g.sync=now;g.pair=c;
        if(g.start&&c.helper!=g.entry.helper){g.entry={};g.start=0;}
    }
}
// A transition may briefly clear the controller between the hold and its successor.
inline void Ordinary(Grab& g,Id now,Pose pose){
    if(!g.Active())return;
    if(!g.candidate){g.candidate=now;g.candidatePose=pose;}
    if(now>=g.candidate+120)Finish(g,g.candidate,"controller-exit",g.candidatePose,true);
}
inline void Camera(const camera::Sample& s){
    Guard lock;if(!lock.held)return;
    auto& g=Current();
    if(!g.Contains(s.tick)||s.seat!=g.held.player.slot||s.life!=g.held.player.generation)return;
    camera::solo.Put(g.id,s);g.View(s);
}
inline Id Value(const speech::Record& r,std::string_view name){
    for(const auto& f:r.fields)if(f.name&&name==f.name)return f.value;
    return 0;
}
inline void Speech(const speech::Record& r){
    if(!r.key.request||r.key.grab)return;
    Guard lock;if(!lock.held)return;
    const std::string_view kind(r.event);
    // Keep a late stop/end with the original request across a rapid re-grab.
    Grab* g=&Current();Line* line{};
    for(Id i=0;i<Capacity&&i<count&&!line;++i){
        auto& old=grabs[(count-i)%Capacity];
        for(Id j=0;j<old.lineCount;++j)if(old.lines[j].request==r.key.request){
            line=&old.lines[j];g=&old;break;
        }
    }
    if(!line){
        if(!g->Contains(r.tick))return;
        if(g->lineCount==g->lines.size()){++g->overflow;return;}
        line=&g->lines[g->lineCount++];line->request=r.key.request;line->tick=r.tick;
    }
    auto& l=*line;
    if(auto event=Value(r,"request"))l.event=event;
    if(auto speaker=Value(r,"speaker"))l.speaker=speaker;
    if(kind=="resolved speaker"||kind=="AI helper")l.speaker=Value(r,"actor");
    if(kind=="AI approach call"){
        g->approach=r.tick;g->approaching={l.speaker,Value(r,"slot"),unsigned(Value(r,"generation"))};
    }
    if(auto emitter=Value(r,"emitter"))l.speaker=emitter;
    if(auto take=Value(r,"take"))l.take=take;
    if(kind=="subtitle show")l.subtitle=Value(r,"line");
    if(kind=="VOX request"||kind=="chosen take"||kind=="OnVoxStart"||kind=="remap")
        if(auto e=Value(r,"eventId"))l.vox=e;
    if(kind=="OnVoxStart"){l.start=r.tick;l.outcome="started";}
    if(kind=="VOX end"){l.end=r.tick;l.result=Value(r,"result");l.outcome="ended";}
    else if(kind=="interrupt request"||kind=="stop request")l.outcome=r.event;
    else if(!l.start){
        if(kind=="VOX return"||kind=="stock VOX result")l.outcome=Value(r,"accepted")?"accepted":"refused";
        else if(kind=="refused"||kind=="pending check"||kind=="allocation"||kind=="remap"||kind=="selected row"){
            if(r.reason)l.outcome=r.reason;
        }else if(kind=="enqueue")l.outcome="queued";
    }
}
inline void Position(std::ostream& o,Pose p){
    if(!p.valid){o<<"null";return;}
    o<<'['<<p.x<<','<<p.y<<','<<p.z<<','<<p.yaw<<']';
}
inline void Geometry(std::ostream& o,Pose from,Pose to){
    if(!from.valid||!to.valid){o<<"null";return;}
    const float dx=to.x-from.x,dz=to.z-from.z;
    o<<"{\"metres\":"<<std::hypot(dx,to.y-from.y,dz)<<",\"degrees\":";
    if(dx==0&&dz==0)o<<"null";
    else o<<std::remainder((std::atan2(dx,dz)-from.yaw)*180.f/std::numbers::pi_v<float>,360.f);
    o<<'}';
}
#include "solo_rescue_names.inl"
inline void Tracks(std::ostream& o,const Cast& c){
    const auto role=[&](Life a,Track t){
        o<<"{\"actor\":"<<a.actor<<",\"life\":"<<a.generation<<",\"allocation\":"<<t.generation
         <<",\"action\":"<<t.action<<",\"actionName\":\""<<Name(t.action)<<"\",\"clip\":"<<t.clip
         <<",\"clipName\":\""<<Name(t.clip)<<"\"}";
    };
    o<<"{\"player\":";role(c.player,c.playerMove);o<<",\"grabber\":";role(c.enemy,c.enemyMove);
    o<<",\"companion\":";role(c.helper,c.helperMove);
    o<<",\"toGrabber\":";Geometry(o,c.h,c.e);o<<",\"toPlayer\":";Geometry(o,c.h,c.p);o<<'}';
}
inline void Row(std::ostream& o,const Grab& g){
    const auto ms=[&](Id at){if(at>=g.begin)o<<at-g.begin;else o<<"null";};
    const Life helper=g.entry.helper?g.entry.helper:g.pair.helper;
    const char* outcome=g.terminal?"terminal":g.escape?"self":g.saved&&helper?"companion":g.saved?"saved":g.Active()?"open":"unknown";
    o<<"{\"grab\":"<<g.id<<",\"beginMs\":"<<g.begin<<",\"beginFrame\":"<<g.frame
     <<",\"outcome\":\""<<outcome<<"\",\"end\":\""<<g.reason<<"\",\"rescuer\":"<<(g.saved?helper.actor:0)
     <<",\"misses\":"<<g.misses<<",\"approachMs\":";ms(g.approach);
    o<<",\"approachActor\":"<<g.approaching.actor<<",\"startMs\":";ms(g.start);
    o<<",\"syncMs\":";ms(g.sync);o<<",\"savedMs\":";ms(g.saved);o<<",\"selfMs\":";ms(g.escape);
    o<<",\"terminalMs\":";ms(g.terminal);o<<",\"releaseMs\":";ms(g.release);
    o<<",\"startToReleaseMs\":";
    const auto start=g.escape?g.escape:g.start;
    if(start&&g.release>=start)o<<g.release-start;else o<<"null";
    o<<",\"releasePose\":";Position(o,g.placement);
    o<<",\"struggle\":";Tracks(o,g.held);
    if(g.start){o<<",\"start\":";Tracks(o,g.entry);}
    if(g.sync){o<<",\"sync\":";Tracks(o,g.pair);}
    if(g.saved){o<<",\"saved\":";Tracks(o,g.victim);}
    if(g.escape){o<<",\"self\":";Tracks(o,g.self);}
    o<<",\"camera\":{\"sets\":"<<g.sets<<",\"renders\":"<<g.renders<<",\"lastSetMs\":";ms(g.lastSet);
    o<<",\"resetMs\":";ms(g.reset);o<<",\"updateReturnMs\":";ms(g.returned);
    o<<",\"firstLookChangeMs\":";ms(g.steer);
    o<<",\"frame\":"<<g.steerFrame<<",\"render\":"<<g.steerRender<<"},\"lineOverflow\":"<<g.overflow<<",\"lines\":[";
    for(Id i=0;i<g.lineCount;++i){
        if(i)o<<',';
        const auto& l=g.lines[i];
        const auto who=!l.speaker?"unknown":l.speaker==g.held.player.actor?"player":
            (l.speaker==helper.actor||l.speaker==g.approaching.actor)?"companion":"unknown";
        o<<"{\"requestId\":"<<l.request<<",\"ms\":";ms(l.tick);
        o<<",\"role\":\""<<who<<"\",\"speaker\":"<<l.speaker<<",\"request\":"<<l.event
         <<",\"name\":\""<<Name(l.event)<<"\",\"vox\":"<<l.vox<<",\"voxName\":\""<<Name(l.vox)
         <<"\",\"take\":"<<l.take<<",\"subtitle\":"<<l.subtitle<<",\"outcome\":"<<std::quoted(l.outcome)
         <<",\"startMs\":";ms(l.start);o<<",\"endMs\":";ms(l.end);o<<",\"result\":"<<l.result<<'}';
    }
    o<<"]}";
}
inline void Status(std::ostream& o){
    Id end{};
    {Guard lock;if(!lock.held)return;end=count;}
    if(!end)return;
    o<<",\"soloRescue\":{\"total\":"<<end<<",\"overwritten\":"<<(end>Capacity?end-Capacity:0)
     <<",\"drops\":"<<drops.load()<<",\"rows\":[";
    bool comma=false;unsigned gaps{};
    for(Id i=end>Capacity?end-Capacity:0;i<end;++i){
        Grab copy;
        {Guard lock;if(!lock.held||grabs[(i+1)%Capacity].id!=i+1){++gaps;continue;}
         copy=grabs[(i+1)%Capacity];}
        if(comma)o<<',';
        comma=true;Row(o,copy);
    }
    o<<"],\"snapshotGaps\":"<<gaps;
    camera::solo.Json(o);o<<'}';
}
}
