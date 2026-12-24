#pragma once
#include "boss_infected.hpp"
#include "boss_schedule.hpp"
#include "wave_templates.hpp"
#include "lib/run-join/encounter-join/enemy_core.hpp"

namespace standalone::boss_infected {
using Book=encounter_join::EnemyBook;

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
