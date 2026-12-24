#pragma once
#include "boss_infected.hpp"
#include "boss_schedule.hpp"
#include "wave_templates.hpp"
#include "lib/run-join/encounter-join/enemy_core.hpp"

namespace standalone::boss_infected {
using Book=encounter_join::EnemyBook;

// The script re-resolves the same living body on both sides of each native
// read. Host effects and periodic snapshots use the same signed roster row.
inline Id ScriptHealth(boss_schedule::State& s,Book& roster,const nr_enemy::Key& key,
                       encounter_join::MeleeBody body,std::span<const Id> a,Id now){
    namespace bs=boss_schedule;
    if(a.size()!=7||s.sub!=boss_rooms::Rat)return 0;
    const auto op=bs::Operation(a[2]);
    const auto id=a[3];
    const auto original=op==bs::Share?a[4]:0;
    const bool main=id==boss_rooms::Main;
    if((!main&&id!=boss_rooms::Detached)||!s.local.phase)return original;
    auto& track=main?s.main:s.detached;
    const bool effect=op==bs::OfferHealth&&a[5]==bs::LocalEffect;
    // Only the host can declare the end of sharing. The guest can enter
    // the local reset during a gap, even when it makes no health write.
    if(s.host&&effect&&main)s.local.phase=2;
    if(op==bs::OfferHealth){track.offered=0;track.sampling=track.localEffect=false;}
    if(!s.healthPairs||!s.Ready(now)||key.run!=s.room.run||key.encounter!=s.room.encounter||
       key.id!=id||!body.generation||!body.slot)return original;
    const bool same=track.book==key.book&&track.generation==body.generation&&track.handle==body.slot;
    const auto bind=[&]{track.book=key.book;track.generation=body.generation;track.handle=body.slot;};
    const auto real=[](Id word){return std::bit_cast<float>(std::uint32_t(word));};
    const auto source=real(a[6]);
    if(s.host){
        const auto phase=s.local.phase;
        if(op==bs::OfferHealth){
            if(!effect&&a[5]!=bs::FightUpdate)return 0;
            if(effect&&main!=(phase==2))return 0;
            if(!effect){
                if(track.sampleAt&&now-track.sampleAt<100)return 0;
                track.sampleAt=now;
                if(!roster.ScriptParameters(key,body,s.room.host,s.room.guest,now,true).serial)return 0;
            }
            if(phase!=track.phase){
                track.issued=0;track.phase=phase;track.sourceHp=0;
            }
            bind();track.localEffect=effect;track.sampling=!effect;
            if(effect)track.callbackHp=source;
            // Ask the fight script for a readback only. TakeHealth on the
            // host always returns zero and can never run the guest setter.
            return effect?0:1;
        }
        const bool sample=op==bs::TakeHealth&&track.sampling;
        if(!same||phase!=track.phase||(!sample&&(op!=bs::PublishHealth||!track.localEffect)))return 0;
        track.localEffect=track.sampling=false;
        if(!sample&&(!a[5]||a[5]>0x1000000||!a[6]||a[6]>a[5]))return 0;
        const float maximum=sample?real(a[5]):float(a[5]);
        const float hp=sample?real(a[6]):float(a[6]);
        if(!(maximum>=1&&maximum<=0x1000000&&hp>=1&&hp<=maximum)||
           maximum!=float(std::uint32_t(maximum))||hp!=float(std::uint32_t(hp)))return 0;
        const auto step=track.issued+unsigned(!sample||!track.issued);
        if(step>UINT16_MAX||(!sample&&!main&&!(track.callbackHp>0)))return 0;
        const auto witness=sample?track.sourceHp:track.callbackHp;
        Book::Parameters p{{std::uint32_t(maximum),std::uint16_t(step),phase,witness},hp};
        if(roster.ScriptParameters(key,body,s.room.host,s.room.guest,now,true,p)!=p)return 0;
        track.issued=step;track.sourceHp=witness;
        return !sample;
    }
    // A predicted setter has no authority over any present or future row.
    if(op==bs::PublishHealth)return 0;
    const auto p=roster.ScriptParameters(key,body,s.room.host,s.room.guest,now);
    if(!p.serial)return original;
    const auto& stamp=p.stamp;
    // Either authenticated channel can end sharing. Never let a late active
    // row cross a reset, even while the other body's row is still in flight.
    if(stamp.phase==2)s.hostPlan.phase=2;
    const auto phase=s.hostPlan.phase;
    const bool valid=stamp.phase==phase&&stamp.sequence&&
        (phase>track.phase||(phase==track.phase&&stamp.sequence>=track.applied));
    // The main body's HP falls across successive attacks during the split.
    // This evidence only suppresses prediction for callbacks already covered
    // by the host. It never decides whether an incoming row is acceptable.
    const bool covered=valid&&phase==1&&stamp.sourceHp>0&&source>=stamp.sourceHp;
    if(op==bs::Share){
        if(phase==2)return 0;
        if(main)return bs::Wait; // Do not reset a paired main on a prediction.
        if(covered&&source!=track.callbackHp)return 1;
        return original;
    }
    if(op==bs::OfferHealth){
        if(effect&&main&&phase==2)s.local.phase=2;
        if(effect&&!main){
            track.callbackHp=source;
            if(phase==2)return bs::AlreadyApplied;
        }
        if(!valid||p.serial<=track.serial){
            // The inactive action can also run independently of the attack.
            // Skip a predicted reset without marking any host step as taken.
            if(effect&&(covered||(main&&(phase!=2||track.phase==2))))return bs::AlreadyApplied;
            return 0;
        }
        // Catch up an earlier hit before *both* original scaled comparisons.
        // A result covering this callback belongs at the effect instead.
        if(a[5]==bs::PriorHit&&phase==1&&covered)return 0;
        track.offered=p.serial;bind();
        return stamp.maximum;
    }
    if(op!=bs::TakeHealth||!same||!valid||p.serial!=track.offered||
       !std::isfinite(real(a[5]))||!std::isfinite(source)||real(a[5])<=0||source<=0)return 0;
    track.phase=phase;track.applied=stamp.sequence;track.serial=p.serial;track.offered=0;
    if(real(a[5])==float(stamp.maximum)&&source==p.hp)return bs::AlreadyApplied;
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
