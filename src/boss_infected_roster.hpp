#pragma once
#include "boss_infected.hpp"
#include "boss_schedule.hpp"
#include "wave_templates.hpp"
#include "lib/run-join/encounter-join/enemy_core.hpp"

namespace standalone::boss_infected {
using Book=encounter_join::EnemyBook;

// Both the optional host setter readback and the guest's absolute update
// must name the same enrolled pair. A phase message is never an HP receipt.
inline Id ScriptHealth(boss_schedule::State& s,Book& roster,const nr_enemy::Key& key,
                       encounter_join::MeleeBody body,std::span<const Id> a,Id now){
    namespace bs=boss_schedule;
    if(a.size()<5)return 0;
    const auto op=bs::Operation(a[2]);
    const auto id=a[3];
    if(s.sub!=boss_rooms::Rat||(id!=boss_rooms::Main&&id!=boss_rooms::Detached))return 0;
    auto& track=id==boss_rooms::Main?s.main:s.detached;
    const bool effect=op==bs::OfferHealth&&a.size()==7&&a[5]==1;
    if(effect&&track.events<=UINT16_MAX){
        ++track.events;track.damage=a[6];
        if(s.host){track.book=key.book;track.generation=body.generation;}
    }
    const auto original=op==bs::Share?a[4]:0;
    if(!s.healthPairs||!s.Ready(now)||!s.local.phase||key.run!=s.room.run||key.encounter!=s.room.encounter||
       key.id!=id||!body.generation||!body.slot)return original;
    const auto real=[](Id word){return std::bit_cast<float>(std::uint32_t(word));};
    if(op==bs::PublishHealth){
        if(!s.host||a.size()!=7||track.book!=key.book||track.generation!=body.generation||
           !track.events||track.events>UINT16_MAX||track.damage>UINT16_MAX||
           !a[5]||a[5]>0x1000000||!a[6]||a[6]>a[5])return 0;
        Book::Parameters p{{std::uint32_t(a[5]),std::uint16_t(track.events),std::uint16_t(track.damage)},float(a[6])};
        return roster.ScriptParameters(key,body,s.room.host,s.room.guest,now,true,p)==p;
    }
    if(s.host)return 0;
    const auto p=roster.ScriptParameters(key,body,s.room.host,s.room.guest,now);
    const auto& stamp=p.stamp;
    if(!stamp.revision)return original;
    if(op==bs::Share){
        // The current-only poll can already have crossed the local cutoff.
        if(id==boss_rooms::Main)return 0;
        return stamp.revision>track.events?1:a[4];
    }
    if(op==bs::OfferHealth&&a.size()==7){
        track.offered=0;
        if(effect&&(stamp.revision!=track.events||stamp.damage!=a[6]))return 0;
        if(stamp.revision<=track.applied)return effect?bs::AlreadyApplied:0;
        track.offered=stamp.revision;track.maximum=stamp.maximum;track.book=key.book;track.generation=body.generation;
        return stamp.maximum;
    }
    if(op!=bs::TakeHealth||a.size()!=7||stamp.revision!=track.offered||stamp.maximum!=track.maximum||
       track.book!=key.book||track.generation!=body.generation||stamp.revision<=track.applied||
       !std::isfinite(real(a[5]))||!std::isfinite(real(a[6]))||real(a[5])<=0||real(a[6])<=0)return 0;
    track.applied=stamp.revision;track.offered=0;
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
