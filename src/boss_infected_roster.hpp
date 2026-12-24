#pragma once
#include "boss_infected.hpp"
#include "boss_schedule.hpp"
#include "wave_templates.hpp"
#include "lib/run-join/encounter-join/enemy_core.hpp"

namespace standalone::boss_infected {
using Book=encounter_join::EnemyBook;

// The host numbers attack callbacks before the original effect. A confirmed
// local fallback occupies the next guest step even if delivery is unavailable.
// The independent fight update can consume newer results without a local hit.
inline Id ScriptHealth(boss_schedule::State& s,Book& roster,const nr_enemy::Key& key,
                       encounter_join::MeleeBody body,std::span<const Id> a,Id now){
    namespace bs=boss_schedule;
    if(a.size()<5||s.sub!=boss_rooms::Rat)return 0;
    const auto op=bs::Operation(a[2]);
    const auto id=a[3];
    const bool reset=id==boss_rooms::Main;
    if(!reset&&id!=boss_rooms::Detached)return 0;
    const unsigned phase=reset?2u:1u;
    const auto original=op==bs::Share?a[4]:0;
    if(!s.local.phase||(op!=bs::Share&&a.size()!=7))return original;
    auto& track=reset?s.main:s.detached;
    const auto real=[](Id word){return std::bit_cast<float>(std::uint32_t(word));};
    const bool effect=op==bs::OfferHealth&&a[5]==bs::LocalEffect;
    const float source=a.size()==7?real(a[6]):0.f;
    if(effect&&reset)s.local.phase=2;
    // Either side ending sharing retires all detached offers, including
    // one waiting for a second actor check. No schedule alone sets HP.
    const auto activePhase=s.host?s.local.phase:(std::max)(s.local.phase,s.hostPlan.phase);
    if(phase!=activePhase)return original;
    if(op==bs::OfferHealth){
        track.offered=0;
        track.localEffect=effect;
        if(s.host&&effect){
            if(track.issued<=UINT16_MAX)++track.issued;
            track.book=key.book;track.generation=body.generation;track.handle=body.slot;
            track.sourceHp=source;
        }
    }
    if(!s.host&&op==bs::PublishHealth){
        // Only the original setter reaches this confirmed readback. A
        // current-only reset that skipped the setter leaves its step open.
        if(track.localEffect&&track.applied<=UINT16_MAX)++track.applied;
        track.localEffect=track.echo=false;track.offered=0;
        return 0;
    }
    if(!s.healthPairs||!s.Ready(now)||key.run!=s.room.run||key.encounter!=s.room.encounter||
       key.id!=id||!body.generation||!body.slot)return original;
    const bool same=track.book==key.book&&track.generation==body.generation&&track.handle==body.slot;
    if(s.host){
        if(op!=bs::PublishHealth||!track.localEffect||!same||!track.issued||track.issued>UINT16_MAX||
           !a[5]||a[5]>0x1000000||!a[6]||a[6]>a[5])return 0;
        track.localEffect=false;
        Book::Parameters p{{std::uint32_t(a[5]),std::uint16_t(track.issued),phase,track.sourceHp},float(a[6])};
        return roster.ScriptParameters(key,body,s.room.host,s.room.guest,now,true,p)==p;
    }
    const auto p=roster.ScriptParameters(key,body,s.room.host,s.room.guest,now);
    const auto& stamp=p.stamp;
    const bool newer=stamp.phase==phase&&stamp.sequence>track.applied;
    if(op==bs::Share){
        if(reset)return newer||track.applied?0:original;
        // An early current-only correction may have crossed the cutoff.
        return newer||(same&&track.Delayed(source))?1:original;
    }
    if(op==bs::OfferHealth){
        // The script event itself has no network serial. Only an already
        // consumed host step can cover a late callback at that same main
        // body HP. A further hit advances from the consumed step.
        if(effect&&same&&track.Delayed(source)){
            track.localEffect=track.echo=false;
            return bs::AlreadyApplied;
        }
        if(!newer)return 0;
        // A host-only result can still be waiting when the next attack
        // arrives. Finish that step first if the main body has since lost HP.
        if(a[5]==bs::PriorHit&&!(source>0&&source<stamp.sourceHp))return 0;
        track.offered=stamp.sequence;track.maximum=stamp.maximum;
        track.offeredHp=p.hp;track.offeredSource=stamp.sourceHp;
        track.book=key.book;track.generation=body.generation;track.handle=body.slot;
        return stamp.maximum;
    }
    if(op!=bs::TakeHealth||!same||!newer||stamp.sequence!=track.offered||stamp.maximum!=track.maximum||
       p.hp!=track.offeredHp||stamp.sourceHp!=track.offeredSource||
       !std::isfinite(real(a[5]))||!std::isfinite(real(a[6]))||real(a[5])<=0||real(a[6])<=0)return 0;
    track.applied=stamp.sequence;track.offered=0;
    track.echo=!track.localEffect;track.sourceHp=stamp.sourceHp;track.localEffect=false;
    if(real(a[5])==float(stamp.maximum)&&real(a[6])==p.hp)return bs::AlreadyApplied;
    return Id(p.hp);
}

// Called only after resolving the physical actor again on the script thread.
// No new birth message, native spawn, placement or special death path.
inline const char* Admit(Book& roster,Room room,Row& row,Id now){
    const auto id=row.body.id;
    const auto generation=row.body.generation;
    const auto archetype=row.signature.archetype;
    const auto namedKey=NamedKey(room.sub,id,archetype,row.signature.npcClass,row.skeleton);
    const auto* exact=room.sub==Arcade?ArcadeRole(id):nullptr;
    if(!room.scope||!room.host||!room.guest||room.host==room.guest||
       !(SupportedRoom(room.node,room.sub)||(OrdinaryRoom(room.node,room.sub)&&room.attempt))||
       !room.run||!room.encounter||!id||!generation||!row.body.handle||!row.signature.npcClass||
       (!namedKey&&!exact)||wave_spawns::WaveTemplate(namedKey))return "unsupported identity";
    const auto* scripted=ExactRole(room.sub,id);
    if(scripted){
        if(!row.draw||row.ambiguous||!room.attempt||!row.faction||!row.playerFaction||row.faction==row.playerFaction)
            return "unverified scripted body";
        if(!row.registered&&!boss_schedule::channel.With([&](const auto& state){return state.Allows(room,id,now);}))
            return "waiting for boss schedule";
    }
    auto view=roster.Local(id);
    if(exact){
        if(!view.key||row.signature.npcClass!=0x2b9e658||view.key.spawner!=exact->source||
           (exact->identity==boss_rooms::Identity::Constructor?
            (view.key.occurrence||id!=view.key.spawner||
             (infected_archetype::FromActor(archetype)!=boss_rooms::Kind::Unknown&&
              infected_archetype::FromActor(archetype)!=exact->kind)):
            (!view.enrolledHandle||ScriptId(view.key.spawner,view.key.occurrence)!=id||
             infected_archetype::FromActor(archetype)!=exact->kind)))return "missing or different script return";
    }
    // Constructor lives and waves keep their existing enrollment, even on a later draw.
    if(boss_rooms::HasNames(room.sub,boss_rooms::Identity::HumanName)&&(row.constructor||(view.key&&!view.enrolledHandle)))return "existing constructor";
    if(!view.key){
        if(row.registered||row.constructor||row.registration!=Registration::Absent)return "constructor missing";
        if(room.sub==Rattler){
            if(!row.draw||row.ambiguous||row.signature.npcClass!=0x2b9e658)return "ambiguous draw";
            if(!row.verified||now<=row.verified||now-row.verified>500){
                row.verified=now;return "awaiting stable draw";
            }
        }
        const auto key=roster.OrderedKey(room.run,room.encounter,namedKey,0);
        if(!key.run||!roster.RecordSpawn(key,0,id,0,false,now,false,0,false,generation,false,row.body.handle))
            return "name conflict or roster full";
        view=roster.Local(id);
    }
    const auto& key=view.key;
    if(!key||key.run!=room.run||key.encounter!=room.encounter||key.id!=id||
       wave_spawns::WaveTemplate(key.spawner))return "not a scripted life";
    const auto life=roster.ScriptBody(key,generation,row.body.handle);
    if(!life.valid||view.killed)return "different or retired life";
    if(life.named?(exact||key.spawner!=namedKey||key.occurrence!=0):(!exact&&ScriptId(key.spawner,key.occurrence)!=id))
        return "script identity differs";
    row.named=life.named;row.spawner=key.spawner;row.occurrence=key.occurrence;
    if(!row.registered)row.registered=now;
    if(Family(room.sub)==1)infected_archetype::registry.Observe(room.scope,row.spawner,archetype,life.named&&SuperStalker(id),
        scripted?scripted->kind:infected_archetype::Kind::Unknown);
    row.hostLive=life.hostLive;row.hostDeath=life.hostDeath;
    row.peer=view.peerId;row.peerAlive=view.peerAlive;row.peerDead=view.peerKilled;
    row.paired=life.pairedAt;
    if(view.paired&&view.peerId!=id)return "peer identity differs";
    if(room.hosting||row.paired)return row.paired?"bound":"waiting for live peer";
    using enum Book::ScriptPair;
    switch(roster.BindScriptDeath(key,generation,row.named,room.host,room.guest,now,row.body.handle)){
    case Waiting:return "waiting for local poll or host";
    case Conflict:return "host history or local life differs";
    case NoLiveHost:return "no living host witness";
    case Bound:return "bound";
    case Recovered:row.recovered=now;row.paired=now;row.peerDead=true;return "late death bound";
    }
    return "unresolved";
}
}
