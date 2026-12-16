// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_death_camera.hpp"
#include "coop_revive_play.hpp"
#include "coop_revive_health.hpp"

namespace standalone::coop_death_native {
using namespace coop_death;
namespace mem=native_join::native;
using Actor=guest_combat::Actor;
using Script=bystander::clips::Script;
using Seats=coop_revive_play::Seats;
inline constexpr Id PlayerDied=encounter_start::Sid("player-died"),Displayed=encounter_start::Sid("game-over-displayed");
inline constexpr unsigned GetAnim=0x187c7b0;
inline thread_local bool notifying{};
inline std::atomic<Id> deathStarts{},notifications{},observerFinishes{},capturedBodies{},playedBodies{},playedInfected{},fallbacks{};
inline std::atomic<Id> ownerResultNotifications{},ownerResultFinishes{};
inline bool Verify(std::uintptr_t base){return coop_death_camera::Verify(base)&&bystander::clips::Verify(base);}
inline bool Install(std::uintptr_t base){return coop_death_camera::Install(base);}
inline bool Event(Id name,Id now){
    const auto mode=channel.Active();
    if(mode==Mode::Idle)return true;
    if(name==Displayed)return channel.Display(now);
    if(name==PlayerDied){
        if(mode==Mode::Owner||notifying){
            const auto p=channel.State();
            channel.Posted(p.key,now);
            if(mode==Mode::Owner&&!notifying)channel.OwnerReady();
            if(notifying){if(mode==Mode::Owner)++ownerResultNotifications;else ++notifications;}
        }
    }
    return true;
}
inline bool Broadcast(void* vm,Id event){
    Id result[2]{};
    notifying=true;
    const bool ok=nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(mem::game+encounter_start_pin::Send.rva),
                                           result,1,&event,vm);
    notifying=false;
    return ok;
}
struct Cast {Actor who{};std::uintptr_t object{};bool partner{};};
inline bool Current(const Cast& c,const Key& key){
    if(!c.object||!c.who.id||!c.who.Matches(c.object))return false;
    if(c.partner){
        coop_revive_health::CurrentCopy pair;
        if(!pair.Resolve()||pair.copy.actor!=c.who||pair.copy.body!=c.object||pair.proof->place.start!=key.run)return false;
        // A result can finish without a body. Never pose a replacement.
        const auto result=coop_revive::channel.PublishedResult();
        return result&&From(result->view)==key&&pair.Released()&&pair.Current();
    }
    return true;
}
inline bool ReadActor(const Script& api,const Cast& c,const Key& key,ActorFrame& f){
    native_join::Body b{};
    if(!Current(c,key)||!animation::ReadWorldBody(c.object,b)||!native_join::ValidBody(b))return false;
    std::copy_n(b.v.begin(),3,f.pose.position.begin());std::copy_n(b.v.begin()+4,4,f.pose.rotation.begin());
    const Id args[]{c.who.id,1};Id result[2]{};
    if(nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(mem::game+GetAnim),result,2,args,api.context)&&result[0]&&result[0]!=UINT64_MAX){
        const auto phase=api.CurrentPhase(c.who.id,result[0]);
        const float seconds=api.Seconds(c.who.id,result[0]);
        if(phase&&seconds>0){f.clip=result[0];f.phase=*phase;f.seconds=seconds;}
    }
    return Current(c,key)&&f.Valid();
}
inline bool OtherParticipant(const Cast& victim,const Key& key,bool host,Frame& f,const Script& api){
    const auto action=tw_player_paired::detail::Observe(mem::game,victim.object,true);
    if(action.state!=tw_player_paired::State::Paired)return false;
    for(const auto& r:action.rows){
        if(!r.id||r.id==victim.who.id||!r.process.live)continue;
        unsigned index{};enemy_animation::Map m;
        if(!enemy_animation::Find(r.process.live,0,0,index,m)||!m.peerId||m.id!=r.id||!m.spawner||
           m.scope!=enemies::scopeVersion.load()||m.generation!=r.process.generation)continue;
        const Cast attacker{guest_combat::Identify(m.actor),m.actor,false};
        if(!ReadActor(api,attacker,key,f.infected)||!enemy_animation::StillMapped(m,m.handle))return false;
        f.spawner=m.spawner;f.occurrence=m.occurrence;
        f.hostEnemy=host?m.id:m.peerId;f.guestEnemy=host?m.peerId:m.id;return true;
    }
    return false;
}
inline Cast Player(bool remote,const Key& key){
    const auto handle=mem::Seat(remote?1:0);const auto body=mem::Resolve(handle);
    const auto actor=guest_combat::Identify(body);
    Cast c{actor,body,remote};
    return actor.handle==handle&&Current(c,key)?c:Cast{};
}
inline void Capture(const Progress& p,void* vm,Id now){
    const auto victim=Player(false,p.key);if(!victim.object)return;
    Frame f;Script api{mem::game,vm};
    if(!ReadActor(api,victim,p.key,f.victim)||mem::Seat(0)!=victim.who.handle)return;
    f.body=true;f.attacker=OtherParticipant(victim,p.key,p.key.VictimHost(),f,api);
    if(mem::Seat(0)!=victim.who.handle||!Current(victim,p.key))return;
    channel.ObserveBodies(p.key,f,now);++capturedBodies;
}
inline bystander::Pose AsPose(const Pose& x){
    return {{x.position[0],x.position[1],x.position[2],1.f},x.rotation};
}
struct Track {Actor who{};Id clip{},lastAttempt{};float phase{};};
inline std::array<Track,2> tracks{};
inline Key lastScene{};
inline bool Apply(const Script& api,const Cast& subject,const ActorFrame& f,const Progress& p,Id now,Track& t){
    if(!Current(subject,p.key))return false;
    if(t.who!=subject.who)t={};
    t.who=subject.who;
    auto live=[&]{return Current(subject,p.key)&&channel.Active()==Mode::Observer;};
    bool playing=false;
    if(f.clip&&coop_revive_play::performers::Resident(subject.object,f.clip)>0){
        const auto measured=api.CurrentPhase(subject.who.id,f.clip);
        const float goal=std::min(1.f,f.phase+float((std::min<Id>)(now-p.received,125))/(1000.f*f.seconds));
        if(t.clip==f.clip&&measured&&std::abs(*measured-goal)<.085f)playing=true;
        else if(!t.lastAttempt||now-t.lastAttempt>=90||t.clip!=f.clip){
            t.lastAttempt=now;
            playing=api.PlayLayer(subject.who.id,f.clip,nullptr,goal,.025f,live);
            if(playing){t.clip=f.clip;t.phase=goal;}
        }
    }
    if(live())api.Place(subject.who.id,AsPose(f.pose));
    if(playing&&subject.partner)coop_revive_play::performers::drawing.store({subject.object,subject.who.handle.generation,now+180});
    return playing;
}
inline void Observe(const Progress& p,void* vm,Id now){
    if(!p.frame.body||!p.received||now<p.received||now-p.received>LeaseMs||p.displayed)return;
    const auto victim=Player(true,p.key);if(!victim.object)return;
    Script api{mem::game,vm};
    if(Apply(api,victim,p.frame.victim,p,now,tracks[0]))++playedBodies;
    if(!p.frame.attacker)return;
    unsigned slot{};enemy_animation::Map m;
    if(!enemy_animation::Find(0,p.frame.spawner,static_cast<std::uint16_t>(p.frame.occurrence),slot,m)||
       m.scope!=enemies::scopeVersion.load()||m.id!=(p.key.VictimHost()?p.frame.guestEnemy:p.frame.hostEnemy)||
       m.peerId!=(p.key.VictimHost()?p.frame.hostEnemy:p.frame.guestEnemy)||!enemy_animation::StillMapped(m,m.handle))return;
    Cast attacker{guest_combat::Identify(m.actor),m.actor,false};
    if(attacker.who.handle.generation==m.generation&&Apply(api,attacker,p.frame.infected,p,now,tracks[1]))++playedInfected;
}
inline void Tick(void* vm,const coop_revive::View& v,Id now){
    if(!vm||!r15_context::OwnsIdleFrame())return;
    const auto key=From(v);
    if(v.terminal&&key.Valid())channel.Begin(key,v.deathRoom.link.host,now);
    if(channel.Active()==Mode::Idle)return;
    auto p=channel.State();
    if(p.key!=lastScene){lastScene=p.key;tracks={};++deathStarts;}
    // Actual stock result callbacks can close the revive channel before the last camera/ack packet.
    // Never apply a stale actor or a delayed result to a new encounter or to the photo board.
    const auto place=actors::CurrentPlace(native_join::Scene::Encounter);
    const auto live=enemies::CurrentLink();
    const bool changed=(live.hostBoot&&live.hostBoot!=p.key.hostBoot)||(live.joinBoot&&live.joinBoot!=p.key.guestBoot)||
        (live.run&&live.run!=p.key.run)||(live.encounter&&live.encounter!=p.key.encounter);
    if(changed||now<p.began||now-p.began>=MaximumMs){channel.Retire();return;}
    if(mem::CurrentScene()!=native_join::Scene::Encounter||actors::departing||place.start&&place.start!=p.key.run){
        if(!p.displayed)channel.Retire();return;
    }
    if(p.displayed)return;
    if(p.mode==Mode::Owner){
        const bool dead=v.terminal&&key==p.key&&coop_revive_health::ReleaseTerminal(now,vm);
        if(dead)channel.OwnerReady();
        Capture(p,vm,now);
        // The stock kill can dispatch its events synchronously.
        p=channel.State();
        if(dead||!v.terminal||key!=p.key||!place.node||!place.sub||place.start!=key.run||
           live.hostBoot!=key.hostBoot||live.joinBoot!=key.guestBoot||live.run!=key.run||live.encounter!=key.encounter)return;
    }else Observe(p,vm,now);
    const auto step=NextResult(p,now);
    if(step==ResultStep::Wait||!channel.CanRetry(now))return;
    if(p.mode==Mode::Owner){
        // A failed native call can also mean unreadable or recycled seats.
        // Only present the fallback for the same, positively living victim.
        const auto current=coop_revive::channel.Inspect(now);
        const auto health=coop_revive_health::Snapshot(current);
        bool physicallyDead{};
        if(!current.terminal||From(current)!=p.key||!health.binding||health.binding!=current.binding||
           !coop_revive_health::SeatCurrent(health.physical,true)||
           !coop_revive_health::Dead(health.physical,physicallyDead)||physicallyDead)return;
    }
    channel.MarkRetry(now);
    if(step==ResultStep::Notify){
        if(p.mode==Mode::Observer&&(!p.frame.camera||!p.frame.body))++fallbacks;
        Broadcast(vm,PlayerDied);
    }else if(Broadcast(vm,Displayed)&&channel.State().displayed){
        if(p.mode==Mode::Owner)++ownerResultFinishes;else ++observerFinishes;
    }
}
inline std::string Status(){
    std::ostringstream o;o<<"{\"scenes\":"<<deathStarts<<",\"observerNotifications\":"<<notifications
        <<",\"ownerResultNotifications\":"<<ownerResultNotifications<<",\"ownerResultFinishes\":"<<ownerResultFinishes
        <<",\"observerFinishes\":"<<observerFinishes<<",\"ownerBodySamples\":"<<capturedBodies<<",\"observerBodyFrames\":"<<playedBodies
        <<",\"observerInfectedFrames\":"<<playedInfected<<",\"cameraCaptures\":"<<coop_death_camera::captured
        <<",\"cameraWrites\":"<<coop_death_camera::applied<<",\"lensWrites\":"<<coop_death_camera::lensApplied
        <<",\"fallbackStarts\":"<<fallbacks<<'}';return o.str();
}
}
