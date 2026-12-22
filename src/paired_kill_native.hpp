// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "paired_kill_cache.hpp"
#include "bite_down_quiet.hpp"
#include "injury_evidence.hpp"
#include "infected_matcher_program.hpp"
#include "bystander_native.hpp"
#include "retail_pins.hpp"

namespace standalone::paired_kill::native {
namespace mem=native_join::native;
namespace by=bystander::native;
using Actor=guest_combat::Actor;
using Action=victim_roots::Action;
using Native=nr_enemy::Native;
inline Row Stamp(Kind kind){
    Row r{};r.kind=kind;r.us=enemy_motion::Micros(tw_movement::NowMs());
    r.frame=enemies::WaveFrame();r.segment=segment.load();r.pair.room.scope=enemies::scopeVersion.load();
    return r;
}
inline Room Where(const nr_enemy::Link& link,U scope){
    return {scope,link.hostBoot,link.joinBoot,link.run,link.encounter,link.host};
}
#include "paired_kill_poll.inl"
inline void Receipt(const nr_enemy::Link& link,U scope,const bystander::Frame& f,bool copy){
    if(f.move.victim||!f.move.action)return;
    const auto error=GetLastError();
    auto r=Stamp(f.released?Kind::Release:Kind::Signed);
    r.pair.room=Where(link,scope);r.pair.copy=copy;Signed(r.pair,f);
    r.value=f.move.solved;r.extra=f.move.ticket.infectedWire;journal.Put(r);
    SetLastError(error);
}
inline bool enabled=true;
inline Native originals[4]{};
// Observe requests before stock dispatch. The VM return pointer and last-error
// contract are untouched, even if the ring is full or registration has not run.
template<unsigned I> U* __fastcall Tap(U* result,U count,const U* args,void* vm){
    const auto error=GetLastError();
    U actor{},key{},data{};
    if constexpr(I<2){
        const bool readable=count&&args&&mem::Read(reinterpret_cast<U>(args),data);
        Request(I?Kind::KillQuiet:Kind::Kill,Match::Physical,0,data,count,_ReturnAddress());
        if constexpr(I==1){
            if(bite_down::enabled){
                SetLastError(error);
                return bite_down::Command(count,readable,data,[&]{return originals[I](result,count,args,vm);});
            }
        }else (void)readable;
    }else if(count>=2&&args&&mem::Read(reinterpret_cast<U>(args)+8,key)){
        if constexpr(I==2){
            const bool killed=key==nr_runner::Sid("melee-killed");
            if((killed||key==nr_runner::Sid("pre-finisher-vulnerability"))&&mem::Read(reinterpret_cast<U>(args),actor)){
                if(count>=3)mem::Read(reinterpret_cast<U>(args)+16,data);
                Request(killed?Kind::Fact:Kind::SavedMode,killed?Match::Entity:Match::Attacker,actor,key,data,_ReturnAddress());
            }
        }else if(mem::Read(reinterpret_cast<U>(args),actor)){
            if(count>=3)mem::Read(reinterpret_cast<U>(args)+16,data);
            Request(Kind::Mode,Match::Attacker,actor,key,data,_ReturnAddress());
        }
    }
    SetLastError(error);
    const bool killedFact=I==2&&key==nr_runner::Sid("melee-killed");
    const auto call=killedFact?history_log::Next():0;
    if(call)history_log::Keep(history_log::Bite,"melee killed request","call actor key data",{call,actor,key,data});
    auto* returned=originals[I](result,count,args,vm);
    if(call)history_log::Keep(history_log::Bite,"melee killed return","call returned",{call,returned==result});
    return returned;
}
inline void Install(U base){
    if(enabled){
        image=base;stamp=&Stamp;verify=&Verified;playback=&RequestPlayback;readZero=&ZeroOwner;
        by::traceKillStage=&Receipt;by::traceHandback=&Handback;
    }
    constexpr Native taps[]{&Tap<0>,&Tap<1>,&Tap<2>,&Tap<3>};
    for(unsigned i=0;i<4;++i){
        if(!enabled&&i!=1)continue;
        const auto& pin=retail::paired_kill::Pins[i];
        // Skip unsupported live entries before registering a pin. Once admitted,
        // all startup checks and the shared patch-span guard remain authoritative.
        const auto status=ObserveEntry([&]{return pin_match::Strict(base+pin.rva,pin.size,pin.expected);},
            [&]{return pin_match::Matches(base,pin);},[&]{
                return MH_CreateHook(reinterpret_cast<void*>(base+pin.rva),reinterpret_cast<void*>(taps[i]),
                                     reinterpret_cast<void**>(&originals[i]))==MH_OK;
            });
        if(status==Observer::Created)installed.fetch_or(1u<<i);
    }
}
inline void Draw(U body,mem::Handle job={}){
    if(injuries::until.load(std::memory_order_relaxed)&&(!job.slot||job.slot==injuries::enemySlot.load())){
        const auto error=GetLastError();const auto now=GetTickCount64();
        if(now<=injuries::until.load()){
            const auto actor=job.slot?mem::Resolve(job):body;
            const auto who=guest_combat::Identify(actor);
            if(who.id&&(!job.slot||victim_roots::SameHandle(job,who.handle)))
                injuries::Sample(now,enemies::scopeVersion.load(),who.handle.slot,who.handle.generation,true);
        }
        SetLastError(error);
    }
    if(job.slot){
        if(job.slot!=npcSlots[0].load(std::memory_order_relaxed)&&job.slot!=npcSlots[1].load(std::memory_order_relaxed))return;
        const auto error=GetLastError();body=mem::Resolve(job);SetLastError(error);
    }
    if(!body)return;
    for(const auto& watchedBody:watched){
        if(body!=watchedBody.load(std::memory_order_relaxed))continue;
        const auto error=GetLastError();
        auto row=Stamp(Kind::Draw);const auto who=guest_combat::Identify(body);
        bystander::Pose pose{};
        if(row.frame&&who.id&&(!job.slot||victim_roots::SameHandle(job,who.handle))&&
           by::Displayed(who,body,pose)&&row.frame==enemies::WaveFrame()){
            row.subject=body;row.value=who.handle.generation;row.extra=who.id;
            row.xyz={pose.position[0],pose.position[1],pose.position[2]};
            journal.Put(row,Match::Body,verify);
        }
        SetLastError(error);break;
    }
}
inline void Poll(void* context,bool held){
    if(!enabled||!context||held||!r15_context::OwnsIdleFrame())return;
    const auto error=GetLastError();
    const auto& link=by::traceKillLink;const auto scope=enemies::scopeVersion.load();
    const auto room=Where(link,scope);const auto now=GetTickCount64();
    if(now<=injuries::until.load()){
        const auto body=mem::Player(0);const auto who=guest_combat::Identify(body);
        if(who.id)if(const auto c=Current(who,body,true))
            injuries::Sample(now,scope,who.handle.slot,who.handle.generation,false,c->name);
    }
    for(unsigned i=0;i<2;++i){
        if(!scope||scope!=by::scriptScope||!link.hostBoot||!link.joinBoot||!link.run||!link.encounter||!enemies::worldActive||!native_join::shared.actorAllowed){
            if(watches[i].last){Emit(Kind::Lost,watches[i].p);Clear(i);}
        }else Poll(room,i,now);
    }
    SetLastError(error);
}
}
