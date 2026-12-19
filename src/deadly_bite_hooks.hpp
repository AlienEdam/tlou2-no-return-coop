// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "deadly_bite.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "lib/join-run/native_memory.hpp"
#include "retail_pins.hpp"

namespace standalone::deadly_bite {
namespace mem=native_join::native;
struct Visit {
    Ticket permit{};
    Id action{},row{},program{};
    bool failure{},dispatch{};mutable bool answered{};
};
inline r21_enemy_evaluation::FiberValues<Visit> visits;
inline bool (*current)(const Key&,Id){};
inline bool Prepare(Id base){
    if(!enabled)return true;
    for(const auto& pin:retail::bite::Pins)if(!pin_match::Matches(base,pin))return false;
    return visits.Prepare();
}
inline bool Watching(){return enabled&&local&&local->Active();}
struct Errors {DWORD value{GetLastError()};~Errors(){SetLastError(value);}};
inline bool SameRow(const Visit& v){
    const auto& k=v.permit.key;
    const auto* h=Definition(k.hold);
    unsigned generation{},count{};Id def{},name{},list{},rows{},program{},kind{};
    return h&&mem::Read(v.action+0x94,generation)&&k.Action(v.action,generation)&&
        mem::Read(v.action+0xe90,def)&&def&&mem::Read(def,name)&&name==k.hold&&
        mem::Read(def+0xb0,list)&&list&&mem::Read(list,count)&&count==h->count&&
        mem::Read(list+8,rows)&&rows&&v.row==rows+0x38ULL*(h->row+(v.failure?0:4))&&
        mem::Read(v.row+16,kind)&&kind==109&&mem::Read(v.row,program)&&program&&program==v.program;
}
inline bool Permitted(const Visit& v,Id now){
    return v.failure&&v.dispatch&&local->Allows(v.permit,now)&&SameRow(v)&&current&&
        current(v.permit.key,now)&&local->Allows(v.permit,now);
}
// A nested query, including an event-only check on exactly this row, masks
// the outer evaluation. The scopes follow the engine fiber across workers.
template<class Run> void Within(Visit* visit,Run& run){
    visits.Within(visit,[](void* p){(*static_cast<Run*>(p))();},&run);
}
template<class Run> void Dispatch(Id action,Id row,Run run){
    if(!Watching()&&!visits.Any()){run();return;}
    Visit v{};bool matched{};
    {
        Errors preserve;
        v.permit=local->Read();v.action=action;v.row=row;
        if(v.permit&&(action==v.permit.key.victimAction||action==v.permit.key.enemyAction)&&row&&mem::Read(row,v.program)){
            v.failure=true;matched=SameRow(v);
            if(!matched){v.failure=false;matched=SameRow(v);}
        }
    }
    Within(matched?&v:nullptr,run);
}
template<class Run> bool Eligible(Id action,Id row,Id caller,Run run){
    if(!visits.Any())return run();
    Visit v{};bool matched{};
    {
        Errors preserve;
        if(const auto* outer=visits.Current();outer&&!outer->dispatch&&outer->action==action&&outer->row==row){
            v=*outer;v.dispatch=caller==mem::game+retail::bite::EligibilityReturn;
            matched=v.dispatch;
            if(!matched)Note(v.permit.key,GetTickCount64(),"event-only query, stock");
        }
    }
    bool result{};auto invoke=[&]{result=run();};
    Within(matched?&v:nullptr,invoke);
    if(matched){
        Errors preserve;
        Note(v.permit.key,GetTickCount64(),v.failure?(result?"failure eligible":"failure refused"):
            (result?"stock end eligible":"stock end refused"));
    }
    return result;
}
inline bool Answer(Id actor,Id caller){
    if(!visits.Any()||caller!=mem::game+retail::bite::DeathReturn)return false;
    Errors preserve;
    const auto* v=visits.Current();
    if(!v||!v->dispatch||!v->failure)return false;
    const auto now=GetTickCount64();
    const bool yes=!v->answered&&actor==v->permit.key.patientBody&&Permitted(*v,now);
    if(yes)v->answered=true;
    Note(v->permit.key,now,yes?"failure death question, dead":"failure death question, living");
    return yes;
}
struct Selection {Ticket permit{};Choice choice{};Id move{};};
inline Selection Before(void* args){
    if(!Watching()||!args)return {};
    Errors preserve;
    auto t=local->Read();if(!t)return {};
    const auto& k=t.key;
    const Id p=reinterpret_cast<Id>(args);
    Id def{},move{};victim_roots::Lineage l{};
    std::array<mem::Handle,4> roles{};
    if(!mem::Read(p,def)||!def||!mem::Read(def,move)||!move||!mem::Read(p+8,roles)||
       !mem::Read(p+0x3c0,l)||!k.Next(l))return {};
    const auto patient=[&](const mem::Handle& h){return h.slot==k.victimSlot&&h.generation==k.victimLife;};
    if(!std::any_of(roles.begin(),roles.end(),patient))return {};
    unsigned participants{};
    for(auto h:roles)if(mem::Resolve(h))++participants;
    const bool exact=patient(roles[1])&&roles[0].slot==k.enemySlot&&roles[0].generation==k.enemyLife;
    const auto now=GetTickCount64();
    if(participants<2&&!exact)return {};
    const bool live=exact&&participants==2&&t.State()==Open&&current&&current(k,now);
    const auto choice=local->Select(t,now,move,exact,live);
    return {t,choice,move};
}
inline void After(const Selection& s,Id action){
    if(s.choice!=Choice::Reserve)return;
    Errors preserve;
    local->Finish(s.permit,GetTickCount64(),s.move,action!=0);
}
}
