// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <memory>
#include "player_draw_evidence.hpp"

namespace standalone::death_choice {
using Id=std::uint64_t;
// One owner decision. Optional second role and shared move are independent
// of the damage source. Observed results never authorize playback or death.
enum class Kind : unsigned { Unknown, Clip, Pair, Physics };
struct Presentation {
    Id episode{},move{};
    std::array<Id,2> clips{};
    Kind kind{};
};
struct Life {
    Id body{},slot{},actor{},binding{},run{},encounter{},scope{},episode{},root{};
    unsigned generation{},seat{};
    bool host{};
    Id hostBoot{},guestBoot{};
    bool operator==(const Life&)const=default;
};
struct Locomotion {
    Id body{},slot{},frame{},us{},flags{};
    unsigned generation{};
    std::array<float,8> root{};
    float speed=-1;
};
inline std::atomic<Locomotion> movement{};
struct Layer {Id clip{};float phase{},weight{};bool uncertain{};};
struct Graph {Life life{};Id frame{},serial{},rig{};Layer layer{};};
inline bool enabled=true;
inline std::atomic<unsigned> hooks{};
inline std::atomic<Life> watch[2]{};
inline std::atomic<Graph> graph[2]{};
inline std::atomic<Id> sequence{};
struct Echo {Id hostBoot{},guestBoot{},run{},encounter{},sent{},arrival{};bool host{};};
inline std::atomic<Echo> echo{};
struct Row {
    Id seq{},parent{},root{},at{},frame{};
    Life life{};
    const char* event{};
    std::array<Id,12> data{};
    Id sent{},arrival{};
};
template<unsigned N> struct Ring {
    std::array<Row,N> rows{};
    std::atomic_flag busy{};
    std::atomic<Id> lost{};
    Id count{};
    void Push(const Row& row){
        if(busy.test_and_set()){++lost;return;}
        rows[count++%N]=row;
        busy.clear();
    }
    void Json(std::ostringstream& out){
        // Never format JSON under a producer lock.
        auto copy=std::make_unique<std::array<Row,N>>();
        while(busy.test_and_set()){}
        *copy=rows;const auto end=count;busy.clear();
        out<<"{\"lost\":"<<lost.load()<<",\"overwritten\":"<<(end>N?end-N:0)<<",\"rows\":[";
        const auto start=end>N?end-N:0;
        for(Id i=start;i<end;++i){
            const auto& r=(*copy)[i%N];const auto& l=r.life;
            if(i!=start)out<<',';
            out<<"{\"seq\":"<<r.seq<<",\"parent\":"<<r.parent<<",\"root\":"<<r.root
               <<",\"us\":"<<r.at<<",\"frame\":"<<r.frame<<",\"event\":\""<<r.event
               <<"\",\"body\":"<<l.body<<",\"slot\":"<<l.slot<<",\"generation\":"<<l.generation
               <<",\"actor\":"<<l.actor<<",\"seat\":"<<l.seat<<",\"host\":"<<l.host
               <<",\"hostBoot\":"<<l.hostBoot<<",\"guestBoot\":"<<l.guestBoot
               <<",\"echoUs\":"<<r.sent<<",\"arrivalUs\":"<<r.arrival
               <<",\"scope\":"<<l.scope<<",\"run\":"<<l.run<<",\"encounter\":"<<l.encounter
               <<",\"binding\":"<<l.binding<<",\"episode\":"<<l.episode<<",\"data\":[";
            for(unsigned j=0;j<r.data.size();++j)out<<(j?",":"")<<r.data[j];
            out<<"]}";
        }
        out<<"]}";
    }
};
inline Ring<256> decisions;
inline Ring<256> draws;
inline Ring<256> injuries;
inline Ring<128> transitions;
struct Sample {Id root{},clip{},motion{},frame{};bool visible{};};
inline std::atomic<Sample> priorDraw[2]{};
inline thread_local Row active{};
inline Id (*clockUs)(){};
inline Id (*frameNow)(){};
inline Id Bits(float x){return std::bit_cast<std::uint32_t>(x);}
inline Row Record(const Life& life,const char* event,std::array<Id,12> data={},bool injury=false,Id frame=0){
    if(!enabled||!life.body)return {};
    const auto seq=++sequence;
    const bool nested=active.seq&&active.life.body==life.body&&active.life.generation==life.generation;
    const auto parent=nested?active.seq:life.root;
    const auto root=nested?active.root:life.root?life.root:seq;
    Row r{seq,parent,root,clockUs?clockUs():0,frame?frame:frameNow?frameNow():0,life,event,data};
    const auto e=echo.load();
    if(e.host==life.host&&e.hostBoot==life.hostBoot&&e.guestBoot==life.guestBoot&&e.run==life.run&&e.encounter==life.encounter){
        r.sent=e.sent;r.arrival=e.arrival;
    }
    if(frame){
        draws.Push(r);
        if(life.seat<2){
            const Sample sample{root,data[2],data[10],frame,data[0]&&data[1]&&!data[5]};
            const auto prior=priorDraw[life.seat].exchange(sample);
            if(prior.root!=root||prior.visible!=sample.visible||prior.motion!=sample.motion||prior.clip!=sample.clip)
                transitions.Push(r);
        }
    }else if(injury)injuries.Push(r);else decisions.Push(r);
    return r;
}
inline void Posture(const Life& life){
    if(!enabled||!life.body||life.seat)return;
    const auto m=movement.load();
    if(m.body!=life.body||m.slot!=life.slot||m.generation!=life.generation||!m.us||!clockUs||
       clockUs()-m.us>100000){Record(life,"posture-unknown");return;}
    Record(life,"posture",{m.frame,m.us,m.flags,Bits(m.speed),Bits(m.root[0]),Bits(m.root[1]),Bits(m.root[2]),
        Bits(m.root[4]),Bits(m.root[5]),Bits(m.root[6]),Bits(m.root[7])},true);
}
struct Scope {
    Row saved=active;
    Scope(const Life& life,const char* event,std::array<Id,12> data={}){
        if(life.body)active=Record(life,event,data);
    }
    ~Scope(){active=saved;}
};
// Continue only a token that travelled with the verified work item.
struct Continuation {
    Row saved=active;
    explicit Continuation(const Row& parent,const Life& current){
        const auto& l=parent.life;
        if(parent.seq&&current.body&&current.body==l.body&&current.slot==l.slot&&current.actor==l.actor&&
           current.generation==l.generation&&current.binding==l.binding&&current.scope==l.scope)active=parent;
    }
    ~Continuation(){active=saved;}
};
inline Life Arm(Life life,const Presentation& p){
    if(!enabled||!life.body||!p.episode||life.seat>1)return {};
    const auto old=watch[life.seat].load();
    life.episode=p.episode;life.root=old.root;
    if(old==life)return old;
    life.root=0;
    const auto start=Record(life,"injury",{p.move,p.clips[0],p.clips[1],static_cast<Id>(p.kind)},true);
    life.root=start.root;watch[life.seat].store(life);Posture(life);
    return life;
}
inline std::string Status(){
    if(!enabled)return "null";
    std::ostringstream out;out<<"{\"version\":1,\"hooks\":"<<hooks.load()<<",\"lastSequence\":"<<sequence.load()<<",\"injuries\":";
    injuries.Json(out);out<<",\"changes\":";transitions.Json(out);out<<",\"path\":";decisions.Json(out);out<<",\"draws\":";draws.Json(out);
    return out.str()+"}";
}
// Retain the strongest known contributor. Masked/snapshot ancestry is
// explicitly uncertain and cannot be promoted to proof of visible output.
template<class Resolve> Layer Contributing(std::span<const std::uint32_t> words,Resolve resolve){
    bool complete{};
    auto layer=player_draw::RecordedOutput(words,[&](Id asset,float phase){
        const Id clip=resolve(asset);return Layer{clip,phase,clip?1.f:0.f,!clip};
    },[](Id,bool save,Layer current){return save?current:Layer{0,0,0,true};},
    complete,Layer{0,0,0,true},Layer{},[](unsigned op,unsigned mode,float w,bool same,Layer a,Layer b){
        if(same)return a;
        if(op==8&&mode==1){a.weight*=1.f-w;b.weight*=w;}
        auto best=a.weight>=b.weight?a:b;
        best.uncertain=op!=8||mode!=1||(a.uncertain&&w<1)||(b.uncertain&&w>0);
        return best;
    });
    return complete?layer:Layer{0,0,0,true};
}
}
