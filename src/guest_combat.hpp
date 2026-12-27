#pragma once
#include "fight_shove.hpp"
#include "wound_observation.hpp"
#include "shield_trace.hpp"
#include "enemies.hpp"
#include "guest_intake.hpp"
#include "tw_player_paired.hpp"
#include "melee_getter.hpp"
#include "engaged_interrupt.hpp"
#include "player_shot_wire.hpp"
#include "stock_feedback.hpp"
#include "melee_query.hpp"
#include "grab.hpp"
#include "host_hits.hpp"
#include "host_hit_writes.hpp"
#include "audio.hpp"
#include "host_audio.hpp"
#include "animation_native.hpp"
#include "equipment_native.hpp"
#include "bullet_geometry.hpp"
#include "player_throw_native.hpp"
#include "player_throw_impact.hpp"
#include "coop_revive_health.hpp"
#include "lib/method6/enemy/player_feedback_pins.hpp"

#include "relocated_lethal.hpp"
#include "lethal_contacts.hpp"
#include "hostage_release.hpp"
#include "encounter_scoreboard.hpp"
#include "dog_release.hpp"
#include "partner_fire.hpp"
#include "health_writes.hpp"

namespace standalone::guest_combat {
using Native=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint64_t,const std::uint64_t*,void*);
using Dispatch=std::uint8_t(__fastcall*)(void*,void*);
inline Dispatch original{};
// A replica's native finishing marker can advance animation. Guard its nested health write
// while the player's confirmed hit travels on the combat channel.
struct ReplicaMarker {
    inline static thread_local ReplicaMarker* active{};
    Actor target{};std::uintptr_t component{};
    static bool Owns(std::uintptr_t hp){
        if(!active||!hp||active->component!=hp||issuingComponent==hp||enemies::applyingHostHealth)return false;
        const auto body=native::Resolve(active->target.handle);std::uintptr_t current{};
        return active->target.Matches(body)&&native::Read(body+0x610,current)&&current==hp;
    }
    template<class Next> std::uint8_t Run(Next next,void* event,void* victim){
        auto* previous=active;active=this;
        __try{return next(event,victim);}
        __finally{active=previous;}
    }
};
using HealthDamage=void(__fastcall*)(void*,float,std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t);
using HealthPredict=std::uint8_t(__fastcall*)(void*,float,std::uint8_t,std::uint8_t,std::uint8_t);
using HealthSet=void(__fastcall*)(void*,int);
using Throw=std::uintptr_t(__fastcall*)(std::uint64_t,std::uintptr_t,const void*,const void*,const void*,std::uint64_t,
    std::uint64_t,bool,std::uint64_t,std::uint64_t,bool,bool,bool);
inline HealthDamage originalHealth{};
inline void (*observeReplicaLethalStep)(const Actor&,std::uintptr_t,bool){};
inline HealthPredict originalPredict{};
inline HealthSet originalSet{};
inline bool (*rescueOwnsSet)(std::uintptr_t,bool){};
// Return inside the already fingerprinted set-object-health function on both seats.
inline constexpr std::uintptr_t ObjectHealthReturn=0x426595;
static_assert(ObjectHealthReturn>=encounter_join_pin::SetHealth.rva&&
              ObjectHealthReturn-encounter_join_pin::SetHealth.rva<encounter_join_pin::SetHealth.length);
inline Throw originalThrow{};
inline hits::ReceiptTrace hitReceipts;
inline hits::Channel channel{hits::Origin::Guest,&hitReceipts};
namespace captive {inline bool Protected(const Copy&);}
inline dog_release::Queue<Actor> dogShots;
// Set by the rescue code, which can read both sides of a paired action.
inline dog_release::Reading (*readDogHold)(const Actor&){};
inline void NoteDogShot(const hits::Event& e,std::uint64_t id,const hits::Stamp& victim){
    if(!readDogHold||!dog::Recipe(e.target.spawner)||!clicker_reaction::Bullet(e.cause)||!id||!victim)return;
    const Actor actor{{victim.entry,victim.generation,0},id};
    dogShots.Note(enemies::scopeVersion.load(),GetTickCount64(),actor,readDogHold(actor));
}
inline ProtectedCopies copies{captive::Protected};
inline std::atomic<bool> activeGuest{},activeHost{},captureLethalContacts{},captureStockProjectile{},captureHostThrow{};
inline std::atomic<std::uint64_t> hostContacts{},hostContactMisses{},copyContactsBlocked{};
inline std::atomic<std::uint64_t> hostReplicaMeleeBlocked{},hostReplicaHealthOnlyBlocked{};
inline std::atomic<std::uint64_t> hostReplicaBulletBlocked{},hostBulletDispatches{};
inline std::atomic<unsigned long long> nativeFaults{},dispatches{},healthDrops{},noMeasuredDrop{};
inline hits::Scope Scope(const nr_enemy::Link& l){return {l.hostBoot,l.joinBoot,l.run,l.encounter};}
inline void Link(std::uint64_t now) {
    const auto l=enemies::CurrentLink();
    const bool fresh=l.Fresh(now);
    const bool lethal=r97_melee::playerDodges.SupportsLethalContact(enemies::scopeVersion.load());
    captureLethalContacts.store(fresh&&lethal,std::memory_order_relaxed);
    const auto version=enemies::scopeVersion.load();
    const bool signedStun=r97_melee::victimRoots.SupportsSignedStun(version);
    const bool thrown=r97_melee::victimRoots.SupportsThrownStun(version);
    const bool stockProjectile=r97_melee::victimRoots.SupportsStockProjectile(version);
    const bool hostThrow=r97_melee::victimRoots.SupportsHostThrownProjectile(version);
    captureHostThrow.store(fresh&&l.host&&hostThrow,std::memory_order_relaxed);
    captureStockProjectile.store(fresh&&!l.host&&stockProjectile,std::memory_order_relaxed);
    const bool leg=r97_melee::victimRoots.SupportsLeg(version);
    channel.Link(Scope(l),l.host,now,fresh,false,lethal,r97_melee::playerDodges.SupportsTerminalFinisher(enemies::scopeVersion.load()),signedStun,thrown,stockProjectile,r97_melee::victimRoots.SupportsKnee(version,!l.host),leg,version);
    const bool hostReactions=r97_melee::playerDodges.SupportsHostClickerReactions(version);
    host_wounds::channel.Link(Scope(l),l.host,now,fresh,hostReactions,lethal,false,signedStun,thrown,hostThrow,r97_melee::victimRoots.SupportsKnee(version,l.host),leg,version);
    const auto scope=!l.host&&l.enabled&&native_join::shared.actorAllowed?Scope(l):hits::Scope{};
    copies.Select(l.host&&l.enabled&&native_join::shared.actorAllowed?Scope(l):scope);activeGuest.store(static_cast<bool>(scope),std::memory_order_release);
    activeHost.store(l.host&&l.enabled&&static_cast<bool>(Scope(l))&&native_join::shared.actorAllowed,std::memory_order_release);
}
inline void Clear() {captureHostThrow=false;captureStockProjectile=false;captureLethalContacts=false;activeHost=false;activeGuest=false;copies.Select({});channel.Clear();host_wounds::channel.Clear();}
inline bool Amount(std::uintptr_t event,float& amount) {
    std::uintptr_t type{};
    return native::Read(event,type)&&(type==native::game+0x2b39e80||type==native::game+0x2c518d8)&&
        native::Read(event+0x40,amount)&&std::isfinite(amount)&&amount>0;
}
inline bool (*localEnemyBullet)(std::uintptr_t,std::uintptr_t,std::uintptr_t,std::uint64_t){};
inline bool RefusePatientContact(std::uintptr_t event,std::uintptr_t victim,std::uint64_t now){
    if(!coop_revive_health::PatientContactTarget(victim,now))return false;
    float amount{};
    native::Handle source{};
    if(!Amount(event,amount)||!native::Read(event+8,source)||!source.slot||!source.generation)return false;
    const auto body=native::Resolve(source);
    const auto attacker=Identify(body);
    nr_enemy::View enemy{};
    const auto room=enemies::CurrentLink();
    if(!attacker.id||attacker.handle!=source||!enemies::book.TryLocal(attacker.id,enemy)||
       !enemy.AdmitsBody(attacker.id,source.slot,source.generation)||!coop_revive_health::PatientHitSource(enemy,room,attacker.id)||!attacker.Matches(native::Resolve(source)))return false;
    ++coop_revive_health::nativePatientContacts;
    return true;
}
inline bool (*copiedRunnerContact)(const nr_enemy::View&,std::uintptr_t,std::uintptr_t,std::uint64_t,bool){};
inline bool NpcContact(std::uintptr_t event,std::uintptr_t victim,bool host,std::uint64_t now,std::uintptr_t caller) {
    if(!event||!victim||!enemies::worldActive.load()||!native_join::shared.actorAllowed)return false;
    const auto slot=native::Seat(host?1:0);
    if(!slot.slot||native::Resolve(slot)!=victim||victim==native::Player(host?0:1))return false;
    const auto l=enemies::CurrentLink();
    if(!l.enabled||!l.run||!l.encounter||l.host!=host)return false;
    native::Handle source{};
    if(!native::Read(event+8,source))return false;
    const auto attacker=native::Resolve(source);
    const auto identity=Identify(attacker);
    if(!identity.id||!identity.Matches(native::Resolve(source))||source.generation!=identity.handle.generation||attacker==victim)return false;
    std::uintptr_t type{};nr_impact::Contact contact{};
    const bool measuredBullet=native::Read(event,type)&&type==native::game+HitEvent&&
        nr_impact::ReadSingle(caller,event,[](auto at,auto& out){return native::Read(at,out);},contact);
    // A replicated stock projectile collides in this scene. Both the physical
    // hit and the bounded partner response continue through the ordinary game handler.
    if(caller==0x11a0af3&&type==native::game+HitEvent&&localEnemyBullet&&localEnemyBullet(attacker,event,caller,now))return false;
    if(!host&&enemies::IsReplayingPlayerHit(attacker,identity.id,source.generation,victim))return false;
    const auto version=enemies::scopeVersion.load();
    const auto view=enemies::FindActor(identity);
    const auto typed=type==native::game+HitEvent||type==native::game+HitEvent2;
    const auto boundDirect=[&]{
        if(view.key.id!=identity.id||(host&&!animation::OwnedEncounterPartner(slot,victim,l.run)))return false;
        const auto player=Identify(victim);
        if(!player.id||player.handle!=slot||!player.Matches(victim))return false;
        const r28_victim::Owner owner{version,player.id,victim,slot.generation};
        const r28_victim::Source ids=host?r28_victim::Source{view.key.id,view.peerId}:r28_victim::Source{view.peerId,view.key.id};
        const auto stage=(host?r28_victim::hostStages:r28_victim::guestStages).At(view.slot,owner,ids,attacker,source.generation,now);
        if(stage.cause==nr_enemy::HitCause::Grab||r28_grab::NativePhase(native::game,attacker,source.generation,victim,slot.generation,host?1:0)!=r28_grab::Phase::None)return false;
        const auto current=enemies::CurrentLink();
        return current.Same(l)&&current.host==host&&current.Fresh(now)&&slot==native::Seat(host?1:0)&&
               native::Resolve(source)==attacker&&native::Resolve(slot)==victim&&identity.Matches(attacker)&&player.Matches(victim);
    };
    const auto duplicate=[&]{
        std::uint32_t kind{};
        const bool melee=type==native::game+HitEvent2&&native::Read(event+0x18,kind)&&kind==1;
        return copiedRunnerContact&&copiedRunnerContact(view,attacker,victim,now,melee);
    };
    switch(enemies::RunnerPlayerContact(l,view,version,now,typed&&!measuredBullet,boundDirect,duplicate)){
        case enemies::RunnerContactRoute::Physical:++enemies::runnerPhysicalContacts;return false;
        case enemies::RunnerContactRoute::Partner:++enemies::runnerMirrorContacts;return false;
        case enemies::RunnerContactRoute::Copied:return true;
        case enemies::RunnerContactRoute::Legacy:break;
    }
    if(!host){
        if(!enemies::ControlledSource(attacker,identity.id,source.generation))return false;
        if(!measuredBullet&&(type==native::game+HitEvent||type==native::game+HitEvent2)&&
           r28_grab::OwnsNativeDamage(native::game,attacker,source.generation,victim,slot.generation))return false;
        ++copyContactsBlocked;return true;
    }
    if(!animation::OwnedEncounterPartner(slot,victim,l.run))return false;
    if(!view.key||!view.alive||view.friendly||view.key.run!=l.run||view.key.encounter!=l.encounter)return false;
    const auto player=Identify(victim);
    float amount{};
    if(l.Fresh(now)&&view.paired&&player.handle==slot&&player.Matches(victim)&&Amount(event,amount)&&amount<=1000){
        std::uint32_t attackKind{};
        const bool stockMelee=type==native::game+HitEvent2&&native::Read(event+0x18,attackKind)&&attackKind==1;
        if(!measuredBullet&&copiedRunnerContact&&copiedRunnerContact(view,attacker,victim,now,stockMelee))
            return true;
        const auto grab=measuredBullet?r28_grab::Phase::None:r28_grab::NativePhase(native::game,attacker,source.generation,victim,slot.generation,1);
        const auto attack=enemies::HostContactAttack(view,attacker,source.generation,
            {enemies::scopeVersion.load(),player.id,victim,slot.generation},now,measuredBullet,stockMelee,grab);
        if(enemies::HostHit(view.key,attacker,source.generation,amount,attack,now,measuredBullet)){++hostContacts;return true;}
    }
    ++hostContactMisses;
    return true;
}
inline hits::Scope ContactScope(std::uintptr_t event,std::uintptr_t victim,std::uint64_t now) {
    const auto l=enemies::CurrentLink();
    const auto scope=Scope(l);
    if(l.host||!l.enabled||!scope||!native_join::shared.actorAllowed||!enemies::worldActive||!event||!victim)return {};
    const auto actor=Identify(victim);if(!actor.id)return {};
    if(enemies::applyingHostHealth==actor.id)return {};
    const auto row=enemies::FindActor(actor);
    if(row.key){
        copies.Observe(scope,row);
        if(l.Fresh(now)&&row.paired&&row.alive&&!row.friendly){
            const auto known=copies.At(scope,row);
            if(!known.id)copies.Remember(scope,row,actor);
            else if(known==actor)copies.RefreshComponent(scope,row,actor);
        }
    }else if(l.Fresh(now))return {};
    return scope;
}
inline Fight LocalMeleeView(std::uint64_t now){
    const auto l=enemies::CurrentLink();
    if(l.host||!l.Fresh(now)||!native_join::shared.actorAllowed||!enemies::worldActive)return {};
    const auto fight=copies.CurrentFight(Scope(l),native::Seat(0),now,true);
    if(!fight)return {};
    const auto row=enemies::FindActor(fight.victim);
    return row.key==fight.key&&row.paired&&row.alive&&row.peerAlive&&!row.friendly&&row.peerId==fight.hostId?fight:Fight{};
}
inline Fight LocalAction(std::uint64_t now){const auto fight=LocalMeleeView(now);return fight.offensive?fight:Fight{};}
inline bool LocalFight(const nr_enemy::Key& key,std::uintptr_t victim,std::uint32_t generation,std::uint64_t now){
    const auto fight=LocalAction(now);
    return fight&&fight.key==key&&fight.victim.handle.generation==generation&&fight.victim.Matches(victim);
}
inline bool BulletContact(std::uintptr_t image,std::uintptr_t caller,std::uintptr_t event,nr_impact::Contact& contact){
    std::uintptr_t type{};
    return caller==retail::singleBulletDispatchCall+5&&native::Read(event,type)&&type==image+HitEvent&&
        nr_impact::ReadSingle(caller,event,[](auto at,auto& value){return native::Read(at,value);},contact);
}
inline hits::BulletImpact WorldBullet(std::uintptr_t event,bool response){
    if(response)return ReadNpcBullet(event,captureStockProjectile.load(std::memory_order_relaxed)).impact;
    std::uint32_t type{};float raw{};
    hits::BulletImpact shot;auto& info=shot.world.emplace();
    std::array<float,4> ray{};
    if(!native::Read(event+0x18,type)||type||!native::Read(event+0x20,shot.weapon)||!shot.weapon||
       !native::Read(event+0x40,raw)||!std::isfinite(raw)||raw<=0.f||raw>hits::MaxAmount||
       !native::Read(event+0x110,info.point)||!native::Read(event+0x120,ray))return {};
    std::copy_n(ray.begin(),3,shot.direction.begin());info.directionW=ray[3];
    return shot?shot:hits::BulletImpact{};
}
inline hits::BulletImpact GuestWorldBullet(std::uintptr_t image,std::uintptr_t caller,std::uintptr_t event){
    nr_impact::Contact contact{};
    return BulletContact(image,caller,event,contact)?WorldBullet(event,false):hits::BulletImpact{};
}
#include "host_bullet_response.inl"
inline bool BulletRoot(std::uintptr_t actor,nr_impact::Root& root){
    native_join::Body body{};
    if(!animation::ReadWorldBody(actor,body)||!native_join::ValidBody(body))return false;
    std::copy_n(body.v.begin(),4,root.position.begin());std::copy_n(body.v.begin()+4,4,root.rotation.begin());
    return nr_impact::ValidRoot(root);
}
template<class RootReader> hits::BulletImpact GuestBullet(std::uintptr_t image,std::uintptr_t caller,std::uintptr_t event,
                                                          std::uintptr_t target,RootReader&& readRoot){
    nr_impact::Contact world{};nr_impact::Root root{};std::uint64_t weapon{};
    if(!BulletContact(image,caller,event,world)||!native::Read(event+0x20,weapon)||!weapon||!readRoot(target,root))return {};
    return hits::CaptureBullet(weapon,root,world);
}
inline void NoteBullet(const nr_enemy::Key& key,std::uint64_t peer,std::uint64_t serial,std::uint64_t now,encounter_join::BulletPhase phase){
    enemies::book.NoteBullet(key,peer,serial,now,phase);
}
inline bool HostReplicaContact(std::uintptr_t event,std::uintptr_t victim,std::uint64_t now,std::uintptr_t caller,hits::Cause& cause,bool weaponResponse=false){
    if(!event||!victim||!enemies::worldActive||!native_join::shared.actorAllowed)return false;
    std::uintptr_t type{};
    native::Handle source{};
    std::uint32_t attack{};
    float amount{};
    if(!native::Read(event,type)||!native::Read(event+0x18,attack)||
       !native::Read(event+0x40,amount)||!native::Read(event+8,source))return false;
    nr_impact::Contact world{};
    const auto measured=NativeCause(native::game,event,weaponResponse);
    if(!weaponResponse&&type==native::game+HitEvent2&&attack==1&&hits::HealthOnlyMeleeAmount(amount))cause=hits::Cause::HealthOnly;
    else if(!weaponResponse&&NativeFinisherMarker(measured,amount))cause=hits::Cause::Finisher;
    else if(hits::Measured(measured))cause=measured==hits::Cause::MeasuredBullet?hits::Cause::Bullet:hits::Cause::StockMelee;
    else if(weaponResponse){
        if(!std::isfinite(amount)||amount<=0.f||amount>hits::MaxAmount)return false;
        if(attack==1)cause=hits::Cause::StockMelee;
        else if(!attack&&WorldBullet(event,true))cause=hits::Cause::Bullet;
        else return false;
    }
    else if(r15_host_audio::MeleeType(type,native::game,attack,amount))cause=hits::Cause::StockMelee;
    else if(amount>0.f&&amount<=hits::MaxAmount&&BulletContact(native::game,caller,event,world))cause=hits::Cause::Bullet;
    else return false;
    source.reserved=0;
    if(!source.slot||source!=native::Seat(1))return false;
    const auto version=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();
    const auto attacker=native::Resolve(source);
    if(!link.host||!link.Fresh(now)||!attacker||attacker==victim)return false;
    const auto target=Identify(victim);
    std::uintptr_t component{};
    if(!target.id||enemies::applyingHostHealth==target.id||!native::Read(victim+0x610,component)||
       !component||issuingComponent==component)return false;
    // Only the paired guest owns this melee contact. Its confirmed damage can use
    // this same replica as the attacker while ScopedDebit owns this exact component.
    const auto key=enemies::SourceKey(true,victim,target.id,target.handle.generation,now);
    if(!key||key.run!=link.run||key.encounter!=link.encounter)return false;
    const auto row=enemies::book.TrialView(key.spawner,key.occurrence);
    return row.key==key&&row.AdmitsBody(target.id,target.handle.slot,target.handle.generation)&&row.paired&&row.peerId&&row.alive&&
        (row.peerAlive||((weaponResponse||cause!=hits::Cause::StockMelee)&&(row.peerKilled||row.guestDeathReported)))&&!row.friendly&&
        target.Matches(victim)&&animation::OwnedEncounterPartner(source,attacker,link.run)&&
        enemies::scopeVersion.load()==version&&enemies::worldActive;
}
using DodgeContact=bool(*)(std::uintptr_t,std::uintptr_t,std::uint64_t);
inline DodgeContact replicaDodgeContact{};
inline DodgeContact replicaFreeContact{};
#include "lethal_contact_native.inl"
#include "paired_melee_hit.inl"
#include "finished_target.hpp"
#include "hostage_contact.inl"
#include "player_throw_damage.inl"
#include "weapon_melee_native.inl"
inline std::uint8_t PresentReplicaFinisher(void* event,void* victim,DWORD error){
    const auto body=reinterpret_cast<std::uintptr_t>(victim);
    ReplicaMarker marker{Identify(body),0};
    const bool bound=marker.target.id&&native::Read(body+0x610,marker.component)&&marker.component&&marker.target.Matches(body);
    SetLastError(error);
    if(bound&&finisher_presentation::ownsDeath&&observeReplicaLethalStep){
        float requested{},hp{};std::uintptr_t readComponent{};
        const auto link=enemies::CurrentLink();
        if(link.Fresh(GetTickCount64())&&native::Read(reinterpret_cast<std::uintptr_t>(event)+0x40,requested)&&
           ReadHealth(native::game,marker.target,body,marker.component,readComponent,hp)&&hp>0&&requested>=hp)
            observeReplicaLethalStep(marker.target,marker.component,false);
        SetLastError(error);
    }
    return bound?marker.Run(original,event,victim):0;
}
inline std::uint8_t DispatchClassified(void* event,void* victim,std::uintptr_t caller) {
    const bool host=activeHost.load(std::memory_order_acquire);
    const bool guest=activeGuest.load(std::memory_order_acquire);
    if(host||guest||HostBulletResponse::active){
        const auto error=GetLastError();
        const auto e=reinterpret_cast<std::uintptr_t>(event),v=reinterpret_cast<std::uintptr_t>(victim),now=GetTickCount64();
        if(RefusePatientContact(e,v,now)){SetLastError(error);return coop_revive_health::PatientDispatchResult(caller);}
        if(HostBulletResponse::active&&!HostBulletResponse::active->Prepare(e,v,caller,now)){
            SetLastError(error);return 0;
        }
        if(replicaFreeContact&&replicaFreeContact(e,v,now)){SetLastError(error);return 0;}
        if(replicaDodgeContact&&replicaDodgeContact(e,v,now)){
            float amount{};
            if(native::Read(e+0x40,amount)&&NativeFinisherMarker(NativeCause(native::game,e,false),amount))
                return PresentReplicaFinisher(event,victim,error);
            SetLastError(error);return 0;
        }
        if(NpcContact(e,v,host,now,caller)){SetLastError(error);return 0;}
        std::uint8_t burn{};if(PlayerThrowDamage(event,victim,host,now,error,burn))return burn;
        if(host){
            hits::Cause cause{};
            if(HostReplicaContact(e,v,now,caller,cause)){
                if(cause==hits::Cause::Finisher)return PresentReplicaFinisher(event,victim,error);
                if(cause==hits::Cause::Bullet)++hostReplicaBulletBlocked;
                else if(cause==hits::Cause::HealthOnly)++hostReplicaHealthOnlyBlocked;
                else ++hostReplicaMeleeBlocked;
                SetLastError(error);return 0;
            }
            SetLastError(error);
            return r15_host_audio::Dispatch(event,victim,now,[](void* value,void* target){
                return effectiveContact.Get()?WithEffective(nullptr,original,value,target):original(value,target);
            });
        }
        if(guest){
            const auto scope=ContactScope(e,v,now);
            const auto seat=native::Seat(0);SetLastError(error);
            if(scope){
                const auto practiceVictim=practice::ActiveRoom()&&practice::RunnerId()&&Identify(v).id==practice::RunnerId();
                const auto bullet=GuestWorldBullet(native::game,caller,e);
                const auto link=enemies::CurrentLink();
                const bool signedGuest=!link.host&&link.Fresh(now)&&Scope(link)==scope;
                float raw{};
                const bool knifePeer=signedGuest&&!practice::ActiveRoom()&&native::Read(e+0x40,raw)&&
                    raw==hits::SwitchbladeFinishAmount&&r97_melee::playerDodges.SupportsKnifeFinishHealth(enemies::scopeVersion.load());
                SetLastError(error);
                return RunContact(copies,channel,scope,seat,native::game,e,v,now,original,practiceVictim,bullet,NoteBullet,
                                  signedGuest,knifePeer);
            }
        }
        SetLastError(error);
    }
    return effectiveContact.Get()?WithEffective(nullptr,original,event,victim):original(event,victim);
}
#include "thrown_wound.inl"
inline std::uint8_t DispatchFrom(void* event,void* victim,std::uintptr_t caller){
    const auto saved=GetLastError();
    if(MissedSwing(event,victim,false)||captive::Event(reinterpret_cast<std::uintptr_t>(event),reinterpret_cast<std::uintptr_t>(victim),false))return 0;
    limb_record::Capture capture{};
    auto shot=TraceGunshot(capture,reinterpret_cast<std::uintptr_t>(event),reinterpret_cast<std::uintptr_t>(victim),false,caller);
    capture.Cover();
    auto* previousShot=gunshot_trace::active.Set(shot.token?&shot:nullptr);
    auto* previous=ReplicaMarker::active;ReplicaMarker::active=nullptr;
    SetLastError(saved);
    auto thrown=ObserveThrownContact(reinterpret_cast<std::uintptr_t>(event),reinterpret_cast<std::uintptr_t>(victim));
    auto* previousThrown=clicker_reaction::thrownContact.Set(thrown.sample.body?&thrown.sample:nullptr);
    SetLastError(saved);
    auto frame=ReadBlow(event,victim);
    frame.incomingEvent=reinterpret_cast<std::uintptr_t>(event);
    frame.incomingTarget=reinterpret_cast<std::uintptr_t>(victim);
    if(paired_down::enabled){
        if(paired_down::capture)paired_down::capture(frame.incomingEvent,frame.incomingTarget,frame.witness);
        SetLastError(saved);
    }
    auto* previousBlow=physicalBlow.Set(&frame);frame.parent=previousBlow;
    __try{
        const auto result=DispatchClassified(event,victim,caller);const auto error=GetLastError();
        FinishThrownContact(thrown);FinishPhysical(frame);SetLastError(error);return result;
    }
    __finally{const auto err=GetLastError();if(shot.token&&(!previousShot||previousShot->token!=shot.token)){
        hit_visuals::owner.End(shot.token,GetTickCount64());
    }
    capture.End();
    SetLastError(err);physicalBlow.Set(previousBlow);clicker_reaction::thrownContact.Set(previousThrown);ReplicaMarker::active=previous;gunshot_trace::active.Set(previousShot);}
}
inline std::uint8_t DispatchHookImplementation(void* event,void* victim, void* callerAddress){
    return DispatchFrom(event,victim,reinterpret_cast<std::uintptr_t>(callerAddress)-native::game);
}
inline std::uint8_t __fastcall DispatchHook(void* event,void* victim){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::Damage,mt::Word(victim),mt::Word(event),0,0,_ReturnAddress(),-1);
    const auto result=DispatchHookImplementation(event,victim,_ReturnAddress());
    return edge.Result(result);
}
inline hits::Scope EffectiveScope(){
    auto* currentEffective=effectiveContact.Get();
    if(!currentEffective||!activeGuest.load(std::memory_order_acquire)||!native_join::shared.actorAllowed||!enemies::worldActive)return {};
    const auto l=enemies::CurrentLink();if(!l.enabled||l.host)return {};
    const auto row=enemies::FindActor(currentEffective->copy.actor);
    return currentEffective->ObserveRoster(Scope(l),row,l.Fresh(GetTickCount64()));
}
inline std::atomic<std::uint64_t> unownedTerminalSetsHeld{},unownedTerminalDebitsHeld{};
inline bool HoldUnownedTerminal(std::uintptr_t component,float amount,bool absolute){
    if(!component||!activeGuest.load(std::memory_order_acquire)||native_join::practiceProfile||
       !native_join::shared.actorAllowed||!enemies::worldActive||(!absolute&&(!std::isfinite(amount)||amount<=0))||
       (absolute&&amount!=0)||NativeWeaponFrame::Owns(component))return false;
    int integerHp{};
    if(!native::Read(component+0x40,integerHp)||integerHp<0||(!absolute&&amount<float(integerHp)))return false;
    const auto now=GetTickCount64();const auto link=enemies::CurrentLink();
    if(link.host||!link.Fresh(now))return false;
    const auto scope=Scope(link);
    if(auto* currentEffective=effectiveContact.Get();currentEffective&&currentEffective->reportable&&
       currentEffective->Owns(scope,native::Seat(0),component,now,enemies::applyingHostHealth))return false;
    const auto copy=copies.ForComponent(scope,component);
    if(!copy.eligible||!copy.hostId||copy.actor.id==enemies::applyingHostHealth)return false;
    const auto actor=native::Resolve(copy.actor.handle);std::uintptr_t storage{};float hp{};
    if(!actor||actor==native::Player(0)||actor==native::Player(1)||enemy_animation::Family(actor)!=1||
       !ReadHealth(native::game,copy.actor,actor,component,storage,hp)||hp<=0||(!absolute&&amount<hp))return false;
    return enemies::book.HostReportsLivingCopy(copy.key,scope.hostBoot,scope.guestBoot,copy.hostId,now)&&copy.actor.Matches(actor);
}
// Observe only the matching component inside the guest's human death dispatch.
// These observations never decide whether a write goes through.
inline void HumanBlock(std::uintptr_t body,const char* why){
    if(auto* hit=lethal_contacts::HumanWrite(body))hit->Block(why);
}
inline void HumanDebitPassed(std::uintptr_t body,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d){
    auto* hit=lethal_contacts::HumanWrite(body);
    if(!hit||++hit->passedDebits!=1)return;
    const auto saved=GetLastError();
    coop_revive_health::DamageProtection p{};
    hit->protection=!coop_revive_health::Protection(body,a,b,c,d,p)?"unavailable":
        p.IgnoresDamage()?(p.mode==4&&p.modeApplies?"ignore damage mode":"hit grace"):
        p.HoldsFloor()?"health floor":p.stockLastChance?"last chance available":"none observed";
    SetLastError(saved);
}
#include "native_zero_writer.inl"
inline void HealthHookImplementation(void* component,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d, void* callerAddress,NativeZeroWriter* writer=nullptr){
    const auto body=reinterpret_cast<std::uintptr_t>(component);
    if(amount>0&&captive::Debit(body))return HumanBlock(body,"captive debit");
    if(activeGuest&&amount>0&&paired_hit::Enabled()){
        const auto saved=GetLastError();
        auto write=paired_hit::Contact(body,"guest struggle clamp");
        if(write.body&&paired_hit::Protected(write.body,write.cause))amount=write.Limit(amount);
        SetLastError(saved);if(!amount)return HumanBlock(body,"guest struggle clamp");
    }
    if(amount>0.f&&ReplicaMarker::Owns(body)){
        HumanBlock(body,"replica debit");
        if(finisher_presentation::ownsDeath&&observeReplicaLethalStep&&
           r15_host_audio::Finishing(reinterpret_cast<std::uintptr_t>(callerAddress)-native::game,a,b,c,d)){
            const auto saved=GetLastError();
            float hp{};std::uintptr_t componentRead{};
            const auto victim=ReplicaMarker::active->target;
            if(ReadHealth(native::game,victim,native::Resolve(victim.handle),body,componentRead,hp)&&
               hp>0&&std::isfinite(amount)&&amount>=hp)observeReplicaLethalStep(victim,body,true);
            SetLastError(saved);
        }
        return;
    }
    if(ReactionDebit::active){
        const auto saved=GetLastError();
        const bool blockedDebit=ReactionDebit::Block(body,reinterpret_cast<std::uintptr_t>(callerAddress)-native::game,amount);
        SetLastError(saved);if(blockedDebit)return HumanBlock(body,"reaction debit");
    }
    auto* currentEffective=effectiveContact.Get();
    practice::ClampLog practiceClamp;
    if(practice::ActiveRoom()&&amount>0){
        const auto error=GetLastError();
        amount=practice::Damage(body,amount,&practiceClamp);
        if(amount==0&&practiceClamp.target.token&&currentEffective&&
           currentEffective->Owns(EffectiveScope(),native::Seat(0),body,GetTickCount64(),enemies::applyingHostHealth))
            currentEffective->attempted=true;
        SetLastError(error);if(amount==0)return HumanBlock(body,"practice debit");
    }
    if(activeHost.load(std::memory_order_acquire)&&std::isfinite(amount)&&amount>0)ObserveHostDebit(body);
    if(activeGuest.load(std::memory_order_acquire)&&!a&&!b&&c==1&&!d){
        const auto caller=reinterpret_cast<std::uintptr_t>(callerAddress)-native::game;
        if(caller==FinisherReturn&&native_join::shared.actorAllowed&&enemies::worldActive&&
           !NativeWeaponFrame::Owns(body)&&!(currentEffective&&currentEffective->component==body&&
              (currentEffective->healthOnlyAmount||currentEffective->bulletSerial||currentEffective->Measuring()||currentEffective->nativeWeaponMelee))){
            const auto error=GetLastError();const auto now=GetTickCount64();
            Actor finishingActor{};
            const auto l=enemies::CurrentLink();bool stop=false;std::uint64_t nativeVictim{};
            if(!l.host&&l.enabled){
                const auto scope=Scope(l);
                const auto copy=copies.ForComponent(scope,body);
                if(copy.key){
                    const auto row=enemies::FindActor(copy.actor);
                    if(row.key)copies.Observe(scope,row);
                    if(row.key==copy.key||!row.key){
                        finishingActor=copy.actor;
                        bool report=l.Fresh(now)&&row.key==copy.key&&row.paired&&row.peerAlive&&row.alive&&!row.friendly&&row.peerId==copy.hostId;
                        if(currentEffective&&currentEffective->copy.actor==copy.actor&&currentEffective->component==body){
                            currentEffective->ObserveRoster(scope,row,l.Fresh(now));report=report&&currentEffective->reportable;
                        }
                        if(practiceClamp.target.token&&practiceClamp.target.component==body)
                            stop=CapturePracticeFinisher(copies,channel,scope,native::Seat(0),native::game,body,practiceClamp.requested,
                                    amount,caller,FinisherMode,now,enemies::applyingHostHealth,report);
                        else stop=CaptureFinisher(copies,channel,scope,native::Seat(0),native::game,body,amount,caller,
                                             FinisherMode,now,enemies::applyingHostHealth,report,&nativeVictim);
                    }
                }
            }
            SetLastError(error);
            if(nativeVictim){
                const paired_hit::GuestStrike strike(component,finishingActor);
                const enemies::HealthScope scope(nativeVictim);
                ++localFinishingDebits;
                HumanDebitPassed(body,a,b,c,d);
                if(writer)writer->Admit(component);
                originalHealth(component,amount,a,b,c,d);
                return;
            }
            if(stop)return HumanBlock(body,"finisher capture");
        }
    }
    if(currentEffective){
        const auto error=GetLastError();
        const bool stop=CaptureDebit(EffectiveScope(),native::Seat(0),body,amount,GetTickCount64(),enemies::applyingHostHealth);
        SetLastError(error);if(stop)return HumanBlock(body,"debit capture");
    }
    if(activeHost.load(std::memory_order_acquire)){
        const auto caller=reinterpret_cast<std::uintptr_t>(callerAddress)-native::game;
        r15_host_audio::Health(body,caller,a,b,c,d,amount,[&]{
            const auto saved=GetLastError();
            auto write=paired_hit::Contact(body,"paired melee clamp");
            if(paired_hit::Enabled()&&!write.body&&!physicalBlow.Get()&&!issuingComponent&&caller==FinisherReturn&&!a&&!b&&c==1&&!d)
                write=paired_hit::HostFinish(body);
            const auto safe=write.Limit(amount);
            SetLastError(saved);if(!safe&&amount>0)return;
            originalHealth(component,safe,a,b,c,d);
            write.Result(safe);
        });
        return;
    }
    const auto priorError=GetLastError();
    const bool held=HoldUnownedTerminal(body,amount,false);
    SetLastError(priorError);
    if(held){++unownedTerminalDebitsHeld;return HumanBlock(body,"unowned terminal debit");}
    firearm_health::Foreign(body,currentEffective?&currentEffective->firearmHealth:nullptr);
    HumanDebitPassed(body,a,b,c,d);
    if(writer)writer->Admit(component);
    originalHealth(component,amount,a,b,c,d);
    if(currentEffective){const auto saved=GetLastError();currentEffective->firearmHealth.EndWrite(body);SetLastError(saved);}
}
inline void __fastcall HealthHook(void* component,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::Health,mt::Word(component),mt::Bits(amount),mt::Pack(a,b),mt::Pack(c,d),_ReturnAddress(),-1);
    auto* caller=_ReturnAddress();
    const paired_hit::GuestStrike strike(component);
    NativeZeroWriter writer(component,caller,"health debit",amount);
    if(auto* hit=physicalBlow.Get())hit->observation.HealthRequest(reinterpret_cast<std::uintptr_t>(component),amount);
    const coop_revive_health::PartnerWrite write(reinterpret_cast<std::uintptr_t>(component),amount,
        partner_health::Operation::Debit,0,0,reinterpret_cast<std::uintptr_t>(caller),c,coop_revive_health::ModeAtHit,d,b);
    auto* observed=lethal_contacts::HumanWrite(reinterpret_cast<std::uintptr_t>(component));
    if(observed){
        ++observed->debitCalls;
        if(std::isfinite(amount)&&amount>observed->maxDebit)observed->maxDebit=amount;
    }
    bool forwarded=false;
    coop_revive_health::Debit(component,amount,a,b,c,d,originalPredict,[&]{
        forwarded=true;HealthHookImplementation(component,amount,a,b,c,d,caller,&writer);
    },reinterpret_cast<std::uintptr_t>(caller));
    if(observed&&!forwarded)observed->Block("revive debit");
}
inline std::uint8_t PredictHookImplementation(void* component,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c){
    const auto body=reinterpret_cast<std::uintptr_t>(component);
    if(amount>0&&captive::Debit(body)){HumanBlock(body,"captive prediction");return 0;}
    if(ReplicaMarker::Owns(body)){HumanBlock(body,"replica prediction");return 0;}
    if((activeHost||activeGuest)&&amount>0.f&&physicalBlow.Get()){
        const auto saved=GetLastError();
        auto write=paired_hit::Contact(reinterpret_cast<std::uintptr_t>(component),"paired melee prediction");
        const auto safe=write.Limit(amount);
        SetLastError(saved);if(safe<amount)return 0;
    }
    if(component&&practice::ActiveRoom()&&amount>0){const auto previous=GetLastError();const bool runner=practice::RunnerComponent(reinterpret_cast<std::uintptr_t>(component));
        SetLastError(previous);if(runner)return 0;}
    if(effectiveContact.Get()){
        const auto error=GetLastError();
        const bool stop=CapturePrediction(EffectiveScope(),native::Seat(0),reinterpret_cast<std::uintptr_t>(component),amount,
                                          GetTickCount64(),enemies::applyingHostHealth);
        SetLastError(error);if(stop){HumanBlock(body,"prediction capture");return 0;}
    }
    return originalPredict(component,amount,a,b,c);
}
inline std::uint8_t __fastcall PredictHook(void* component,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::Predict,mt::Word(component),mt::Bits(amount),mt::Pack(a,b),c,_ReturnAddress(),-1);
    auto result=PredictHookImplementation(component,amount,a,b,c);
    if(auto* hit=lethal_contacts::HumanWrite(reinterpret_cast<std::uintptr_t>(component))){
        ++hit->predictions;
        if(!result)++hit->negativePredictions;
    }
    if(result){const auto saved=GetLastError();if(coop_revive_health::HoldPrediction(component,GetTickCount64())){
        result=0;HumanBlock(reinterpret_cast<std::uintptr_t>(component),"revive prediction");
    }SetLastError(saved);}
    return edge.Result(result);
}
inline void SetHookImplementation(void* component,int amount,NativeZeroWriter* writer=nullptr,std::uintptr_t caller=0){
    const auto body=reinterpret_cast<std::uintptr_t>(component);
    if(amount==1&&caller==native::game+ObjectHealthReturn&&rescueOwnsSet){
        melee_trace::ErrorState preserve;
        const bool host=activeHost.load();
        if(host!=activeGuest.load()&&enemies::worldActive&&!native_join::practiceProfile&&
           !enemies::applyingHostHealth&&!issuingComponent&&!physicalBlow.Get()&&!effectiveContact.Get()&&
           !lethal_contacts::dispatch.Get()&&!reactionSource.Get()&&rescueOwnsSet(body,host))return;
    }
    if(!amount&&captive::Debit(body))return HumanBlock(body,"captive set");
    if(!amount&&paired_hit::Enabled()&&!enemies::applyingHostHealth&&physicalBlow.Get()){
        melee_trace::ErrorState preserve;
        const auto contact=paired_hit::Contact(body,"paired grab setter");
        if(contact.body&&paired_hit::Protected(contact.body,contact.cause))
            return HumanBlock(body,"protected grab zero");
    }
    if(ReplicaMarker::Owns(body))return HumanBlock(body,"replica set");
    if(ReactionDebit::BlockSet(body,amount))return HumanBlock(body,"reaction set");
    practice::ClampLog practiceClamp;
    if(practice::ActiveRoom()){const auto previous=GetLastError();amount=practice::Health(body,amount,&practiceClamp);SetLastError(previous);}
    if(activeHost.load(std::memory_order_acquire))ObserveHostDebit(body);
    if(effectiveContact.Get()){
        const auto error=GetLastError();
        const bool stop=CaptureSet(EffectiveScope(),native::Seat(0),body,amount,GetTickCount64(),enemies::applyingHostHealth);
        SetLastError(error);if(stop)return HumanBlock(body,"set capture");
    }
    if(activeHost.load(std::memory_order_acquire)){
        const auto error=GetLastError();r15_host_audio::Note(body);SetLastError(error);
    }
    if(!amount){
        const auto priorError=GetLastError();
        const bool held=HoldUnownedTerminal(body,0,true);
        SetLastError(priorError);
        if(held){++unownedTerminalSetsHeld;return HumanBlock(body,"unowned terminal set");}
    }
    auto* measured=effectiveContact.Get();
    firearm_health::Foreign(body,measured?&measured->firearmHealth:nullptr);
    if(auto* hit=lethal_contacts::HumanWrite(body))++hit->passedSets;
    if(writer)writer->Admit(component);
    originalSet(component,amount);
    if(measured){const auto saved=GetLastError();measured->firearmHealth.EndWrite(body);SetLastError(saved);}
}
// Keep the request even when the existing policy holds or rewrites the debit.
struct ZeroObservation {
    std::uintptr_t pool{};const void* caller{};std::uint64_t request{};
    paired_kill::Role before{};unsigned seat{};
    ZeroObservation(void* component,int amount,const void* from):pool(reinterpret_cast<std::uintptr_t>(component)),caller(from){
        if(amount||!pool||!paired_kill::readZero)return;
        const auto error=GetLastError();
        int hp{};
        const bool bound=paired_kill::readZero(pool,before,seat,hp);
        request=paired_kill::Request(paired_kill::Kind::Zero,bound?paired_kill::Match::Pool:paired_kill::Match::None,
            pool,bound?static_cast<unsigned>(hp):UINT32_MAX,seat,caller,0,&before);
        SetLastError(error);
    }
    ~ZeroObservation(){
        if(!request)return;
        const auto error=GetLastError();
        paired_kill::Role after{};unsigned current{};int hp{};
        const bool bound=seat&&paired_kill::readZero(pool,after,current,hp)&&current==seat&&before.SameIdentity(after);
        paired_kill::Request(paired_kill::Kind::Readback,bound?paired_kill::Match::Pool:paired_kill::Match::None,
            pool,bound?static_cast<unsigned>(hp):UINT32_MAX,bound?current:0,caller,request,&after);
        SetLastError(error);
    }
};
inline void __fastcall SetHook(void* component,int amount){
    auto* observed=lethal_contacts::HumanWrite(reinterpret_cast<std::uintptr_t>(component));
    if(observed){++observed->setCalls;observed->lastSet=amount;}
    const ZeroObservation zero(component,amount,_ReturnAddress());
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::SetHealth,mt::Word(component),static_cast<mt::U>(amount),0,0,_ReturnAddress(),-1);
    const auto saved=GetLastError();
    if(paired_down::enabled&&coop_revive_health::Replaying(reinterpret_cast<std::uintptr_t>(component))){
        if(observed)++observed->passedSets;
        SetLastError(saved);originalSet(component,amount);return;
    }
    const paired_hit::GuestStrike strike(component);
    NativeZeroWriter writer(component,_ReturnAddress(),"health set",static_cast<float>(amount));
    if(auto* hit=physicalBlow.Get())hit->observation.HealthSet(reinterpret_cast<std::uintptr_t>(component),amount);
    const coop_revive_health::PartnerWrite write(reinterpret_cast<std::uintptr_t>(component),static_cast<float>(amount),
        partner_health::Operation::Set,0,0,reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
    if(amount==0&&paired_down::enabled&&paired_down::Request(
          {paired_down::Signal::Set,reinterpret_cast<std::uintptr_t>(_ReturnAddress())},
          reinterpret_cast<std::uintptr_t>(component),GetTickCount64())){
        if(observed)observed->Block("paired down set");
        SetLastError(saved);return;
    }
    const bool managed=coop_revive_health::Set(component,amount,GetTickCount64());SetLastError(saved);
    if(managed){if(observed)++observed->passedSets;writer.Admit(component);originalSet(component,amount);return;}
    SetHookImplementation(component,amount,&writer,reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
}
inline std::uintptr_t __fastcall ThrowHook(std::uint64_t type,std::uintptr_t owner,const void* from,const void* to,const void* velocity,
        std::uint64_t ammo,std::uint64_t weapon,bool active,std::uint64_t options,std::uint64_t extra,bool a,bool b,bool c){
    // Bricks and bottles have their own record below, whoever throws them.
    if(owner&&owner!=native::Player(0)&&owner!=native::Player(1)&&(type!=Throwable||!ImpactItem(weapon))){
        const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress());
        const auto projectile=originalThrow(type,owner,from,to,velocity,ammo,weapon,active,options,extra,a,b,c);
        const auto left=GetLastError();
        thrown_impact_trace::Event row{projectile?"thrown by another character":"thrown by another character, no projectile"};
        const auto link=enemies::CurrentLink();
        row.scope=Scope(link);row.host=link.host;row.item=weapon;row.clip=caller-native::game;row.serial=type;
        native::Read(owner+0xc0,row.owner);
        thrown_impact_trace::Projectile(row,projectile);
        thrown_impact_trace::Note(row,true);
        // A reused projectile must not keep a player's old claim.
        if(projectile)copies.ForgetProjectile(Scope(enemies::CurrentLink()),projectile);
        SetLastError(left);return projectile;
    }
    if(type!=Throwable||(!player_shots::IsThrownItem(weapon)&&!ImpactItem(weapon)))
        return originalThrow(type,owner,from,to,velocity,ammo,weapon,active,options,extra,a,b,c);
    const auto incoming=GetLastError();
    if(player_shots::IsThrownItem(weapon)&&player_shots::channel.Enabled()){
        const auto capture=player_throw_native::BeforeFactory(type,owner,from,to,velocity,weapon,GetTickCount64());
        SetLastError(incoming);
        if(capture.suppress)return 0;
        if(capture){
            const auto projectile=originalThrow(type,owner,from,to,velocity,ammo,weapon,active,options,extra,a,b,c);
            const auto outgoing=GetLastError();
            player_throw_native::AfterFactory(capture,projectile,GetTickCount64());
            SetLastError(outgoing);return projectile;
        }
    }
    const bool trackHost=ImpactItem(weapon)&&activeHost.load(std::memory_order_acquire);
    if((weapon!=Molotov&&!ImpactItem(weapon))||(!trackHost&&!activeGuest.load(std::memory_order_acquire))){
        SetLastError(incoming);return originalThrow(type,owner,from,to,velocity,ammo,weapon,active,options,extra,a,b,c);
    }
    const auto l=enemies::CurrentLink();const auto local=Identify(owner);
    const bool own=l.Fresh(GetTickCount64())&&l.host==trackHost&&native_join::shared.actorAllowed&&enemies::worldActive&&
        local.id&&local.Matches(native::Player(0));
    SetLastError(incoming);
    const auto projectile=originalThrow(type,owner,from,to,velocity,ammo,weapon,active,options,extra,a,b,c);
    const auto outgoing=GetLastError();
    bool remembered=false;
    if(projectile){
        const auto now=GetTickCount64();const auto current=enemies::CurrentLink();
        if(own&&current.host==trackHost&&current.Fresh(now)&&l.Same(current)&&native_join::shared.actorAllowed&&enemies::worldActive&&
           local.Matches(native::Player(0))&&copies.RememberProjectile(Scope(l),local,projectile,now,weapon==Molotov?0:weapon)){
            remembered=true;
            if(weapon==Molotov)++trackedThrows;else if(!trackHost)++trackedImpactItems;
        }else copies.ForgetProjectile(Scope(l),projectile);
    }
    if(ImpactItem(weapon)){
        thrown_impact_trace::Event row{remembered?"factory tracked":projectile?"factory untracked":"factory returned no projectile"};
        row.scope=Scope(l);row.host=l.host;row.item=weapon;row.owner=local.id;row.physical=owner&&owner==native::Player(0);
        thrown_impact_trace::Projectile(row,projectile);
        thrown_impact_trace::Note(row,true);
    }
    SetLastError(outgoing);return projectile;
}
inline constexpr encounter_start_pin::Target HealthDamageMethod{"health-component-damage",0x1feb9a0,0x3c2,0x76af021a9fb78e24ULL};
inline constexpr encounter_start_pin::Target HealthPredictMethod{"health-component-predict",0x1feb7d0,0x1cb,0xa1ff1e6034a2f6f9ULL};
inline constexpr encounter_start_pin::Target HealthSetMethod{"health-component-set",0x1fecf70,0x84,0x7ee5e383e411e79bULL};
// Watches the four stock writers that the debit and set hooks do not cover.
// Every argument, result and error passes through unchanged.
using HealthWriter=std::uintptr_t(__fastcall*)(void*,std::uintptr_t,std::uintptr_t,std::uintptr_t);
inline std::array<HealthWriter,health_writes::MethodCount> stockWriters{};
template<unsigned M> inline std::uintptr_t __fastcall WriterHook(void* component,std::uintptr_t a,std::uintptr_t b,std::uintptr_t c){
    namespace hw=health_writes;
    const auto entered=GetLastError();
    hw::Write w{};w.component=reinterpret_cast<std::uintptr_t>(component);
    const bool living=native::Read(w.component+0x40,w.before)&&hw::Living(w.before);
    SetLastError(entered);
    const auto result=stockWriters[M](component,a,b,c);
    const auto left=GetLastError();
    hw::journal.calls[M].fetch_add(1,std::memory_order_relaxed);
    if(living&&native::Read(w.component+0x40,w.after)&&hw::Empty(w.after)){
        w.tick=GetTickCount64();w.method=static_cast<hw::Method>(M);w.amount=static_cast<int>(a);
        void* from[8]{};const auto n=RtlCaptureStackBackTrace(1,8,from,nullptr);
        for(unsigned i=0;i<n;++i)w.callers[i]=reinterpret_cast<std::uintptr_t>(from[i]);
        hw::journal.Note(w);
    }
    SetLastError(left);return result;
}
// Exactly the retail bytes and table slots, or nothing.
inline bool HealthWritersUntouched(std::uintptr_t base){
    namespace hw=health_writes;
    for(const auto& e:hw::Entries)if(!pin_match::Strict(base+e.rva,e.bytes,e.hash))return false;
    return tw_player_locator::MatchImagePointers(base,[base](std::uintptr_t code){
        for(const auto& e:hw::Entries){
            std::uintptr_t method{};
            if(!native::Read(base+HealthVtable+e.slot,method)||method!=code+e.rva)return false;
        }
        return true;
    });
}
// Called once, after co-op's own hooks are live and its startup checks are
// closed, so nothing here can decide whether co-op starts. MinHook compares
// each entry again with the other threads stopped before it writes.
inline bool WatchHealthWriters(std::uintptr_t base){
    namespace hw=health_writes;
    if(hw::journal.hooked||!HealthWritersUntouched(base))return false;
    const std::array<HealthWriter,hw::MethodCount> hooks{&WriterHook<0>,&WriterHook<1>,&WriterHook<2>,&WriterHook<3>};
    const auto at=[base](unsigned i){return reinterpret_cast<void*>(base+hw::Entries[i].rva);};
    unsigned made{};
    while(made<hw::MethodCount&&MH_CreateHook(at(made),reinterpret_cast<void*>(hooks[made]),reinterpret_cast<void**>(&stockWriters[made]))==MH_OK)++made;
    // The copies MinHook made must come from retail bytes too.
    if(made<hw::MethodCount||!HealthWritersUntouched(base)){
        while(made){--made;MH_RemoveHook(at(made));stockWriters[made]=nullptr;}
        return false;
    }
    bool live=true;
    for(unsigned i=0;i<hw::MethodCount;++i)live=live&&MH_QueueEnableHook(at(i))==MH_OK;
    // On a conflict, leave everything as it is. An observer that did start only
    // passes calls through, and switching it off could undo a newer hook.
    if(!live||MH_ApplyQueued()!=MH_OK)return false;
    hw::journal.hooked=true;return true;
}
inline bool HealthMethodsMatch(std::uintptr_t base){
    return tw_player_locator::MatchImagePointers(base,[base](std::uintptr_t code){
        std::uintptr_t damage{},predict{},set{};
        return native::Read(base+HealthVtable+0x18,damage)&&damage==code+HealthDamageMethod.rva&&
               native::Read(base+HealthVtable+0x20,predict)&&predict==code+HealthPredictMethod.rva&&
               native::Read(base+HealthVtable+0x58,set)&&set==code+HealthSetMethod.rva;
    });
}
inline bool Install(std::uintptr_t base) {
    hits::Channel::captureBlow=CapturedBlow;
    terminal_finisher::lookup=[](std::uint64_t spawner,std::uint16_t occurrence){return enemies::book.TrialView(spawner,occurrence);};
    encounter_join::EnemyBook::presentationDeath=[](std::uint64_t host,std::uint64_t guest,const nr_enemy::View& v,bool onHost,std::uint32_t generation,std::uint64_t now){
        if(finisher_presentation::ownsDeath)finisher_presentation::ledger.Transition({host,guest,v.key.run,v.key.encounter},
            {v.key.spawner,v.key.occurrence,onHost?v.peerId:v.key.id,onHost?v.key.id:v.peerId},v.key.book,generation,now);
    };
    encounter_join::EnemyBook::terminalObservation=[](const nr_enemy::View& v,encounter_join::EnemyBook::TerminalObservation what,std::uint64_t at){
        using O=encounter_join::EnemyBook::TerminalObservation;
        // The book owns its lock here. Read only the independent proof for this slot.
        terminal_finisher::journal.Observe(v,what==O::Notice?terminal_finisher::Note::NoticeDuplicate:
            what==O::NativeDeath?terminal_finisher::Note::Dead:terminal_finisher::Note::Retired,at);
    };
    copies.SetReaders([]{return native::Seat(0);},[](const nr_enemy::Key& key){return enemies::book.TrialView(key.spawner,key.occurrence);});
    using encounter_start_pin::Target;
    for(const auto& pin:{nr_feedback::pins::LocatorInit,nr_feedback::pins::LocatorSet})
        if(!enemies::Matches(base,Target{"bullet-locator",pin.rva,pin.bytes,pin.hash}))return false;
    constexpr Target positionalBullet{"positional-damage-event",retail::npcTakeDamage,0x29f,0xc1909141bd72ad28ULL};
    constexpr Target attackInfo{"attack-info-init",0x394c10,0xd7,0x7a3d718565962519ULL};
    if(!enemies::Matches(base,positionalBullet)||!enemies::Matches(base,attackInfo)||!InstallWeaponMelee(base))return false;
    constexpr Target flameNative{"stock script flame damage",retail::npcDealFlameDamage,0x11b,0x25e9bc055087eb7eULL};
    constexpr Target nearFlame{"stock environmental flame submission",0x360100,0x83,0x173ea175ec6014f4ULL};
    constexpr Target explosionAttack{"stock per-object explosion attack",0x3dbb90,0xae,0x9679daf8fc2eacedULL};
    constexpr Target finish{"finishing-health-write",0x1d4fbb0,0x41,0x6e5f7965137648f2ULL};
    constexpr Target throwable{"spawn-player-throwable",0x11b6ed0,32,0x2b0c8bd3d0f21007ULL};
    for(const auto& target:std::array{HealthDamageMethod,HealthPredictMethod,HealthSetMethod,flameNative,nearFlame,explosionAttack,finish,throwable,melee_query::ActionName,melee_query::Attacker,melee_query::Defender})
        if(!enemies::Matches(base,target))return false;
    player_throw_native::handScope=[](bool& host)->hits::Scope{
        const auto link=enemies::CurrentLink();host=link.host;
        return link.Fresh(GetTickCount64())&&enemies::worldActive&&native_join::shared.actorAllowed?Scope(link):hits::Scope{};
    };
    if(!native_join::practiceProfile){
        for(const auto& pin:retail::paired_death::Checks)if(!pin_match::Matches(base,pin))return false;
        if(!enemy_death::retail::Verify(base)||MH_CreateHook(reinterpret_cast<void*>(base+enemy_death::retail::Predicate),
            reinterpret_cast<void*>(&paired_hit::DeathCheck),reinterpret_cast<void**>(&paired_hit::stockDeath))!=MH_OK)return false;
    }
    if(!HealthMethodsMatch(base)||!player_throw_impact::Verify(base)||!player_throw_native::Install(base))return false;
    if(MH_CreateHook(reinterpret_cast<void*>(base+player_throw_impact::Target),reinterpret_cast<void*>(&player_throw_impact::Hook),
                     reinterpret_cast<void**>(&player_throw_impact::stock))!=MH_OK)return false;
    return MH_CreateHook(reinterpret_cast<void*>(base+retail::enemyDamageDispatch),reinterpret_cast<void*>(&DispatchHook),
        reinterpret_cast<void**>(&original))==MH_OK&&
        MH_CreateHook(reinterpret_cast<void*>(base+retail::submitDamageEvent),reinterpret_cast<void*>(&FlameSubmitHook),reinterpret_cast<void**>(&originalEventSubmit))==MH_OK&&
        MH_CreateHook(reinterpret_cast<void*>(base+HealthDamageMethod.rva),reinterpret_cast<void*>(&HealthHook),reinterpret_cast<void**>(&originalHealth))==MH_OK&&
        MH_CreateHook(reinterpret_cast<void*>(base+HealthPredictMethod.rva),reinterpret_cast<void*>(&PredictHook),reinterpret_cast<void**>(&originalPredict))==MH_OK&&
        MH_CreateHook(reinterpret_cast<void*>(base+HealthSetMethod.rva),reinterpret_cast<void*>(&SetHook),reinterpret_cast<void**>(&originalSet))==MH_OK&&
        MH_CreateHook(reinterpret_cast<void*>(base+throwable.rva),reinterpret_cast<void*>(&ThrowHook),reinterpret_cast<void**>(&originalThrow))==MH_OK&&
        coop_revive_health::Install(base,originalSet);
}
inline bool Invoke(Native call,void* ctx,std::uint64_t* out,unsigned n,const std::uint64_t* args) {
    __try{return call(out,n,args,ctx)!=nullptr;}__except(NR_FREEZE_FILTER(72, r15_context::NativeException(GetExceptionCode()))){++nativeFaults;return false;}
}
inline bool ValidLocator(std::uintptr_t addr,std::uintptr_t actor,std::uint64_t id) {
    if(addr<0x10000||addr>0x00007fffffffffafULL||(addr&15)||addr==actor||addr==id)return false;
    std::array<std::uint8_t,80> data{};
    if(!native::Read(addr,data))return false;
    for(unsigned at=16;at<data.size();at+=4){
        float v{};std::memcpy(&v,data.data()+at,sizeof(v));if(!std::isfinite(v))return false;
    }
    return true;
}
inline bool InvokeWoundDebit(HealthDamage,void*,float);
#include "host_hit_native.inl"
#include "host_wounds_native.inl"
// Outside melee uses the ordinary fraction ledger but never queues a reaction or a kill.
template<class Game> inline hits::Result ResolveGuestMelee(const hits::Event& e,hits::Progress& p,Game& game){
    using R=hits::Result;
    using namespace paired_hit;
    if(p.pairedDebit)return p.melee.protectedApplied?R::Applied:R::Refused;
    if(!Enabled())return hostResolver.Step(e,p,game,false);
    if(p.issued||!Melee(e)||!hits::Valid(e)||!game.Current(e))return hostResolver.Step(e,p,game);
    if(p.knifeReadbackOnly){
        const auto result=hostResolver.Step(e,p,game);
        Trace(e.target.hostId,{Owner::Unknown,Owner::Guest},"paired melee relay",
            result==R::Applied?"death confirmed":"readback only",e.serial,-1,-1,result!=R::Applied);
        return result;
    }
    Actor actor{};std::uintptr_t body{};
    if(!game.BindMelee(e,actor,body)){
        const auto result=hostResolver.Step(e,p,game);
        Trace(e.target.hostId,{Owner::Unknown,Owner::Guest},"paired melee relay",
            result==R::Refused?"lookup refused":result==R::Retry?"lookup retry":"settled",e.serial,-1,-1,result!=R::Applied);
        return result;
    }
    auto decision=PairedFloor(body,Owner::Guest,Finishing(e));
    if(!decision.outside)return hostResolver.Step(e,p,game);
    const auto finish=[&](R result,const char* why,float before=-1,float after=-1){
        p.melee.protectedApplied=result==R::Applied;
        Trace(actor.id,decision,"paired melee relay clamp",why,e.serial,before,after,!p.issued);
        return result;
    };
    const auto current=game.Inspect(e,p);
    if(current.state==hits::Health::Refused)return finish(R::Refused,"lookup refused");
    if(current.state!=hits::Health::Alive||!current.victim||current.health<=0||!std::isfinite(current.health)||
       game.address!=body||game.victim!=actor||!actor.Matches(body)||!game.Current(e))return finish(R::Retry,"lookup retry");
    if((p.victim&&p.victim!=current.victim)||current.victim.entry!=actor.handle.slot||
       current.victim.generation!=actor.handle.generation)return finish(R::Refused,"binding changed");
    const auto pool=current.victim.component;
    p.victim=current.victim;p.before=current.health;
    Id storage{};float hp{};
    decision=PairedFloor(body,Owner::Guest,Finishing(e));
    if(!decision.outside||!game.Stable(e,current,0)||!ReadHealth(native::game,actor,body,pool,storage,hp))
        return finish(R::Refused,"precondition changed",current.health);
    if(hp!=current.health)return finish(R::Refused,"precondition changed",current.health,hp);
    if(current.slot>=encounter_join::MaxEnemies)return finish(R::Refused,"invalid slot");
    auto& fraction=hostResolver.Fraction(e,current);
    const bool contact=hits::IsContact(e.cause);
    const auto total=contact?e.amount+fraction:e.amount;
    const auto requested=contact?std::floor(total):e.cause==hits::Cause::Finisher?hp:total;
    const float loss=decision.Loss(hp,requested);
    if(!game.ProtectMelee(e))return finish(R::Refused,"protected identity changed",hp);
    p.pairedDebit=true;p.melee.reaction.Block(true);p.melee.before=hp;p.melee.protectedGeneration=actor.handle.generation;
    if(!loss){
        if(contact)fraction=total-requested;
        p.wound={hp,hp,true};p.melee.readHealth=true;p.melee.after=hp;
        return finish(R::Applied,"no debit",hp,hp);
    }
    p.issued=true;p.melee.debitEntered=true;
    const ScopedDebit replay(pool);
    p.melee.debitReturned=game.MeleeDebit(pool,loss);
    // The call spent this serial even if its readback fails.
    if(contact)fraction=total-requested;
    float after{};
    if(!ReadHealth(native::game,actor,body,pool,storage,after)){
        return finish(R::Refused,"readback unavailable",hp);
    }
    p.wound={hp,after,true};game.lastObservation.health=after;
    p.melee.readHealth=true;p.melee.after=after;
    if(!p.melee.debitReturned||after<1.f||after!=hp-loss||!game.Stable(e,current,1))
        return finish(R::Refused,"readback mismatch",hp,after);
    return finish(R::Applied,"debit applied",hp,after);
}
inline hits::Result BindThrownWound(void* context,const hits::Event& hit,bool host){
    const auto now=GetTickCount64();
    const auto link=enemies::CurrentLink();
    const auto local=host?hit.target.hostId:hit.target.guestId;
    const auto peer=host?hit.target.guestId:hit.target.hostId;
    const auto row=enemies::book.TrialView(hit.target.spawner,hit.target.occurrence);
    if(!link.Fresh(now)||link.host!=host||Scope(link)!=hit.scope||!enemies::worldActive||
       !native_join::shared.actorAllowed||!LivingImpactPair(row,link,local,peer)||
       (!host&&row.observedHostGeneration&&row.observedHostGeneration!=hit.impactGeneration))return hits::Result::Refused;
    Actor victim{};std::uintptr_t body{},component{};float hp{};
    if(!LookupHitBody(context,row,local,victim,body)||body==native::Player(0)||body==native::Player(1)||
       !ReadHealth(native::game,victim,body,0,component,hp)||hp<=0)return hits::Result::Refused;
    clicker_reaction::Sample sample{};
    if(hit.bullet.contact.item){
        const auto seat=native::Seat(1);
        const auto shooter=native::Resolve(seat);
        const auto source=Identify(shooter);
        const auto methods=WeaponMethods(native::game,body);
        if(!methods||!source.id||source.id==victim.id||!source.Matches(shooter)||
           !animation::OwnedEncounterPartner(seat,shooter,link.run))return hits::Result::Refused;
        const auto bound=[&]{
            return victim.Matches(body)&&native::Seat(1)==seat&&source.Matches(shooter)&&
                   animation::OwnedEncounterPartner(seat,shooter,link.run)&&
                   LivingImpactPair(enemies::book.TrialView(hit.target.spawner,hit.target.occurrence),link,local,peer)&&
                   enemies::CurrentLink().Same(link)&&BodyHealth(victim,body,component,native::game,hp);
        };
        const ScopedDebit replay(component);
        if(!ApplyThrownProjectile(native::game,hit,seat,body,methods,original,bound,sample))return hits::Result::Refused;
    }
    clicker_reaction::ledger.Wound({hit.scope,hit.target,hit.serial,!host},host,victim.handle.slot,
        victim.handle.generation,body,sample,UINT32_MAX,now,false,false,true,wd::Projectile(hit.bullet.contact),
        {row.key.book,victim.handle.generation,victim.handle.slot,component});
    return hits::Result::Applied;
}
// Attribution only. A receipt cannot make a target dead. Selection still
// requires a current zero, a native death or a bound host death.
struct PartnerFinish {
    nr_enemy::Key life{};
    hits::Stamp victim{};
    bool Matches(const nr_enemy::View& row,const Actor& actor)const{
        return life&&life==row.key&&actor.id==life.id&&victim.entry==actor.handle.slot&&
            victim.generation==actor.handle.generation;
    }
};
inline std::mutex finishLock;
inline std::array<PartnerFinish,encounter_join::MaxEnemies> partnerFinishes{};
inline void NotePartnerFinish(const nr_enemy::View& row,const hits::Stamp& victim){
    if(!victim||!row.key||victim.book!=row.key.book||row.slot>=partnerFinishes.size())return;
    std::lock_guard guard(finishLock);
    partnerFinishes[row.slot]={row.key,victim};
    standalone::fight_shove::Killed(row.key.id,GetTickCount64());
}
inline bool PartnerFinished(const nr_enemy::View& row,const Actor& actor){
    std::lock_guard guard(finishLock);
    return row.slot<partnerFinishes.size()&&partnerFinishes[row.slot].Matches(row,actor);
}
inline void Script(void* context,std::uint64_t now,bool held) {
    const auto l=enemies::CurrentLink();
    if(held||!context||!l.Fresh(now)||!enemies::worldActive.load()||!native_join::shared.actorAllowed){copies.ForgetFight();return;}
    const auto receipt=[](const hits::Event& e,const hits::Progress& p,hits::Result result){
        rescue_damage::Receipt(enemies::scopeVersion.load(),GetTickCount64(),e,p,result);
    };
    if(l.host){
        channel.DrainCurrent(GetTickCount64,[&](const hits::Event& e,hits::Progress& p){
            if(e.cause==hits::Cause::ThrownImpact)return BindThrownWound(context,e,true);
            lethal_timing::history.DebitEvent(lethal_timing::Event::Debit,e,p.service.received);
            NativeHost game{context};const auto result=ResolveGuestMelee(e,p,game);
            if(result==hits::Result::Refused&&!p.receipt.attempt.fault)p.receipt.attempt.fault=game.lastObservation.reason;
            if(e.cause==hits::Cause::HealthOnly&&result==hits::Result::Applied){
                ++healthOnlyReceipts;
                if(!p.issued)++healthOnlySettledReceipts;
            }
            if(!p.pairedDebit&&result!=hits::Result::Refused&&p.victim)
                lethal_contacts::Remember(e,p.victim,enemies::book.Local(e.target.hostId),true);
            if(p.issued&&game.issuedSource)p.source=game.issuedSource;
            if(result==hits::Result::Applied){
                NoteDogShot(e,e.target.hostId,p.victim);
                if(clicker_reaction::Bullet(e.cause))
                    partner_fire::hits.Note(enemies::scopeVersion.load(),e.target.hostId,p.victim.generation,native::Seat(1).generation,GetTickCount64());
            }
            if(runner_trace::Runner(e.target.hostId)&&result!=hits::Result::Retry){
                runner_trace::Push(runner_trace::Kind::NetworkHit,static_cast<unsigned>(result),
                    e.target.hostId,e.target.guestId,e.serial,{e.amount,static_cast<float>(e.cause)});
            }
            if(p.issued&&result==hits::Result::Applied){
                const auto& observed=game.lastObservation;
                if(observed.victim==p.victim&&p.victim&&p.before>0&&
                   (observed.state==hits::Health::Killed||(observed.state==hits::Health::Alive&&observed.health==0)))
                    hostage_release::watch.Applied(e,p.victim,true);
                if(shield_trace::enabled&&game.lastObservation.state==hits::Health::Killed&&
                   p.victim&&game.lastObservation.victim==p.victim&&e.scope==Scope(l)&&
                   (e.cause==hits::Cause::Bullet||e.cause==hits::Cause::MeasuredMelee))
                    shield_trace::Death(e.target,e.serial,p.victim.generation,e.cause==hits::Cause::Bullet?1u:2u,
                                        enemies::scopeVersion.load());
                if(game.lastObservation.state==hits::Health::Killed||
                   (game.lastObservation.state==hits::Health::Alive&&game.lastObservation.health==0&&p.before>0))
                    NotePartnerFinish(game.row,p.victim);
                ++healthDrops;
                melee_trace::Edge(melee_trace::SourceWound,1,e.serial,0,{e.target.hostId,e.target.guestId,
                    melee_trace::Bits(p.before,game.lastObservation.health),e.move,static_cast<std::uint64_t>(e.cause)});
                if(!p.pairedDebit&&hits::IsMelee(e.cause)&&e.cause!=hits::Cause::WeaponMelee){
                    const auto peer=native::Player(1),victim=native::Resolve({p.victim.entry,p.victim.generation});
                    const Actor source{{p.source.entry,p.source.generation},p.source.id};
                    const auto target=Identify(victim);const auto& measured=game.lastObservation;
                    std::uintptr_t component{};
                    if(p.source&&source.Matches(peer)&&game.Current(e)&&target.id==e.target.hostId&&target.Matches(victim)&&
                       game.row.AdmitsBody(target.id,target.handle.slot,target.handle.generation)&&
                       native::Read(victim+0x610,component)&&component==p.victim.component&&measured.victim==p.victim&&
                       measured.health>=0&&measured.health<p.before&&animation::OwnedEncounterPartner(native::Seat(1),peer,e.scope.run)){
                        r15_audio::MeleeDebit(peer,victim,e.target.spawner,e.target.occurrence,p.before,measured.health,
                            nr_runner::BladeOpener(e.move),now,e.move,nr_runner::FistOpener(e.move),
                            e.cause==hits::Cause::StockMelee?e.serial:0,e.serial);
                        if(measured.state==hits::Health::Alive&&measured.health>0&&(hits::OpeningMove(e.move)||e.cause==hits::Cause::StockMelee)){
                            const nr_runner::Key key{e.scope.hostBoot,e.scope.guestBoot,target.id,e.target.spawner,
                                e.scope.run,e.scope.encounter,p.victim.book,target.handle.generation,e.target.occurrence};
                            if(hits::OpeningMove(e.move))nr_runner::feedback.Post(key,now);
                            else r18_stock_feedback::queue.Post(key,source.id,source.handle.generation,e.serial,now);
                        }
                        if(runner_trace::Runner(target.id))runner_trace::Push(runner_trace::Kind::ContactReaction,1,target.id,e.move,e.serial,
                            {p.before,measured.health,static_cast<float>(e.cause)});
                    }
                }
            }
            if(p.issued&&result==hits::Result::Refused)++noMeasuredDrop;
            return result;
        },receipt);
        ServiceRelocatedShot(context,Scope(l),now);
        return;
    }
    rescue_damage::DebitBatch observations;
    host_wounds::channel.DrainCurrent(GetTickCount64,[&](const hits::Event& hit,hits::Progress& progress){
        if(hit.cause==hits::Cause::ThrownImpact)return BindThrownWound(context,hit,false);
        GuestWoundWorld world{context};GuestWoundTarget target{world,native::game,originalHealth,&observations};
        const auto result=target.Settle(hit,progress);
        if(result==hits::Result::Applied&&hit.health.after==0&&!progress.wound.rosterOnly){
            const auto victim=progress.victim?progress.victim:target.Read(hit,{},false,true).victim;
            const auto row=world.Row(hit.target);
            NotePartnerFinish(row,victim);
            if(row.peerKilled&&!row.peerAlive&&row.killed&&hit.health.Valid())
                hostage_release::watch.Applied(hit,victim,false);
        }
        if(result!=hits::Result::Refused&&hit.health.after==0&&progress.victim&&!progress.wound.rosterOnly){
            const auto body=VerifiedDeathBody(native::game,hit.target.guestId,progress.victim);
            lethal_contacts::Remember(hit,progress.victim,enemies::book.Local(hit.target.guestId),false,body);
        }
        // A killing shot also frees the player. The death then follows its own path.
        if(result==hits::Result::Applied&&!progress.wound.rosterOnly)
            NoteDogShot(hit,hit.target.guestId,progress.victim);
        if(result==hits::Result::Applied&&hit.health.after>0&&progress.victim&&progress.wound.observed&&
           !progress.wound.rosterOnly&&progress.wound.after==hit.health.after){
            const auto& stamp=progress.victim;
            const Actor victim{{stamp.entry,stamp.generation,0},hit.target.guestId};
            const auto body=native::Resolve(victim.handle);
            if(victim.Matches(body)&&melee_trace::memory.load()&&enemy_animation::Family(body)==1)
                wound_observation::journal.Record({hit.scope,hit.target,hit.serial,true},body,stamp.entry,stamp.generation,{},GetTickCount64());
            if(victim.Matches(body)&&clicker_reaction::Eligible(hit.target.spawner,clicker_reaction::Bullet(hit.cause))&&
               r97_melee::playerDodges.SupportsHostClickerReactions(enemies::scopeVersion.load()))clicker_reaction::ledger.Wound({hit.scope,hit.target,hit.serial,true},false,
                stamp.entry,stamp.generation,body,{},UINT32_MAX,GetTickCount64(),clicker_reaction::Bullet(hit.cause),
                !infected_archetype::Clicker(hit.target.spawner),false,{hit.hostContact.weapon,0,UINT32_MAX,0,0,hit.hostContact.raw});
        }
        return result;
    },receipt);
    observations.Publish();
    static hits::Scope lastScope;
    static std::uint64_t next{},nextAction{};
    static unsigned cursor{};
    const auto scope=Scope(l);
    if(lastScope!=scope||now>=nextAction){
        nextAction=now+32;
        const auto seat=native::Seat(0);const auto local=Identify(native::Resolve(seat));enemies::Game game{context};
        auto action=melee_query::Read(game,local.id);
        if(action.valid&&!action.move){
            const auto defender=copies.DefenderFinish(scope,local,now,[&](std::uint64_t id){return melee_query::Read(game,id);});
            if(defender.valid)action=defender;
        }
        nr_enemy::View view{};
        const auto npc=action.attacker==local.id?action.defender:action.defender==local.id?action.attacker:0;
        if(action.valid&&action.move&&npc&&npc!=local.id){
            view=enemies::FindLocal(npc);
            if(view.enrolledHandle&&!enemies::Resolve(context,view.key).actor)view={};
            if(view.key&&view.paired&&view.alive&&!view.friendly){
                copies.Observe(scope,view);
                const auto cached=copies.At(scope,view);
                if(cached.id)copies.RefreshComponent(scope,view,cached);
                else{
                    const auto b=enemies::Resolve(context,view.key);
                    const auto victim=Identify(b.actor);
                    if(b&&victim.handle.generation==b.generation)copies.Remember(scope,view,victim);
                }
            }
        }
        const auto current=enemies::CurrentLink();
        if(!current.host&&l.Same(current)&&current.Fresh(now)&&native::Seat(0)==seat){
            Fight opened{};
            const bool attacking=ObserveAction(copies,scope,seat,view,action.move,action.attacker,action.defender,now,&opened);
            if(opened)enemies::host_root::LocalFight(enemies::scopeVersion.load(),opened);
            if(attacking){
                const auto fight=copies.CurrentFight(scope,seat,now);
                bool nativeDebit{};
                if(copies.ResolveFinish(scope,fight,native::game,now,channel,&nativeDebit))++lateFinishMatched;
                if(nativeDebit&&originalHealth){
                    const auto body=native::Resolve(fight.victim.handle);
                    std::uintptr_t hp{};float remaining{};
                    const auto verified=copies.CurrentFight(scope,seat,now);
                    if(verified.episode==fight.episode&&verified.victim==fight.victim&&verified.offensive&&
                       fight.local.Matches(native::Resolve(native::Seat(0)))&&
                       ReadHealth(native::game,fight.victim,body,fight.component,hp,remaining)&&remaining>0.f&&
                       !practice::Exact(fight.victim.id,hp)){
                        const paired_hit::GuestStrike strike(reinterpret_cast<void*>(hp),fight.victim);
                        const enemies::HealthScope replay(fight.victim.id);
                        ++localFinishingDebits;originalHealth(reinterpret_cast<void*>(hp),remaining,0,0,1,0);
                    }
                }
            }
        }else copies.ForgetFight();
    }
    if(lastScope==scope&&now<next)return;
    if(lastScope!=scope)cursor=0;
    lastScope=scope;next=now+100;
    unsigned lookups{};
    for(unsigned i=0;i<encounter_join::MaxEnemies;++i){
        const auto view=enemies::book.TrialAt(cursor);
        cursor=(cursor+1)%encounter_join::MaxEnemies;
        if(!view.key){cursor=0;break;}
        copies.FlushHealthOnly(scope,view,now,channel);
        copies.Observe(scope,view);
        if(!view.paired||!view.alive||view.friendly)continue;
        const auto known=copies.At(scope,view);
        if(known.id)continue;
        const auto b=enemies::Resolve(context,view.key);
        if(b){
            const auto actor=Identify(b.actor);
            if(actor.handle.generation==b.generation)copies.Remember(scope,view,actor);
        }
        if(++lookups==8)break;
    }
}
inline std::string Status() {
    return "{\"thrownImpactTrace\":"+thrown_impact_trace::Json()+",\"relayByTarget\":"+channel.RelayJson()+",\"hitReceipts\":"+channel.ReceiptJson()+",\"requests\":"+std::to_string(channel.queued.load())+",\"processed\":"+std::to_string(channel.applied.load())+
        ",\"acknowledged\":"+std::to_string(channel.acknowledged.load())+",\"refused\":"+std::to_string(channel.refused.load())+
        ",\"expired\":"+std::to_string(channel.expired.load())+",\"overflow\":"+std::to_string(channel.overflow.load())+
        ",\"duplicates\":"+std::to_string(channel.duplicates.load())+",\"replicaContactsBlocked\":"+std::to_string(blocked.load())+
        ",\"hostReplicaMeleeBlocked\":"+std::to_string(hostReplicaMeleeBlocked.load())+
        ",\"hostReplicaHealthOnlyBlocked\":"+std::to_string(hostReplicaHealthOnlyBlocked.load())+
        ",\"hostReplicaBulletBlocked\":"+std::to_string(hostReplicaBulletBlocked.load())+",\"hostBulletDispatches\":"+std::to_string(hostBulletDispatches.load())+
        ",\"guestBrickBottleLaunches\":"+std::to_string(trackedImpactItems.load())+",\"guestBrickBottleReactions\":"+std::to_string(impactItemReactions.load())+
        ",\"unattributedContacts\":"+std::to_string(unattributed.load())+",\"unsupportedEventType\":"+std::to_string(unknownSchema.load())+
        ",\"invalidContactAmount\":"+std::to_string(invalidAmount.load())+",\"overCapMarkers\":"+std::to_string(overCap.load())+
        ",\"missingPeerId\":"+std::to_string(unpairedContacts.load())+",\"contactQueueFailures\":"+std::to_string(queueMisses.load())+
        ",\"nativeFinisherDebits\":"+std::to_string(finishDebits.load())+",\"pairedFinisherMarkers\":"+std::to_string(finishEvents.load())+
        ",\"hostStockFlameSubmits\":"+std::to_string(hostFlameSubmits.load())+",\"guestStockFlameSubmitsHeld\":"+std::to_string(guestFlameHeld.load())+
        ",\"earlyFinishHeld\":"+std::to_string(lateFinishHeld.load())+",\"earlyFinishMatched\":"+std::to_string(lateFinishMatched.load())+",\"practiceFinisherContacts\":"+std::to_string(practiceFinisherContacts.load())+",\"unprovenFinishes\":"+std::to_string(finishUnproven.load())+",\"localMolotovs\":"+std::to_string(trackedThrows.load())+
        ",\"ownedProjectileContacts\":"+std::to_string(projectileHits.load())+",\"nativeFaults\":"+std::to_string(nativeFaults.load())+
        ",\"probedStockContacts\":"+std::to_string(stockProbes.load())+",\"measuredStockDebits\":"+std::to_string(effectiveDebits.load())+
        ",\"measuredStockSets\":"+std::to_string(effectiveSets.load())+",\"stockContactsWithoutDebit\":"+std::to_string(effectiveUnchanged.load())+
        ",\"rejectedStockDebits\":"+std::to_string(effectiveRejected.load())+
        ",\"npcHitsOnPartner\":"+std::to_string(hostContacts.load())+",\"npcHitRequestsMissed\":"+std::to_string(hostContactMisses.load())+
        ",\"duplicateLocalNpcContactsBlocked\":"+std::to_string(copyContactsBlocked.load())+
        ",\"nativeDispatches\":"+std::to_string(dispatches.load())+",\"measuredDamage\":"+std::to_string(healthDrops.load())+
        ",\"noMeasuredChange\":"+std::to_string(noMeasuredDrop.load())+",\"hostRetries\":"+std::to_string(channel.retried.load())+
        ",\"stockFinisherCalls\":"+std::to_string(finishCalls.load())+",\"finisherRangeWaits\":"+std::to_string(finishReachWaits.load())+
        ",\"unownedTerminalSetsHeld\":"+std::to_string(unownedTerminalSetsHeld.load())+",\"unownedTerminalDebitsHeld\":"+std::to_string(unownedTerminalDebitsHeld.load())+
        ",\"localTerminalSets\":"+std::to_string(localTerminalSets.load())+",\"localFinishingDebits\":"+std::to_string(localFinishingDebits.load())+
        ",\"healthOnlyMeasured\":"+std::to_string(healthOnlyMeasured.load())+",\"healthOnlyAwaitingDeath\":"+std::to_string(healthOnlyAwaitingDeath.load())+
        ",\"healthOnlyUnreported\":"+std::to_string(healthOnlyUnreported.load())+",\"healthOnlyNativeCalls\":"+std::to_string(healthOnlyWrites.load())+
        ",\"healthOnlyAppliedReceipts\":"+std::to_string(healthOnlyReceipts.load())+",\"healthOnlyAlreadySettled\":"+std::to_string(healthOnlySettledReceipts.load())+
        ",\"healthOnlyHistory\":"+channel.HealthReceiptsJson()+",\"bulletHistory\":"+channel.HealthReceiptsJson(true)+
        ",\"hostWoundHistory\":"+host_wounds::channel.ReceiptsJson(hits::Cause::MeasuredBullet)+",\"measuredHitHistory\":"+channel.ReceiptsJson(hits::Cause::MeasuredBullet)+",\"guestNativeHitHistory\":"+NativeHitsJson()+
        ",\"dogHolds\":{\"partnerShots\":"+std::to_string(dogShots.noted)+",\"released\":"+std::to_string(dogShots.released)+
            ",\"refused\":"+std::to_string(dogShots.refused)+"},\"fallsHeld\":"+std::to_string(enemies::host_root::fallsHeld.load())+
        ",\"guestMeleeContacts\":"+channel.MeleeJson()+",\"hostMeleeContacts\":"+host_wounds::channel.MeleeJson()+
        ",\"weaponMeleeHistory\":"+channel.ReceiptsJson(hits::Cause::WeaponMelee)+",\"guestWeaponResponses\":"+std::to_string(guestWeaponResponses.load())+
        ",\"guestWeaponQueueMisses\":"+std::to_string(guestWeaponQueueMisses.load())+",\"duplicateMeleeResponsesBlocked\":"+std::to_string(replicaResponsesBlocked.load())+
        ",\"guestBulletResponses\":"+std::to_string(guestBulletResponses.load())+",\"unmatchedBulletResponses\":"+std::to_string(unmatchedBulletResponses.load())+
        ",\"duplicateBulletResponsesBlocked\":"+std::to_string(replicaBulletResponsesBlocked.load())+
        ",\"confirmedHostDeaths\":"+std::to_string(hostDeaths.load())+"}";
}
}
