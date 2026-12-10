#pragma once
#include "lib/join-run/native_memory.hpp"
#include "retail_pins.hpp"
#include <array>
#include <atomic>
#include <mutex>
#include <optional>
#include <sstream>
#include <cmath>

namespace standalone::paired_corpse {
using Id=std::uint64_t;
using Vec=std::array<float,3>;
using Rotation=std::array<float,4>;
using Transform=std::array<float,16>;
struct Pose {Vec position{};Rotation rotation{};};
struct Body {
    Id scope{},episode{},id{},body{},rig{},slot{};unsigned generation{};bool host{};
    bool operator==(const Body&)const=default;
};
struct Write {
    Id frame{},begin{},end{},caller{},physics{};
    unsigned motion{},lanes{};bool physicsRead{},inputRead{};
    const char* site{};
    Transform input{};
    Pose before{},after{};
};
struct Row {
    Body body{};Id until{},lastFrame{},jumpFrame{},deadFrame{};Pose last{},good{},jump{};
    Write pending{},writer{};
};
inline float Gap(const Pose& p,const Pose& q){
    return std::hypot(p.position[0]-q.position[0],p.position[1]-q.position[1],p.position[2]-q.position[2]);
}
class Journal {
    std::array<Row,64> rows_{};
    std::array<std::atomic<Id>,64> rigs_{};
    std::atomic<Id> seen_{};
    static Id Bit(Id ptr){return Id{1}<<(((ptr>>4)^(ptr>>12))&63);}
    mutable std::mutex lock_;
    Id reused_{},refused_{},invalid_{};
public:
    bool MayWatch(Id ptr)const{return ptr&&(seen_.load(std::memory_order_relaxed)&Bit(ptr));}
    void Arm(const Body& b,Id now){
        std::lock_guard guard(lock_);
        if(!b.scope||!b.episode||!b.id||!b.body||!b.rig||!b.slot||!b.generation){++invalid_;return;}
        for(unsigned n=0;n<rows_.size();++n)if(rows_[n].body==b){
            if(rigs_[n]==b.rig&&!rows_[n].deadFrame)rows_[n].until=now+4000;
            return;
        }
        // Only the newly bound episode may receive subsequent draws for this allocation.
        for(unsigned n=0;n<rows_.size();++n)if(rigs_[n].load(std::memory_order_relaxed)==b.rig)rigs_[n]=0;
        unsigned i=0;
        for(;i<rows_.size();++i)if(!rows_[i].body.rig)break;
        if(i==rows_.size()){
            for(unsigned n=0;n<rows_.size();++n){
                const auto& row=rows_[n];
                if((row.jumpFrame&&row.deadFrame)||(rigs_[n]&&now<=row.until))continue;
                if(i==rows_.size()||row.until<rows_[i].until)i=n;
            }
            if(i==rows_.size()){++refused_;return;}
            ++reused_;
        }
        rows_[i]={};rows_[i].body=b;rows_[i].until=now+4000;rigs_[i]=b.rig;
        seen_.fetch_or(Bit(b.rig)|Bit(b.body),std::memory_order_relaxed);
    }
    std::optional<Body> Lookup(Id rig,Id now){
        if(!MayWatch(rig))return {};
        for(unsigned i=0;i<rigs_.size();++i)if(rigs_[i].load(std::memory_order_relaxed)==rig){
            std::unique_lock g(lock_,std::try_to_lock);if(!g)return {};
            const auto& r=rows_[i];if(r.body.rig==rig&&now<=r.until&&!r.jumpFrame)return r.body;
        }
        return {};
    }
    void Writer(const Body& b,const Write& w){
        if(!w.frame||!w.site)return;
        std::lock_guard guard(lock_);
        for(auto& r:rows_)if(r.body==b&&!r.jumpFrame&&r.lastFrame&&w.frame>=r.lastFrame&&w.frame-r.lastFrame<=1){
            // Several sub-metre writes can cross the draw threshold together.
            if(Gap(r.last,w.after)<=1.f){r.pending={};return;}
            if(!r.pending.site||w.end<r.pending.end)r.pending=w;
            return;
        }
    }
    void Death(Id scope,Id actor,Id rig,unsigned generation,Id frame,Id now){
        if(!frame||!MayWatch(rig))return;
        for(unsigned i=0;i<rigs_.size();++i)if(rigs_[i]==rig){
            std::lock_guard guard(lock_);auto& r=rows_[i];
            if(rigs_[i]==rig&&r.body.scope==scope&&r.body.body==actor&&r.body.generation==generation&&
               now<=r.until&&!r.deadFrame){r.deadFrame=frame;r.until=now+4000;}
        }
    }
    void Draw(Id scope,Id episodeBody,Id rig,unsigned generation,Id frame,Id now,bool alive,const Pose& pose){
        if(!frame||!MayWatch(rig))return;
        for(unsigned i=0;i<rigs_.size();++i)if(rigs_[i].load(std::memory_order_relaxed)==rig){
            std::lock_guard guard(lock_);auto& r=rows_[i];
            if(rigs_[i]!=rig||r.body.rig!=rig||r.body.scope!=scope||r.body.body!=episodeBody||r.body.generation!=generation||now>r.until)continue;
            // Discard a movement that was followed by several more living draws.
            if(!r.deadFrame&&r.jumpFrame&&frame>r.jumpFrame+3){
                r.jumpFrame=0;r.lastFrame=0;r.writer={};r.pending={};
            }
            if(!alive&&!r.deadFrame){r.deadFrame=frame;r.until=now+4000;}
            if(frame<=r.lastFrame||r.jumpFrame)continue;
            if(r.lastFrame&&frame==r.lastFrame+1&&Gap(r.last,pose)>1.f){
                r.jumpFrame=frame;r.good=r.last;r.jump=pose;
                if(r.pending.site&&r.pending.frame>=r.lastFrame&&r.pending.frame<=frame)r.writer=r.pending;
            }
            r.pending={};r.last=pose;r.lastFrame=frame;
        }
    }
    std::string Json()const{
        const auto array=[](auto& out,const auto& v,unsigned n){
            out<<'[';for(unsigned i=0;i<n;++i){if(i)out<<',';if(std::isfinite(v[i]))out<<v[i];else out<<"null";}out<<']';};
        std::ostringstream out;std::array<Row,64> rows;Id reused{},refused{},invalid{};
        {std::lock_guard guard(lock_);rows=rows_;reused=reused_;refused=refused_;invalid=invalid_;}
        out<<"{\"overwritten\":"<<reused<<",\"capacityRefusals\":"<<refused<<",\"invalidBindings\":"<<invalid<<",\"rows\":[";
        bool first=true;for(const auto& r:rows)if(r.deadFrame){
            if(!first)out<<',';first=false;
            out<<"{\"scope\":"<<r.body.scope<<",\"episode\":"<<r.body.episode<<",\"id\":"<<r.body.id
               <<",\"generation\":"<<r.body.generation<<",\"host\":"<<r.body.host<<",\"deadFrame\":"<<r.deadFrame
               <<",\"jumpFrame\":"<<r.jumpFrame;
            if(r.jumpFrame){
                out<<",\"lastGoodPosition\":";array(out,r.good.position,3);out<<",\"lastGoodRotation\":";array(out,r.good.rotation,4);
                out<<",\"drawnPosition\":";array(out,r.jump.position,3);out<<",\"drawnRotation\":";array(out,r.jump.rotation,4);
                const auto& w=r.writer;out<<",\"firstObservedWriter\":";
                if(w.site){
                    out<<"{\"name\":\""<<w.site<<"\",\"callerRva\":"<<w.caller<<",\"frame\":"<<w.frame<<",\"input\":";
                    if(w.inputRead)array(out,w.input,w.lanes);else out<<"null";
                    out<<",\"physicsComposite\":";if(w.physicsRead)out<<w.physics;else out<<"null";
                    out<<",\"physicsMotion\":";if(w.physicsRead)out<<w.motion;else out<<"null";
                    out<<",\"before\":";array(out,w.before.position,3);out<<",\"beforeRotation\":";array(out,w.before.rotation,4);
                    out<<",\"after\":";array(out,w.after.position,3);out<<",\"afterRotation\":";array(out,w.after.rotation,4);out<<'}';
                }else out<<"null";
            }
            out<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
}
