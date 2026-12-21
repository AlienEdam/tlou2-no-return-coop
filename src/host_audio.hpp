#pragma once
#include "combat_observation.hpp"
#include "wound_observation.hpp"
#include "enemy_wound_actor.hpp"
#include "enemy_wound_fiber.hpp"
#include "enemies.hpp"
#include "guest_intake.hpp"
#include "host_hit_writes.hpp"
#include "host_wounds.hpp"
#include "audio.hpp"
#include "lib/method6/enemy/contact_melee_types.hpp"

namespace standalone::r15_host_audio {
using guest_combat::Actor;
namespace native=native_join::native;
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
struct Action{
    nr_enemy::Link link{};nr_enemy::Key key{};Id peer{},move{},at{};
    Actor player{},victim{};bool firearm{};
};
inline std::mutex actionLock;
inline Action observed{};
inline void Observe(const Action& action){std::lock_guard guard(actionLock);observed=action;}
inline Action Published(){std::lock_guard guard(actionLock);return observed;}
inline bool Current(const Action& a,Id now,bool alive){
    const auto l=enemies::CurrentLink();
    if(!a.key||!a.peer||!l.host||!l.Fresh(now)||!l.Same(a.link)||!enemies::worldActive||!native_join::shared.actorAllowed||
       !a.player.Matches(native::Player(0))||(!a.firearm&&a.player.handle!=native::Seat(0)))return false;
    const auto body=native::Resolve(a.victim.handle);
    if(!a.victim.Matches(body)||a.player.id==a.victim.id||enemies::applyingHostHealth==a.victim.id)return false;
    const auto row=enemies::FindLocal(a.victim.id);
    return row.key==a.key&&row.paired&&row.peerId==a.peer&&!row.friendly&&(!alive||(row.alive&&row.peerAlive));
}
inline bool FreshMove(const Action& a,Id now){return a.move&&a.at&&now>=a.at&&now-a.at<=guest_combat::ActionFreshMs;}
inline bool MeleeType(Ptr type,Ptr game,std::uint32_t attack,float amount){
    return type==game+guest_combat::HitEvent2&&attack==1&&std::isfinite(amount)&&amount>0&&amount<=hits::MaxAmount;
}
inline bool Finishing(Ptr caller,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d){
    return caller==guest_combat::FinisherReturn&&!a&&!b&&c==1&&!d;
}
struct Watch{Ptr component{};bool ours{},conflict{};Ptr event{},body{};native::Handle source{};};
inline std::mutex watchesLock;
inline std::array<Watch*,16> watches{};
inline std::atomic<unsigned> watched{};
// A dispatch with no attributable victim still owns its fiber until stock returns.
// Its empty watch masks an enclosing contact and prevents a nested finisher claim.
inline enemy_wound_fiber::Slot<Watch> contactWatch;
inline void Begin(Watch& check,Watch* parent){
    if(!check.component)return;
    std::lock_guard guard(watchesLock);
    for(auto* other:watches)if(other&&other->component==check.component){
        other->conflict=true;
        if(other!=parent)check.conflict=true;
    }
    for(auto& slot:watches)if(!slot){slot=&check;++watched;return;}
    check.conflict=true;
}
inline void Note(Ptr component){
    if(!component||!watched.load(std::memory_order_relaxed))return;
    std::lock_guard guard(watchesLock);
    auto* current=contactWatch.Get();
    for(auto* w:watches)if(w&&w->component==component){
        if(w==current&&guest_combat::issuingComponent!=component)w->ours=true;
        else w->conflict=true;
    }
}
inline bool End(Watch& check){
    if(!check.component)return false;
    std::lock_guard guard(watchesLock);
    for(auto& slot:watches)if(slot==&check){slot=nullptr;--watched;return check.ours&&!check.conflict;}
    return false;
}
struct Proof{
    Action action{};Watch watch{};Watch* parent{};clicker_reaction::Sample reaction{};
    wd::Input input{};
    unsigned zone{UINT32_MAX};float before{};bool blade{},fists{},audio{true};hits::Cause cause{};hits::HostContact contact{};
};
template<class Validate> inline void StartChecked(Proof& f,const Action& a,Ptr expected,Id now,Ptr image,Validate valid){
    f.parent=contactWatch.Get();
    if(!valid(a,now,true))return;
    const auto actor=native::Resolve(a.victim.handle);Ptr component{};
    if(!native::Read(actor+0x610,component)||!component||(expected&&component!=expected)||guest_combat::issuingComponent==component)return;
    f.action=a;f.watch.component=component;
    if(clicker_reaction::Eligible(a.key.spawner,clicker_reaction::Bullet(f.cause)&&player_shot_surface::Firearm(f.contact.weapon))||(melee_trace::memory.load()&&enemy_animation::Family(actor)==1)){
        f.reaction.body=actor;f.reaction.fiber=reinterpret_cast<Ptr>(GetCurrentFiber());
    }
    Begin(f.watch,f.parent);contactWatch.Set(&f.watch);
    Ptr checked{};
    if(!guest_combat::ReadHealth(image,a.victim,actor,component,checked,f.before))f.before=0;
}
inline void Start(Proof& f,const Action& a,Ptr expected,Id now){StartChecked(f,a,expected,now,native::game,Current);}
template<class Validate> inline void FinishChecked(Proof& f,Id now,Ptr image,Validate valid,hits::Channel& stream){
    if(!f.watch.component)return;
    const auto& a=f.action;const auto victim=native::Resolve(a.victim.handle);
    Ptr checked{};float after{};
    const bool measured=f.before>0&&guest_combat::ReadHealth(image,a.victim,victim,f.watch.component,checked,after)&&
                        std::isfinite(after)&&after>=0&&after<f.before;
    contactWatch.Set(f.parent);
    if(!End(f.watch)||!measured||!valid(a,now,false))return;
    Id wound{};
    if(f.contact){
        const auto& l=a.link;
        const hits::Scope scope{l.hostBoot,l.joinBoot,l.run,l.encounter};
        const hits::Target target{a.key.spawner,a.key.occurrence,a.peer,a.victim.id};
        const auto serial=stream.QueueHostWound(scope,target,f.cause,{f.before,after},f.contact,now);
        wound=serial;
        if(!a.firearm)obs::Note(obs::Contact,"host wound","wound actor actorGeneration victim generation bodyTag eventTag move weapon beforeBits afterBits admitted",
            {serial,a.player.id,a.player.handle.generation,a.victim.id,a.victim.handle.generation,obs::Tag(victim),
             obs::Tag(f.watch.event),a.move,f.contact.weapon,f.before,after,f.audio});
        if(a.firearm||f.cause==hits::Cause::MeasuredMelee)
            shield_trace::Mark(shield_trace::Contact,a.victim,now,a.firearm?1:2,serial,f.before,after);
        if(a.firearm)gunshot_trace::Bind(victim,scope,target,serial,{f.before,after});
        if(serial&&victim&&f.reaction.body==victim&&melee_trace::memory.load())
            wound_observation::journal.Record({scope,target,serial,true},victim,a.victim.handle.slot,a.victim.handle.generation,f.reaction,now);
        if(serial&&after>0&&f.reaction.body==victim&&clicker_reaction::Eligible(a.key.spawner,clicker_reaction::Bullet(f.cause)&&player_shot_surface::Firearm(f.contact.weapon)))
            clicker_reaction::ledger.Wound({scope,target,serial,true},true,a.victim.handle.slot,a.victim.handle.generation,
                                          victim,f.reaction,f.zone,now,clicker_reaction::Bullet(f.cause),!infected_archetype::Clicker(a.key.spawner),false,f.input);
    }
    if(!a.firearm)history_log::Keep(history_log::Action,"measured hit",
        "hostBoot guestBoot run encounter wound eventTag now actor actorGeneration victim victimGeneration bodyTag move spawner ordinal weapon beforeBits afterBits audio",
        {a.link.hostBoot,a.link.joinBoot,a.link.run,a.link.encounter,wound,obs::Tag(f.watch.event),now,
         a.player.id,a.player.handle.generation,a.victim.id,a.victim.handle.generation,obs::Tag(victim),a.move,
         a.key.spawner,a.key.occurrence,f.contact.weapon,f.before,after,f.audio});
    if(f.audio)r15_audio::MeleeDebit(native::Resolve(a.player.handle),victim,a.key.spawner,a.key.occurrence,f.before,after,f.blade,now,a.move,f.fists,0,wound);
}
inline void Finish(Proof& f,Id now){FinishChecked(f,now,native::game,Current,host_wounds::channel);}
inline Action Lookup(Actor player,Actor victim,Id now){
    Action a{};a.player=player;a.victim=victim;
    const auto view=enemies::FindLocal(victim.id);
    a.link=enemies::CurrentLink();a.key=view.key;a.peer=view.peerId;
    const auto move=Published();
    if(move.key==a.key&&move.peer==a.peer&&move.link.Same(a.link)&&move.player==a.player&&move.victim==a.victim&&FreshMove(move,now))a.move=move.move;
    return a;
}
template<class LookupAction,class Validate>
inline bool Event(Proof& proof,Ptr event,Ptr victim,Id now,Ptr image,native::Handle seat,bool response,LookupAction lookup,Validate valid){
    Ptr type{};std::uint32_t attack{};float amount{};Id weapon{};native::Handle source{};
    const auto cause=guest_combat::NativeCause(image,event,response);
    if(!hits::Measured(cause)||!native::Read(event,type)||!native::Read(event+0x18,attack)||!native::Read(event+0x40,amount)||
       !native::Read(event+0x20,weapon)||!native::Read(event+8,source))return false;
    source.reserved=0;
    if(!seat.slot)return false;
    const bool firearm=clicker_reaction::Bullet(cause)&&player_shot_surface::Firearm(weapon);
    if(firearm){
        const auto physical=enemy_wound_actor::ResolveHandle(reinterpret_cast<Ptr>(&seat));
        if(!physical||enemy_wound_actor::ResolveHandle(event+8)!=physical)return false;
        source={physical.entry,physical.generation,0};
    }else if(source!=seat)return false;
    const auto player=guest_combat::Identify(native::Resolve(source)),target=guest_combat::Identify(victim);
    if(!player.id||player.handle!=source||!target.id||player.id==target.id)return false;
    if(auto* current=contactWatch.Get();current&&current->component&&current->event==event&&current->body==victim&&current->source==source){
        if(!firearm)obs::Note(obs::Contact,"nested response","eventTag bodyTag response weapon",{obs::Tag(event),obs::Tag(victim),response,weapon});
        if(response)Note(current->component);
        return true;
    }
    proof.audio=!response&&MeleeType(type,image,attack,amount);
    if(!firearm)obs::Note(obs::Contact,"host admission","eventTag actor victim generation bodyTag response event2 attack amountBits weapon admitted",
        {obs::Tag(event),player.id,target.id,target.handle.generation,obs::Tag(victim),response,type==image+guest_combat::HitEvent2,
         attack,amount,weapon,proof.audio});
    proof.cause=cause;proof.contact={weapon,amount};
    if(!proof.contact){proof.contact={};if(!proof.audio)return false;}
    proof.blade=weapon==nr_contact::Switchblade;proof.fists=weapon==nr_contact::AbbyFists;
    proof.watch.event=event;proof.watch.body=victim;proof.watch.source=source;
    auto action=lookup(player,target,now);action.firearm=firearm;
    StartChecked(proof,action,0,now,image,valid);
    if(proof.watch.component&&cause==hits::Cause::MeasuredMelee)shield_trace::Mark(shield_trace::Contact,target,now,4);
    if(proof.watch.component&&clicker_reaction::Bullet(cause)){
        const auto responseHit=guest_combat::ReadNpcBullet(event);
        proof.input=wd::BulletInput(responseHit.impact,amount);
        proof.input.weapon=weapon;
        if(responseHit.point)guest_combat::LocateWound(proof.reaction,target,victim,*responseHit.point);
        if(responseHit.kind&&*responseHit.kind==1&&responseHit.zone)proof.zone=*responseHit.zone;
    }
    // Some NPC responses change HP internally. A genuine response with this
    // owner is an eligible writer, but it must still produce a measured loss.
    if(response&&proof.watch.component)Note(proof.watch.component);
    return false;
}
inline void InvalidateResponse(Ptr body){
    if(!watched.load(std::memory_order_relaxed))return;
    std::lock_guard guard(watchesLock);
    for(auto* w:watches)if(w&&w->body==body)w->conflict=true;
}
template<class Call,class LookupAction,class Validate,class Clock=decltype(&GetTickCount64)>
inline std::uint8_t Track(void* event,void* victim,Id now,bool response,Ptr image,native::Handle seat,
                          LookupAction lookup,Validate valid,hits::Channel& stream,Call original,Clock clock=GetTickCount64){
    const auto incoming=GetLastError();
    Proof proof{};const auto parent=contactWatch.Get();
    const bool sameContact=Event(proof,reinterpret_cast<Ptr>(event),reinterpret_cast<Ptr>(victim),now,image,seat,response,lookup,valid);
    if(sameContact){SetLastError(incoming);return original(event,victim);}
    if(!proof.watch.component){
        if(response)InvalidateResponse(reinterpret_cast<Ptr>(victim));
        contactWatch.Set(&proof.watch);
    }
    const auto previousVictim=r15_audio::SetContactVictim(proof.audio&&proof.watch.component?reinterpret_cast<Ptr>(victim):0);
    auto* priorWitness=clicker_reaction::observing.Get();
    Ptr replayComponent{};
    const auto body=reinterpret_cast<Ptr>(victim);
    const bool guestReplay=guest_combat::issuingComponent&&priorWitness&&priorWitness->body==body&&
        priorWitness->fiber==reinterpret_cast<Ptr>(GetCurrentFiber())&&native::Read(body+0x610,replayComponent)&&
        replayComponent==guest_combat::issuingComponent;
    clicker_reaction::observing.Set(proof.reaction.body?&proof.reaction:(guestReplay?priorWitness:nullptr));
    enemy_wound_surface::Source flesh{};
    if(proof.watch.component&&clicker_reaction::Bullet(proof.cause)&&player_shot_surface::Firearm(proof.contact.weapon))
    {
        const auto shooter=native::Resolve(proof.action.player.handle);
        flesh={shooter,body,proof.contact.weapon,0,0,0,false,gunshot_trace::Token(shooter,body,proof.contact.weapon)};
    }
    const auto* inherited=enemy_wound_surface::Current();
    Id mirroredWeapon{};
    const bool remoteContact=inherited&&inherited->peer&&inherited->victim==body&&guest_combat::issuingComponent&&
        native::Read(body+0x610,replayComponent)&&replayComponent==guest_combat::issuingComponent&&
        native::Read(reinterpret_cast<Ptr>(event)+0x20,mirroredWeapon)&&mirroredWeapon==inherited->weapon&&
        r15_audio::identity::Resolve(enemy_wound_actor::ResolveHandle(reinterpret_cast<Ptr>(event)+8))==inherited->shooter;
    const bool tracedLocal=inherited&&!inherited->peer&&inherited->trace&&inherited->victim==body&&
        gunshot_trace::Token(inherited->shooter,body,inherited->weapon)==inherited->trace;
    auto* previousBlood=enemy_wound_surface::Exchange(flesh.shooter?&flesh:((remoteContact||tracedLocal)?inherited:nullptr));
    std::uint8_t result{};DWORD outgoing{};bool returned{};
    __try{
        SetLastError(incoming);result=original(event,victim);outgoing=GetLastError();returned=true;
    }__finally{
        if(!returned&&proof.watch.component)End(proof.watch);
        enemy_wound_surface::Exchange(previousBlood);contactWatch.Set(parent);r15_audio::SetContactVictim(previousVictim);clicker_reaction::observing.Set(priorWitness);
    }
    FinishChecked(proof,clock(),image,valid,stream);
    SetLastError(outgoing);return result;
}
template<class Call> inline std::uint8_t Dispatch(void* event,void* victim,Id now,Call original,bool response=false){
    return Track(event,victim,now,response,native::game,native::Seat(0),Lookup,Current,host_wounds::channel,original);
}
template<class Call> inline void Health(Ptr component,Ptr caller,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d,float amount,Call original){
    const auto incoming=GetLastError();
    Proof proof{};
    if(!contactWatch.Get()&&Finishing(caller,a,b,c,d)&&std::isfinite(amount)&&amount>0&&!guest_combat::issuingComponent){
        const auto action=Published();const auto now=GetTickCount64();
        if(FreshMove(action,now))Start(proof,action,component,now);
    }
    const auto previousVictim=proof.watch.component?r15_audio::SetContactVictim(native::Resolve(proof.action.victim.handle)):0;
    Note(component);
    DWORD outgoing{};bool returned{};
    __try{SetLastError(incoming);original();outgoing=GetLastError();returned=true;}
    __finally{if(proof.watch.component){r15_audio::SetContactVictim(previousVictim);if(!returned){contactWatch.Set(proof.parent);End(proof.watch);}}}
    Finish(proof,GetTickCount64());SetLastError(outgoing);
}
} // namespace standalone::r15_host_audio
