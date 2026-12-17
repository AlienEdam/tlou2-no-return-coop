// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_input_trace.hpp"

namespace standalone::motion_journal {
using Id=std::uint64_t;
using partner_input::Context;
enum Kind:Id {JobIn=1,JobOut,Placement,Readback,Write,Written,CacheBefore,CacheAfter,
    TargetIn,TargetOut,Reset,Step,ControllerIn,ControllerOut,Bound,Repair,GroundIn,GroundOut,
    SolverIn,SolverOut,JointIn,JointOut,Ankle,Checked,Operand,Move,Refusal,Retained,CacheDestination};
enum Trigger:unsigned {Rolling,Cache,Position,Foot,Relocation,RecentMove,Stops,Count};
struct Row {
    Id order,tick,session,node,sub,run,handle,generation,actor,rig,controller,life,frame,job,thread,seq,stream,start,
       kind,site,detail,address,mask,call;
    unsigned words[64];
};
static_assert(sizeof(Row)==448);
constexpr unsigned Capacity=512,Tail=160;
struct Bank {
    Id cursor,trigger,remaining;
    Row rows[Capacity];
    void Append(const Row& row,bool fire){
        if(trigger&&!remaining)return;
        auto& dest=rows[cursor%Capacity];
        // An interrupted slot is never a committed operand.
        _InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&dest.order),0);
        std::memcpy(reinterpret_cast<char*>(&dest)+sizeof(Id),reinterpret_cast<const char*>(&row)+sizeof(Id),sizeof(Row)-sizeof(Id));
        _InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&dest.order),row.order);
        ++cursor;
        if(trigger)--remaining;
        else if(fire){trigger=row.order;remaining=Tail;}
    }
};
struct Journal {Id magic,version,capacity,bytes;Bank banks[Count];};
inline Journal* journal{};
inline constexpr Id Magic=0x314b494e52504eull;
inline std::atomic_flag writing{};
inline std::atomic<Id> lost{},serial{},jobCounter{},calls{};
inline std::atomic<DWORD> startupError{};
inline thread_local Id job{},call{};
inline Id lastActor{},lastTicket{},lastHandle{},lastGeneration{},lastEpoch{};
inline void Start(const std::filesystem::path& path){
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE){startupError=GetLastError();return;}
    HANDLE map=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,sizeof(Journal),nullptr);
    if(map){
        auto* view=MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(Journal));
        if(view){
            journal=::new(view) Journal{};
            journal->version=2;journal->capacity=Capacity;journal->bytes=sizeof(Row);journal->magic=Magic;
        }else startupError=GetLastError();
        CloseHandle(map);
    }else startupError=GetLastError();
    CloseHandle(file);
}
struct Event {
    Row row{};
    Event(Context c,Kind k,Id where=0,Id detail=0,Id address=0){
        const auto& l=c.life;
        if(!l.actor||!journal)return;
        row={0,GetTickCount64(),l.ticket,l.node,l.sub,l.run,l.handle,l.generation,l.actor,l.rig,l.controller,
             c.epoch,partner_input::frameNumber.load(),job,GetCurrentThreadId(),c.seq,c.stream,c.start,k,where,detail,address,0,call,{}};
    }
    bool Add(unsigned offset,const void* p,unsigned count){
        if(!row.actor||!p||offset>=64||count>64-offset||!motion_warning::Copy(row.words+offset,p,count*4))return false;
        row.mask|=Id{1}<<offset;return true;
    }
    void Send(Trigger trigger=Rolling){
        if(!row.actor)return;
        if(writing.test_and_set(std::memory_order_acquire)){++lost;return;}
        auto& banks=journal->banks;
        // A new life's first event may be a setter, even with an old job still in flight.
        if(row.life<lastEpoch){
            ++lost;writing.clear(std::memory_order_release);return;
        }
        if(lastTicket!=row.session||lastHandle!=row.handle||lastGeneration!=row.generation||lastEpoch!=row.life){
            lastEpoch=row.life;
            lastActor=0;lastTicket=row.session;lastHandle=row.handle;lastGeneration=row.generation;
            for(unsigned i=Cache;i<=RecentMove;++i)banks[i].trigger=banks[i].remaining=0;
        }
        const bool moved=lastActor&&lastActor!=row.actor;
        lastActor=row.actor;
        row.order=++serial;
        for(unsigned i=0;i<Relocation;++i)banks[i].Append(row,i!=Rolling&&trigger==i);
        banks[Relocation].Append(row,moved);
        // Never freeze the final move history. Retain each new body and the
        // following operands even after hundreds of earlier relocations.
        auto& recent=banks[RecentMove];
        if(moved||recent.remaining){
            if(moved){recent.trigger=row.order;recent.remaining=1+16;}
            recent.Append(row,false);
        }
        if(row.kind==Refusal)banks[Stops].Append(row,false);
        writing.clear(std::memory_order_release);
    }
};
struct JobScope {
    Context c;
    Id previous=job,previousCall=call,type;
    JobScope(Context input,Id kind):c(input),type(kind){
        job=c.life.actor?++jobCounter:0;call=0;
        if(job)Event(c,JobIn,type).Send();
    }
    ~JobScope(){if(job)Event(c,JobOut,type).Send();job=previous;call=previousCall;}
};
struct CallScope {
    Id previous=call;
    explicit CallScope(bool active){if(active)call=++calls;}
    ~CallScope(){call=previous;}
};
inline Context Actor(Id actor){
    const auto c=partner_input::Job();
    return actor&&actor==c.life.actor?c:partner_input::Actor(actor);
}
inline void Record(Context c,Kind k,Id site,Id detail,const void* p,unsigned words,Trigger trigger=Rolling){
    if(!c.life.actor||!journal)return;
    Event e(c,k,site,detail,reinterpret_cast<Id>(p));e.Add(0,p,words);e.Send(trigger);
}
inline void Frame(Context c,Kind k,Id site,Id detail,Trigger trigger=Rolling){
    if(c.life.actor)Record(c,k,site,detail,reinterpret_cast<void*>(c.life.actor+0x100),20,trigger);
}
} // namespace standalone::motion_journal
