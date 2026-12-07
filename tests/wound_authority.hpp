#pragma once
#include "wound_contacts.hpp"

namespace r267_wound_authority_tests {
namespace w=r267_wound_contact_tests;
namespace gc=standalone::guest_combat;
namespace en=standalone::enemies;
using Ptr=std::uintptr_t;

struct Parked {
    w::Room& room;
    unsigned target{};
    bool debit{},health{},entered{},resumed{},nested{},clear{};
};

inline void WINAPI Hold(void* data){
    auto& job=*static_cast<Parked*>(data);
    const auto component=job.room.Hp(job.target),id=job.room.rows[job.target].key.id;
    const auto owned=[&]{return gc::issuingComponent==(job.debit?component:0)&&en::applyingHostHealth==(job.health?id:0);};
    {
        std::optional<gc::ScopedDebit> debit;
        std::optional<en::HealthScope> health;
        if(job.debit)debit.emplace(component);
        if(job.health)health.emplace(id);
        job.entered=owned();
        SwitchToFiber(job.room.caller);
        job.resumed=owned();
        {
            const gc::ScopedDebit empty(0);
            const en::HealthScope nested(0xfedcba9876543210ULL);
            job.nested=!gc::issuingComponent&&en::applyingHostHealth==0xfedcba9876543210ULL;
        }
        job.nested=job.nested&&owned();
    }
    job.clear=!gc::issuingComponent&&!en::applyingHostHealth;
    SwitchToFiber(job.room.caller);
}

inline std::uint8_t __fastcall GuestDebit(void* event,void*){
    auto& trial=*w::From(event);auto& room=trial.game;const auto component=room.Hp(trial.slot);
    SwitchToFiber(room.caller);
    const auto now=GetTickCount64();
    if(!gc::CaptureDebit(w::room,room.owner.handle,component,static_cast<float>(trial.loss),now,en::applyingHostHealth)&&
       !gc::CaptureSet(w::room,room.owner.handle,component,150-static_cast<int>(trial.loss),now,en::applyingHostHealth))trial.StockDebit();
    return 73;
}

inline void WINAPI Physical(void* data){
    auto& trial=*static_cast<w::Trial*>(data);auto& room=trial.game;
    if(room.host)trial.returned=w::HostTrack(trial);
    else trial.returned=gc::RunContact(room.copies,room.channel,w::room,room.owner.handle,w::image,
        reinterpret_cast<Ptr>(trial.event->data.data()),room.victims[trial.slot].Address(),GetTickCount64(),&GuestDebit,false,{},nullptr,true);
    SwitchToFiber(room.caller);
}

inline void Compare(bool host,bool sameTarget,void* caller){
    auto room=std::make_unique<w::Room>(host,caller);w::Trial shot{*room,0,51};
    // P1's measured watch checks the component guard. P2's health tap checks the
    // host-applied enemy ID. The parked callback does not write health.
    Parked job{*room,sameTarget?0u:1u,host,!host};
    auto* signedJob=CreateFiber(0,&Hold,&job);auto* physical=CreateFiber(0,&Physical,&shot);
    if(!signedJob||!physical){if(signedJob)DeleteFiber(signedJob);if(physical)DeleteFiber(physical);throw std::runtime_error("create replay ownership fibers");}
    SwitchToFiber(signedJob);
    const bool callerClear=!gc::issuingComponent&&!en::applyingHostHealth;
    SwitchToFiber(physical);SwitchToFiber(physical);SwitchToFiber(signedJob);
    DeleteFiber(physical);DeleteFiber(signedJob);
    int hp{};w::Check(job.entered&&job.resumed&&job.nested&&job.clear&&callerClear&&shot.returned==73&&shot.writes==1&&
        w::mem::Read(room->Hp(0)+0x40,hp)&&hp==99,"a signed submission borrowed another fiber's native damage guard");
    const std::string_view label=host?"Standalone-r41-host-enemy-hit":"Standalone-r23-guest-enemy-hit";
    const auto mac=encounter_join::Hmac(room->key,{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
    unsigned sent{};
    room->channel.Flush(GetTickCount64(),[&](w::hit::Bytes packet){
        w::hit::Event event{};w::hit::Kind kind{};unsigned age{};
        w::Check(w::hit::Decode(mac,packet,kind,event,age)&&kind==w::hit::Kind::Request&&event.scope==w::room&&
           event.target==w::Room::Target(0)&&event.cause==w::hit::Cause::MeasuredBullet&&event.serial&&event.amount==51.f&&
           event.health.before==150.f&&event.health.after==99.f,"physical shot was signed for the wrong enemy or health change");
        ++sent;
    });
    w::Check(sent==1&&room->channel.queued==1,"a paused signed replay swallowed or duplicated a physical shooter's measured event");
}

inline void Run(){
    const bool converted=!IsThreadAFiber();auto* caller=converted?ConvertThreadToFiber(nullptr):GetCurrentFiber();
    w::Check(caller,"identify current damage worker");
    try{for(bool host:{false,true})for(bool same:{false,true})Compare(host,same,caller);}
    catch(...){if(converted)ConvertFiberToThread();throw;}
    if(converted)ConvertFiberToThread();
}
}
