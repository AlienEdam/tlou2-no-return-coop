// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "deadly_bite.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "lib/join-run/native_memory.hpp"
#include "retail_pins.hpp"

namespace standalone::deadly_bite {
namespace mem=native_join::native;
struct Visit {
    mutable Ticket ticket{};
    Id action{},row{},program{};
    mutable bool used{},eligible{},script{},health{};
    void Log(const char* why)const{ticket.Note(why,GetTickCount64());}
};
inline r21_enemy_evaluation::FiberValues<Visit> visits;
inline const char* (*current)(const Key&,Id){};
inline std::atomic<Id> requests{};
struct Errors {DWORD value{GetLastError()};~Errors(){SetLastError(value);}};
inline bool Prepare(Id base){
    if(!enabled)return true;
    for(const auto& pin:retail::bite::Pins)if(!pin_match::Matches(base,pin))return false;
    return visits.Prepare();
}
inline bool SameRow(const Visit& v){
    const auto& c=v.ticket.key.cast;const auto* h=Definition(c.move.action);
    unsigned generation{},count{};Id def{},name{},list{},rows{},program{},kind{};
    return h&&mem::Read(v.action+0x94,generation)&&
        ((v.action==c.patientAction&&generation==c.patientGeneration)||(v.action==c.holderAction&&generation==c.holderGeneration))&&
        mem::Read(v.action+0xe90,def)&&def&&mem::Read(def,name)&&name==c.move.action&&
        mem::Read(def+0xb0,list)&&list&&mem::Read(list,count)&&count==h->count&&
        mem::Read(list+8,rows)&&rows&&v.row==rows+0x38ULL*h->row&&
        mem::Read(v.row+16,kind)&&kind==109&&mem::Read(v.row,program)&&program&&program==v.program;
}
inline bool Live(const Visit& v){
    const auto& t=v.ticket;
    const char* why=!local->Current(t)?"ticket closed":current(t.key,GetTickCount64());
    if(!why&&!SameRow(v))why="failure row changed";
    if(!why&&!t.key.Timely(GetTickCount64()))why="deadline";
    if(!why&&!local->Current(t))why="ticket changed";
    if(why)v.Log(why);
    return !why;
}
template<class Run> void Within(const Visit* visit,Run& run){
    visits.Within(visit,[](void* p){(*static_cast<Run*>(p))();},&run);
}
// The outer dispatch owns the decision until search and construction return.
template<class Run> void Dispatch(Id action,Id row,Run run){
    if((!enabled||!local->Active())&&!visits.Any()){run();return;}
    Visit v{};bool matched{};
    {
        Errors preserve;
        v.ticket=local->Read();v.action=action;v.row=row;
        const auto& c=v.ticket.key.cast;
        matched=v.ticket.stamp&&action&&(action==c.patientAction||action==c.holderAction);
        if(matched){
            v.ticket.request=++requests;
            if(!row||!mem::Read(row,v.program))v.Log("unreadable row");
        }
    }
    Within(matched?&v:nullptr,run);
}
template<class Run> bool Eligible(Id action,Id row,Id caller,Run run){
    if(!visits.Any())return run();
    Errors error;
    const auto* v=visits.Current();
    const bool full=v&&!v->eligible&&v->action==action&&v->row==row&&caller==mem::game+retail::bite::EligibilityReturn;
    bool result{};auto invoke=[&]{SetLastError(error.value);result=run();error.value=GetLastError();};
    if(full)v->eligible=true;
    Within(full?v:nullptr,invoke);
    if(full){
        v->eligible=false;
        if(v->used){
            if(!result&&local&&grab_replay::StandingShared(v->ticket.key.scope))local->Refuse(v->ticket);
            v->Log(result?"eligible":"eligibility refused");
        }
    }
    return result;
}
inline bool Answer(Id actor,Id caller){
    if(!visits.Any()||caller!=mem::game+retail::bite::DeathReturn)return false;
    Errors preserve;const auto* v=visits.Current();
    if(!v||!v->eligible||actor!=v->ticket.key.cast.patientBody)return false;
    if(v->ticket.State()!=Open||v->used){v->Log("answer already used");return false;}
    if(!Live(*v)||!local->Change(v->ticket,Answered))return false;
    v->used=true;v->Log("death answer");return true;
}
// Save the exact caller before stock can reuse the argument slot as its output.
template<class Has,class Get> inline const Visit* HealthCall(const Id* args,Has has,Get get){
    const auto* v=visits.Current();Id actor{},frame{},fn{};unsigned pc{};
    if(!v||!v->script||v->health||!has(6))return nullptr;
    get(6,&frame);
    return mem::Read(frame,pc)&&pc==43&&mem::Read(frame+8,fn)&&fn==v->program&&
        mem::Read(reinterpret_cast<Id>(args),actor)&&actor==v->ticket.key.player?v:nullptr;
}
inline void HealthResult(const Visit& v,Id* out){
    if(!v.health&&Live(v)){v.health=true;*out=0;v.Log("health answer");}
}
inline bool Matches(const grab_replay::Cast& c,void* args,bool& foreign){
    const Id p=reinterpret_cast<Id>(args);Id def{},move{};victim_roots::Lineage line{};
    std::array<mem::Handle,4> roles{};
    if(!p||!mem::Read(p+8,roles))return false;
    foreign=roles[0].slot!=c.enemySlot||roles[0].generation!=c.enemyGeneration||
        roles[1].slot!=c.playerSlot||roles[1].generation!=c.playerGeneration||roles[2].slot||roles[3].slot;
    return !foreign&&mem::Read(p,def)&&def&&mem::Read(def,move)&&move==Definition(c.move.action)->move&&
        mem::Read(p+0x3c0,line)&&victim_roots::Follows(line,c.lineage);
}
using Constructor=Id(__fastcall*)(void*);
inline Id Construct(void* args,Constructor stock){
    if(!visits.Any())return stock(args);
    const auto error=GetLastError();const auto* v=visits.Current();
    Ticket t{};Phase previous=Closed;
    if(v&&!v->eligible){
        t=v->ticket;
        bool foreign{};const bool same=Matches(t.key.cast,args,foreign);
        if(foreign){SetLastError(error);return stock(args);}
        if(v->used){
            if(!same)v->Log("request roles, move or lineage changed");
            if(!same||!Live(*v)||!local->Change(t,Building)){v->Log("commit refused");SetLastError(error);return 0;}
            previous=Answered;
        }else if(same){
            const auto phase=local->Refresh(t);
            if(phase==Built||local->BuiltFor(t)){v->Log("duplicate");SetLastError(error);return 0;}
            if((phase==Open||phase==Answered)&&local->Change(t,Stock))previous=phase;
        }
    }
    Id result{};SetLastError(error);
    __try{result=stock(args);}
    __finally{
        if(previous!=Closed){
            const auto after=GetLastError();
            local->Change(t,result?(v->used?Built:Stock):previous);
            v->Log(result?(v->used?"bite constructed":"stock constructed"):"no action");
            SetLastError(after);
        }
    }
    return result;
}
}
