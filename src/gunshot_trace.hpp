// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "audio_identity.hpp"
#include "enemy_wound_fiber.hpp"
#include "enemy_wound_wire.hpp"
#include "hit_visual_owner.hpp"
#include <algorithm>
#include <array>
#include <mutex>
#include <optional>
#include <sstream>
#include <vector>

namespace standalone::gunshot_trace {
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
using Body=r15_audio::identity::Body;
using Vec=std::array<float,3>;
using Geometry=std::optional<Vec>;
enum class Source {Damage,Material,Selector};
inline Geometry XYZ(const auto& v){
    if(!v)return {};
    Vec xyz{(*v)[0],(*v)[1],(*v)[2]};
    return std::all_of(xyz.begin(),xyz.end(),[](float n){return std::isfinite(n);})?Geometry{xyz}:Geometry{};
}
struct Contact {
    hits::Scope scope{};
    hits::Target target{};
    Body shooter{},victim{};
    Id weapon{},at{};
    Geometry point{},ray{};
    unsigned zone{UINT32_MAX};
    bool host{};
    Source source{Source::Damage};
};
struct Frame {Id token{};Ptr event{},shooter{},victim{};Id weapon{};Body physical{},target{};};
inline enemy_wound_fiber::Slot<Frame> active;
inline Id Token(Ptr shooter,Ptr victim,Id weapon){
    const auto* f=active.Get();
    return f&&f->shooter==shooter&&f->victim==victim&&f->weapon==weapon&&
        r15_audio::identity::Resolve(f->physical)==shooter&&r15_audio::identity::Resolve(f->target)==victim?f->token:0;
}
struct Row {
    Contact contact{};
    Id token{},hitSerial{};
    hits::HealthChange hp{};
    Ptr controller{},descriptor{};
    Id clip{},firstFrame{},firstTick{},selectedAt{};
    float phase{};
    bool watching{};
};
struct Observation {
    Id token{},at{},resource{},effectSerial{};
    const char* stage{};
    std::optional<enemy_wounds::Outcome> output;
};
// A material job can finish on another fiber, before or after the NPC response.
// An exact, unique geometry match is diagnostic only. It never authorizes presentation.
inline Id MatchContact(const Row& material,const auto& contacts){
    const auto& m=material.contact;
    if(m.source==Source::Damage||!m.point||!m.ray||*m.ray==Vec{})return 0;
    Id match{};
    for(const auto& row:contacts){
        const auto& c=row.contact;
        if(!row.token||c.source!=Source::Damage||c.scope!=m.scope||c.host!=m.host||c.shooter!=m.shooter||
           c.victim!=m.victim||c.weapon!=m.weapon||c.point!=m.point||c.ray!=m.ray||
           (std::max)(m.at,c.at)-(std::min)(m.at,c.at)>250)continue;
        if(match)return 0;
        match=row.token;
    }
    return match;
}
class Journal {
    mutable std::mutex mutex_;
    std::array<Row,96> contacts_{};
    std::array<Observation,512> events_{};
    struct WaitingEffect {Id token,at;enemy_wounds::Outcome fields;};
    std::vector<WaitingEffect> waiting_;
    void FinishWaiting(Id token,Id now,bool evict=false){
        std::erase_if(waiting_,[&](const WaitingEffect& effect){
            auto& row=contacts_[(effect.token-1)%contacts_.size()];
            if(row.token!=effect.token)return true;
            const char* reason=nullptr;Id serial{};
            if(now>=effect.at&&now-effect.at>=enemy_wounds::LifetimeMs)reason="owner output expired before measured hit";
            else if(effect.token!=token)return false;
            else if(evict)reason="contact retired before target was measured";
            else{
                const auto result=enemy_wounds::channel.QueueEffect(row.contact.scope,row.contact.target,effect.fields,now,
                    row.contact.victim.generation,effect.at,true);
                serial=result.serial;reason=result.reason;
            }
            events_[observations_++%events_.size()]={effect.token,now,0,serial,
                serial?"owner output queued at measured hit":reason,effect.fields};
            return true;
        });
    }
    Id count_{},observations_{};
    std::atomic<bool> pending_{};
public:
    Id Begin(const Contact& c){
        if(!c.scope||!c.shooter||!c.victim||c.shooter==c.victim||!c.weapon)return 0;
        std::lock_guard lock(mutex_);
        const auto token=++count_;
        auto& slot=contacts_[(token-1)%contacts_.size()];
        if(!waiting_.empty())FinishWaiting(slot.token,c.at,true);
        slot={c,token};
        return token;
    }
    void Hit(Id token,const hits::Scope& scope,const hits::Target& target,Id serial,hits::HealthChange hp){
        if(!token||!serial||!target)return;
        std::unique_lock lock(mutex_);
        auto& row=contacts_[(token-1)%contacts_.size()];
        if(row.token!=token||row.contact.scope!=scope||row.contact.victim.id!=(row.contact.host?target.hostId:target.guestId)||
           (row.contact.target&&row.contact.target!=target)||(row.hitSerial&&row.hitSerial!=serial))return;
        row.contact.target=target;row.hitSerial=serial;row.hp=hp;
        const auto joint=hit_visuals::owner.Hit(token,scope,target,serial,hp);
        if(hp.Valid()&&!waiting_.empty())FinishWaiting(token,GetTickCount64());
        lock.unlock();
        if(auto* hit=limb_record::active.Get();hit&&hit->shot.trace==token){
            hit->Add({0,0,0,limb_record::Kind::Signed,serial,0,0,0,hp.before,hp.after});
            if(joint)hit->Add({0,0,0,limb_record::Kind::Signed,serial,joint,0,0,hp.before,hp.after});
        }
    }
    enemy_wounds::CaptureResult AwaitMeasured(Id token,const hits::Scope& scope,Body shooter,Body victim,
                                              const enemy_wounds::Outcome& fields,Id now){
        if(!token||!shooter||!victim)return {0,"no physical damage contact for unbound effect"};
        std::lock_guard lock(mutex_);
        const auto& row=contacts_[(token-1)%contacts_.size()];
        const auto& c=row.contact;
        if(row.token!=token||c.source!=Source::Damage||c.scope!=scope||c.shooter!=shooter||c.victim!=victim||
           now<c.at||now-c.at>=enemy_wounds::LifetimeMs)return {0,"owner effect does not match the physical damage contact"};
        if(row.hitSerial&&row.hp.Valid())return enemy_wounds::channel.QueueEffect(scope,c.target,fields,now,victim.generation,now,true);
        if(waiting_.size()>=enemy_wounds::Capacity)return {0,"unbound owner effect queue full"};
        waiting_.push_back({token,now,fields});
        return {0,"owner output awaits measured hit",true};
    }
    bool SameImpact(Id token,const Geometry& point,const Geometry& ray)const{
        if(!token||!point||!ray||*ray==Vec{})return false;
        std::lock_guard lock(mutex_);
        const auto& row=contacts_[(token-1)%contacts_.size()];
        return row.token==token&&row.contact.point==point&&row.contact.ray==ray;
    }
    void Note(Id token,const char* stage,Id resource=0,Id serial=0,const enemy_wounds::Outcome* output=nullptr){
        if(!token)return;
        const Id now=GetTickCount64();
        std::lock_guard lock(mutex_);
        if(contacts_[(token-1)%contacts_.size()].token==token)
            events_[observations_++%events_.size()]={token,now,resource,serial,stage,output?std::optional(*output):std::nullopt};
    }
    void Output(Id token,const char* stage,Id resource,Id serial,const auto& fields){
        if(token){const enemy_wounds::Outcome outcome=fields;Note(token,stage,resource,serial,&outcome);}
    }
    void Selected(Id token,Ptr controller,Ptr descriptor,Id clip,Id now){
        if(!token||!controller||!descriptor||!clip)return;
        std::lock_guard lock(mutex_);
        auto& row=contacts_[(token-1)%contacts_.size()];
        if(row.token!=token||row.clip)return;
        row.controller=controller;row.descriptor=descriptor;row.clip=clip;
        row.selectedAt=now;row.watching=true;pending_=true;
    }
    bool Pending()const{return pending_.load(std::memory_order_relaxed);}
    template<class Read> void Poll(const hits::Scope& scope,Id now,Id frame,Read read){
        if(!frame||!Pending())return;
        std::array<Id,96> tokens{};unsigned count{};
        {std::lock_guard lock(mutex_);
         for(auto& row:contacts_)if(row.watching){
             if(row.contact.scope!=scope||now<row.selectedAt||now-row.selectedAt>1000)row.watching=false;
             else tokens[count++]=row.token;
         }
         pending_=count!=0;}
        for(unsigned i=0;i<count;++i){
            Row copy;
            {std::lock_guard lock(mutex_);copy=contacts_[(tokens[i]-1)%contacts_.size()];}
            if(copy.token!=tokens[i]||!copy.watching)continue;
            bool ended=false;const auto phase=read(copy,ended);
            std::lock_guard lock(mutex_);
            auto& row=contacts_[(copy.token-1)%contacts_.size()];
            if(copy.token!=row.token||!row.watching)continue;
            if(ended)row.watching=false;
            else if(phase&&std::isfinite(*phase)&&*phase>0&&*phase<=1){
                row.phase=*phase;row.firstFrame=frame;row.firstTick=now;row.watching=false;
            }
        }
    }
    std::string Json()const{
        std::vector<Row> rows;
        std::vector<Observation> events;
        Id contactLoss{},eventLoss{};
        {std::lock_guard lock(mutex_);
         contactLoss=count_-(std::min<Id>)(count_,contacts_.size());
         eventLoss=observations_-(std::min<Id>)(observations_,events_.size());
         for(Id i=contactLoss;i<count_;++i)rows.push_back(contacts_[i%contacts_.size()]);
         for(Id i=eventLoss;i<observations_;++i)events.push_back(events_[i%events_.size()]);}
        std::ostringstream out;
        const auto vec=[&](const Geometry& v){
            if(v)out<<'['<<(*v)[0]<<','<<(*v)[1]<<','<<(*v)[2]<<']';else out<<"null";
        };
        out.precision(9);
        out<<"{\"overwrittenContacts\":"<<contactLoss<<",\"overwrittenEvents\":"<<eventLoss<<",\"contacts\":[";
        bool comma=false;
        for(const auto& r:rows){
            if(comma)out<<',';comma=true;
            const auto& c=r.contact;
            const char* origin=c.source==Source::Damage?"damage":c.source==Source::Material?"material":"selector";
            out<<"{\"id\":"<<r.token<<",\"source\":\""<<origin<<"\",\"tick\":"<<c.at
               <<",\"hostBoot\":"<<c.scope.hostBoot<<",\"guestBoot\":"<<c.scope.guestBoot<<",\"run\":"<<c.scope.run
               <<",\"encounter\":"<<c.scope.encounter<<",\"hostOrigin\":"<<c.host<<",\"shooter\":"<<c.shooter.id
               <<",\"shooterGeneration\":"<<c.shooter.generation<<",\"victim\":"<<c.victim.id<<",\"generation\":"<<c.victim.generation<<",\"weapon\":"<<c.weapon
               <<",\"spawner\":"<<c.target.spawner<<",\"occurrence\":"<<c.target.occurrence<<",\"hostId\":"<<c.target.hostId
               <<",\"guestId\":"<<c.target.guestId<<",\"hitSerial\":"<<r.hitSerial<<",\"zone\":";
            if(c.zone!=UINT32_MAX)out<<c.zone;else out<<"null";
            out<<",\"point\":";vec(c.point);out<<",\"ray\":";vec(c.ray);
            if(r.hp.Valid())out<<",\"beforeHp\":"<<r.hp.before<<",\"afterHp\":"<<r.hp.after;
            if(c.source!=Source::Damage){
                const auto oldest=rows.front().contact.at;
                const bool complete=!contactLoss||(c.at>=oldest&&c.at-oldest>250);
                out<<",\"geometryMatch\":"<<(complete?MatchContact(r,rows):0);
            }
            if(r.clip)out<<",\"selectedClip\":"<<r.clip<<",\"selectedTick\":"<<r.selectedAt<<",\"firstEvaluatedFrame\":"<<r.firstFrame
                         <<",\"firstEvaluatedTick\":"<<r.firstTick<<",\"firstPhase\":"<<r.phase;
            out<<'}';
        }
        out<<"],\"events\":[";comma=false;
        for(const auto& e:events){
            if(comma)out<<',';comma=true;
            out<<"{\"id\":"<<e.token<<",\"tick\":"<<e.at<<",\"stage\":\""<<e.stage
               <<"\",\"resource\":"<<e.resource<<",\"effectSerial\":"<<e.effectSerial;
            if(e.output)out<<",\"effect\":"<<std::visit([](const auto& f){return Details(f);},*e.output);
            out<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
inline void Bind(Ptr victim,const hits::Scope& scope,const hits::Target& target,Id serial,hits::HealthChange hp){
    if(const auto* f=active.Get();f&&f->victim==victim&&r15_audio::identity::Resolve(f->target)==victim)
        journal.Hit(f->token,scope,target,serial,hp);
}
} // namespace standalone::gunshot_trace
