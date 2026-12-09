#pragma once
#include "guest_combat.hpp"
#include "peer_death_damage.hpp"
#include "process_activity.hpp"

namespace standalone::lethal_blow {
namespace gc=guest_combat;
namespace mem=native_join::native;
inline constexpr float Lethal=1000000.f;
inline constexpr encounter_start_pin::Target Ragdoll{"npc-set-ragdoll-allowed",0x64a290,0xe3,0x22da69732e1f0f94ULL};
using Frame=std::array<std::uint8_t,0x50>;
inline void Fill(gc::WeaponAttack& attack,std::uintptr_t image,mem::Handle source,const hits::Blow& hit,
                 const Frame& targetFrame,const Frame& sourceFrame){
    // The retail projectile specialization follows the base constructor.
    attack.Put(0,image+gc::HitEvent);attack.Put(8,source.slot);attack.Put(0x10,source.generation);
    attack.Put(0x20,hit.weapon);attack.Put(0x40,Lethal);
    attack.Put(0x8e0,targetFrame);attack.Put(0x950,sourceFrame);
    attack.Put(0x9a0,1u);attack.Put(0x9a8,hit.weapon);
    if(hit.Complete()){
        attack.Put(0x44,1u);attack.Put(0x48,1u);attack.Put(0x50,hit.joint);
        attack.Put(0x110,hit.point);attack.Put(0x120,hit.ray);attack.Put(0x150,Lethal);
    }
    if(hit.cause==hits::BlowCause::Headshot)attack.Put(0x9b4,std::uint8_t{1});
}
inline bool Fire(gc::Dispatch dispatch,gc::WeaponAttack& attack,std::uintptr_t body,std::uint8_t& result){
    __try{result=dispatch(attack.data.data(),reinterpret_cast<void*>(body));return true;}
    __except(NR_FREEZE_FILTER(110,r15_context::NativeException(GetExceptionCode()))){return false;}
}
template<class Current,class Reserve,class Abandon,class Claim>
bool Apply(std::uintptr_t base,enemies::Game& game,const peer_death_damage::Target& t,const nr_enemy::Link& link,
           hits::Blow hit,Current current,peer_death_damage::Receipt& receipt,Reserve reserve,Abandon abandon,Claim claim,const lethal_contacts::Key& evidenceKey={},bool* returnedNative=nullptr){
    const auto slot=mem::Seat(1);const auto body=mem::Resolve(slot);
    const auto source=gc::Identify(body);
    const auto bound=[&]{
        std::uintptr_t healthTable{};
        return current()&&t.Same()&&peer_death_damage::Resolve(base,t.actor.id)==t.body&&
            mem::Read(t.component,healthTable)&&healthTable==base+gc::HealthVtable&&source.id&&source.id!=t.actor.id&&slot!=mem::Seat(0)&&
            t.actor.handle!=mem::Seat(0)&&t.actor.handle!=slot&&source.handle==slot&&
            source.Matches(body)&&mem::Seat(1)==slot&&animation::OwnedEncounterPartner(slot,body,link.run);
    };
    if(!gc::original||!bound())return false;
    const auto before=peer_death_damage::ReadHp(base,t.component);
    if(before<=0)return false;
    bool held=false,stock=false;
    if(!hit.weapon){
        std::uintptr_t inventory{};equipment::Reader reader;
        if(mem::Read(body+0x2f60,inventory)&&inventory){
            const auto item=equipment::Observe(reader,base,slot,body,inventory,false);
            if(item.valid&&!item.switching&&item.id){hit.weapon=item.id;held=true;}
        }
        if(!hit.weapon){hit.weapon=nr_runner::Sid("pistol-beretta");stock=true;}
    }
    Frame from{},to{};
    if(!hit.Valid()||!mem::Read(body+0x100,from)||!mem::Read(t.body+0x100,to))return false;
    gc::WeaponAttack attack{};
    if(!gc::ConstructWeapon(reinterpret_cast<gc::WeaponMeleeMethods::Init>(base+gc::AttackInitRva),attack,0))return false;
    struct Cleanup {
        std::uintptr_t base;gc::WeaponAttack& attack;
        ~Cleanup(){gc::DestroyWeapon(reinterpret_cast<gc::WeaponMeleeMethods::Destroy>(base+gc::AttackDestroyRva),attack);}
    } cleanup{base,attack};
    if(attack.Get<std::uintptr_t>(0)!=base+gc::AttackBaseTable||attack.Get<unsigned>(0x18)!=0)return false;
    Fill(attack,base,slot,hit,to,from);
    if(!bound()||!reserve())return false;
    if(!bound()){abandon();return false;}
    using Activity=process_activity::Event;
    const auto note=[&](Activity event,std::uint64_t op){
        return process_activity::Note(event,op,t.body,t.actor.handle.slot,t.actor.handle.generation,t.actor.id);
    };
    const auto ragdoll=note(Activity::RagdollEntered,0);
    const std::uint64_t args[]{t.actor.id,1,0};game.Call(Ragdoll,3,args);
    note(game.Faulted()?Activity::RagdollFault:Activity::RagdollReturned,ragdoll);
    if(game.Faulted()||!bound()||peer_death_damage::ReadHp(base,t.component)<=0||!claim()){abandon();return false;}
    const enemies::HealthScope mirror(t.actor.id);const gc::ScopedDebit signedHit(t.component);
    const auto cause=static_cast<unsigned>(hit.cause);
    ++lethal_contacts::causes[cause];
    if(!hit.Complete())++lethal_contacts::weaponOnly[cause];
    ++lethal_contacts::details[static_cast<unsigned>(hit.detail)];
    if(held)++lethal_contacts::heldWeapon;
    if(stock)++lethal_contacts::stockWeapon;
    std::uint8_t result{};
    if(!hit.Complete()&&hit.cause==hits::BlowCause::Headshot)++lethal_contacts::weaponOnlyHeadshotFlag;
    lethal_contacts::DispatchEvidence observed{evidenceKey,hit,reinterpret_cast<std::uintptr_t>(attack.data.data()),t.body,GetTickCount64()};
    auto* previous=lethal_contacts::dispatch.Set(&observed);
    const auto blow=note(Activity::BlowEntered,0);
    const bool returned=Fire(gc::original,attack,t.body,result);
    if(returnedNative)*returnedNative=returned;
    note(returned?Activity::BlowReturned:Activity::BlowFault,blow);
    lethal_contacts::dispatch.Set(previous);
    if(returned&&result)++lethal_contacts::accepted;
    if(returned)++lethal_contacts::returned;else ++lethal_contacts::faulted;
    receipt={Lethal,before,returned&&t.Same()?peer_death_damage::ReadAfter(base,t.component):std::nullopt};
    if(receipt.after&&*receipt.after<=0){++lethal_contacts::nativeZero;++lethal_contacts::nativeDeaths[cause];}
    observed.hpBefore=static_cast<float>(before);observed.hpAfter=static_cast<float>(receipt.after.value_or(-1));
    observed.returned=returned;observed.zero=receipt.after&&*receipt.after<=0;
    lethal_contacts::Record(observed);
    return true;
}
// Enter from the existing signed hit resolver, after its paired-action and HP gates.
inline bool HostShot(gc::NativeHost& host,const hits::Event& event,const hits::Observation& seen){
    const auto body=host.address;
    const auto target=peer_death_damage::Identify(body,event.target.hostId);
    const auto link=enemies::CurrentLink();
    const lethal_contacts::Key key{event.scope,event.target,seen.victim};
    const auto current=[&]{
        const auto row=enemies::book.TrialAt(seen.slot);
        return host.Current(event)&&row.key==host.row.key&&row.alive&&!row.killed&&!row.friendly&&
            row.paired&&row.peerId==event.target.guestId&&(!row.reportedShot||row.reportedShot==event.serial)&&
            row.key.book==seen.victim.book&&row.observedHostGeneration==seen.victim.generation&&
            target.actor==host.victim&&target.actor.handle.slot==seen.victim.entry&&
            target.actor.handle.generation==seen.victim.generation&&target.component==seen.victim.component&&
            target.Same()&&peer_death_damage::ReadHp(mem::game,target.component)==seen.health;
    };
    if(!target.body||!peer_death_damage::Supported(mem::game,target)||!current())return false;
    enemies::Game game{host.context};
    const auto reserve=[&]{
        return game.PeerDeathState(target.actor.id)==encounter_join::PeerDeath::Ready&&current();
    };
    const auto claim=[&]{return lethal_contacts::ClaimShot(seen.slot,key,event.serial,[&]{
        return enemies::book.ReserveHostHitDeath(host.row,event.target.guestId,GetTickCount64(),event.serial);
    });};
    peer_death_damage::Receipt receipt{};
    const auto source=mem::Seat(1);const auto shooter=mem::Resolve(source);
    const enemy_wound_surface::OwnerScope observed(shooter,body,event.blow.weapon,true);
    bool returned=false;
    if(!Apply(mem::game,game,target,link,event.blow,current,receipt,reserve,[]{},claim,key,&returned))return false;
    auto& applied=host.bulletApplication;
    applied.entered=applied.terminalDispatched=true;
    applied.returned=applied.terminalReturned=returned;
    applied.before=seen.health;
    if(receipt.after){applied.readHealth=true;applied.after=static_cast<float>(*receipt.after);}
    if(receipt.after&&*receipt.after==0){
        host.NoteLethal(event,true);
        gc::NoteBullet(host.row.key,event.target.guestId,event.serial,GetTickCount64(),encounter_join::BulletPhase::HostApplied);
    }
    host.issuedSource={source.slot,source.generation,gc::Identify(shooter).id};
    if(event.blow.cause==hits::BlowCause::Headshot)++lethal_contacts::terminalHeadshots;
    else ++lethal_contacts::terminalGuns;
    ++gc::hostBulletDispatches;++gc::dispatches;
    return true;
}
}
