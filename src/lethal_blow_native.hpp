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
           hits::Blow hit,Current current,peer_death_damage::Receipt& receipt,Reserve reserve,Abandon abandon,Claim claim,const lethal_contacts::Key& evidenceKey={},bool* returnedNative=nullptr,
           hits::ShotPrecondition* failure=nullptr,bool* writerZero=nullptr,bool prepareRagdoll=true,bool guestHuman=false){
    using P=hits::ShotPrecondition;
    const auto refuse=[&](P why){if(failure)*failure=why;return false;};
    const auto slot=mem::Seat(1);const auto body=mem::Resolve(slot);
    const auto source=gc::Identify(body);
    const auto bound=[&]{
        std::uintptr_t healthTable{};
        if(!current())return false;
        if(!t.Same())return refuse(P::TargetBinding);
        if(peer_death_damage::Resolve(base,t.actor.id)!=t.body)return refuse(P::TargetRegistry);
        if(!mem::Read(t.component,healthTable)||healthTable!=base+gc::HealthVtable)return refuse(P::HealthTable);
        if(!source.id)return refuse(P::SourceId);
        if(source.id==t.actor.id)return refuse(P::Self);
        if(slot==mem::Seat(0))return refuse(P::LocalSource);
        if(t.actor.handle==mem::Seat(0))return refuse(P::LocalVictim);
        if(t.actor.handle==slot)return refuse(P::PartnerVictim);
        if(source.handle!=slot)return refuse(P::SourceHandle);
        if(!source.Matches(body))return refuse(P::SourceBinding);
        if(mem::Seat(1)!=slot)return refuse(P::PartnerSeat);
        if(!animation::OwnedEncounterPartner(slot,body,link.run))return refuse(P::PartnerOwner);
        return true;
    };
    if(!gc::original)return refuse(P::Dispatcher);
    if(!bound())return false;
    const auto before=peer_death_damage::ReadHp(base,t.component);
    if(before<=0)return refuse(P::PositiveHp);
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
    if(!hit.Valid())return refuse(P::Contact);
    if(!mem::Read(body+0x100,from))return refuse(P::SourceFrame);
    if(!mem::Read(t.body+0x100,to))return refuse(P::TargetFrame);
    gc::WeaponAttack attack{};
    if(!gc::ConstructWeapon(reinterpret_cast<gc::WeaponMeleeMethods::Init>(base+gc::AttackInitRva),attack,0))return refuse(P::AttackInit);
    struct Cleanup {
        std::uintptr_t base;gc::WeaponAttack& attack;
        ~Cleanup(){gc::DestroyWeapon(reinterpret_cast<gc::WeaponMeleeMethods::Destroy>(base+gc::AttackDestroyRva),attack);}
    } cleanup{base,attack};
    if(attack.Get<std::uintptr_t>(0)!=base+gc::AttackBaseTable)return refuse(P::AttackType);
    if(attack.Get<unsigned>(0x18)!=0)return refuse(P::AttackFlags);
    Fill(attack,base,slot,hit,to,from);
    if(!bound()||!reserve())return false;
    if(!bound()){abandon();return false;}
    using Activity=process_activity::Event;
    const auto note=[&](Activity event,std::uint64_t op){
        return process_activity::Note(event,op,t.body,t.actor.handle.slot,t.actor.handle.generation,t.actor.id);
    };
    if(prepareRagdoll){
        const auto ragdoll=note(Activity::RagdollEntered,0);
        const std::uint64_t args[]{t.actor.id,1,0};game.Call(Ragdoll,3,args);
        note(game.Faulted()?Activity::RagdollFault:Activity::RagdollReturned,ragdoll);
        if(game.Faulted()){abandon();return refuse(P::Ragdoll);}
    }
    if(!bound()){abandon();return false;}
    if(peer_death_damage::ReadHp(base,t.component)<=0){abandon();return refuse(P::PositiveHp);}
    if(!claim()){abandon();return false;}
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
    observed.guestHuman=guestHuman;
    auto* previous=lethal_contacts::dispatch.Set(&observed);
    const auto blow=note(Activity::BlowEntered,0);
    const bool returned=Fire(gc::original,attack,t.body,result);
    if(guestHuman)observed.stockResult=result;
    if(returnedNative)*returnedNative=returned;
    if(writerZero)*writerZero=observed.writerZero;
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
// Compare the roster and native observation from this service pass in their original order.
template<class Target,class ReadHp>
hits::ShotPrecondition ShotBinding(const nr_enemy::View& row,const nr_enemy::Key& expected,const gc::Actor& victim,
                                   const Target& target,const hits::Event& event,const hits::Observation& seen,ReadHp hp){
    using P=hits::ShotPrecondition;
    if(row.key!=expected)return P::RosterKey;
    if(!row.alive)return P::RosterAlive;
    if(row.killed)return P::RosterKilled;
    if(row.friendly)return P::Friendly;
    if(!row.paired)return P::Paired;
    if(row.peerId!=event.target.guestId)return P::Peer;
    if(row.reportedShot&&row.reportedShot!=event.serial)return P::ReportedShot;
    if(row.key.book!=seen.victim.book)return P::Book;
    if(row.observedHostGeneration!=seen.victim.generation)return P::ObservedGeneration;
    if(target.actor!=victim)return P::Actor;
    if(!row.AdmitsBody(victim.id,victim.handle.slot,victim.handle.generation))return P::TargetBinding;
    if(target.actor.handle.slot!=seen.victim.entry)return P::Entry;
    if(target.actor.handle.generation!=seen.victim.generation)return P::Generation;
    if(target.component!=seen.victim.component)return P::Component;
    if(!target.Same())return P::TargetBinding;
    if(hp()!=seen.health)return P::HpChanged;
    return P::None;
}
// Only entry into Fire makes a shot ineligible for ordinary damage.
inline hits::ShotOutcome HostShot(gc::NativeHost& host,const hits::Event& event,const hits::Observation& seen,
                                  hits::ShotPrecondition& why){
    using P=hits::ShotPrecondition;
    using Outcome=hits::ShotOutcome;
    const auto body=host.address;
    const auto target=peer_death_damage::Identify(body,event.target.hostId);
    const auto link=enemies::CurrentLink();
    const lethal_contacts::Key key{event.scope,event.target,seen.victim};
    const auto current=[&]{
        why=host.CurrentFailure(event);
        if(why==P::None)why=ShotBinding(enemies::book.TrialAt(seen.slot),host.row.key,host.victim,target,event,seen,
            [&]{return peer_death_damage::ReadHp(mem::game,target.component);});
        return why==P::None;
    };
    if(!target.body){why=P::TargetBody;return Outcome::NotEntered;}
    if(!peer_death_damage::Supported(mem::game,target)){why=P::Unsupported;return Outcome::NotEntered;}
    if(!current())return Outcome::NotEntered;
    enemies::Game game{host.context};
    const auto reserve=[&]{
        if(game.PeerDeathState(target.actor.id)!=encounter_join::PeerDeath::Ready){why=P::PeerDeath;return false;}
        return current();
    };
    const auto claim=[&]{
        why=lethal_contacts::ClaimShot(seen.slot,key,event.serial,[&]{reserve();return why;},[&]{
            return enemies::book.ReserveHostHitDeath(host.row,event.target.guestId,GetTickCount64(),event.serial);
        });
        return why==P::None;
    };
    peer_death_damage::Receipt receipt{};
    const auto source=mem::Seat(1);const auto shooter=mem::Resolve(source);
    const enemy_wound_surface::OwnerScope observed(shooter,body,event.blow.weapon,true);
    bool returned=false,writerZero=false;
    if(!Apply(mem::game,game,target,link,event.blow,current,receipt,reserve,[]{},claim,key,&returned,&why,&writerZero))
        return Outcome::NotEntered;
    auto& applied=host.bulletApplication;
    applied.returned=applied.terminalReturned=returned;
    applied.before=seen.health;
    if(receipt.after){applied.readHealth=true;applied.after=static_cast<float>(*receipt.after);}
    if(receipt.after&&*receipt.after==0){
        if(writerZero)scoreboard::ledger.Enemy({event.scope.hostBoot,event.scope.guestBoot,event.scope.run,event.scope.encounter},
            {event.target.spawner,event.target.hostId,event.target.occurrence},scoreboard::Seat::Guest,false);
        host.NoteLethal(event,true);
        gc::NoteBullet(host.row.key,event.target.guestId,event.serial,GetTickCount64(),encounter_join::BulletPhase::HostApplied);
    }
    host.issuedSource={source.slot,source.generation,gc::Identify(shooter).id};
    if(event.blow.cause==hits::BlowCause::Headshot)++lethal_contacts::terminalHeadshots;
    else ++lethal_contacts::terminalGuns;
    ++gc::hostBulletDispatches;++gc::dispatches;
    return hits::FiredShot(returned,receipt.after);
}
}
