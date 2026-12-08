#pragma once
#include "enemy_motion_writers.hpp"

namespace standalone::stalker_root {
namespace en=enemies;
namespace mem=native_join::native;
using Pose=en::RootPose;
using Id=enemy_motion::Id;

inline bool Fresh(const en::Track& track,const enemy_animation::Map& map,const nr_enemy::Link& link,Id now){
    return track.key.run==link.run && track.key.encounter==link.encounter &&
        en::OrdinaryHostPair(track,map,link,now) && track.prior.age<=track.prior.received-track.boundAt &&
        track.current.age<=track.current.received-track.boundAt && (en::channel.PeerCapabilities()&nr_enemy::CapAuthority);
}

inline en::ClickerPerformer Owner(const en::Track& track,const enemy_animation::Map& map,Id now){
    using State=en::ClickerPerformer;
    if(r97_melee::Owns(map.scope,map.id,now) || paired_melee::channel.Protect(map,now) ||
       r97_melee::defense.MayOwn(map.actor) || r97_melee::visual.MayOwn(map.actor) || bystander::Enemy(map.actor))
        return State::Committed;
    const auto physical=en::readPhysicalAction.load();
    const auto navigation=en::readNavigationAction.load();
    if(!physical || !navigation)return State::Unknown;
    if(physical(map).attached)return State::Committed;
    const auto performer=en::OrdinaryPerformer(track,map);
    if(performer!=State::Free)return performer;
    const auto action=navigation(map.actor,map.id,map.generation,map.spawner);
    using Action=runner_guest_position::Action;
    if(action==Action::Unreadable)return State::Unknown;
    return action==Action::Chase?State::Free:State::Committed;
}

template<class Read>
bool Select(Id actor,const void* argument,Pose& selected){
    if(!en::worldActive || enemy_animation::host || native_join::practiceProfile ||
       !enemy_animation::nativeCommands || !native_join::shared.actorAllowed)return false;
    unsigned slot{};
    enemy_animation::Map map{};
    if(!enemy_animation::Find(actor,0,0,slot,map) || !infected_archetype::Stalker(map.spawner))return false;
    auto& counts=enemy_motion::journal.stalkerRoot;
    ++counts.mapped;
    const auto now=Read::Uptime(),frame=en::OrdinaryFrame();
    const auto link=en::channel.Raw();
    en::Track track{};
    if(!en::LookupTrack(map,now,track) || !Fresh(track,map,link,now)){++counts.noSource;return false;}
    const auto word=track.admission.Read();
    const auto bound=[&]{
        const auto view=en::book.TryTrialAt(track.rosterSlot);
        return view.key==track.key && view.paired && view.peerId==map.peerId && view.alive && view.peerAlive &&
            !view.friendly && !view.killed && !view.peerKilled &&
            (!track.admission.gate || (word && ordinary_binding::Gate::State(word)==ordinary_binding::Mode::Ready &&
                track.admission.Read()==word)) && enemy_animation::StillMapped(map,map.handle) &&
            enemy_animation::GuestControls(map,track.binding) &&
            enemy_death::retail::ReadBound(enemy_animation::game,actor,map.id,map.generation)==enemy_death::Life::Alive;
    };
    tw_player_root_commit::Parent parent{};
    tw_movement::Locator rig{};
    if(!argument || !frame || !mem::Read(reinterpret_cast<Id>(argument),selected) || !nr_enemy::pose::Finite(selected) ||
       !mem::Read(actor+0x100,parent) || !tw_player_root_commit::Unparented(parent) ||
       !animation::TraceSkeleton(actor,rig)){++counts.invalidBinding;return false;}
    const Pose displayed{{rig.position[0],rig.position[1],rig.position[2],1.f},rig.rotation};
    if(!nr_enemy::pose::Finite(displayed)){++counts.invalidBinding;return false;}
    const Pose host=runner_guest_position::ToPose(track.current.pose);
    const bool large=enemy_roots::Distance(selected,displayed)>1.f;
    const bool away=large && enemy_roots::Distance(selected,host)>enemy_roots::Distance(displayed,host)+.30f;
    ++counts.measured;
    if(large)++counts.stockOver1m;
    if(away)++counts.stockAwayOver1m;
    const auto free=[&](Id at){
        const auto state=Owner(track,map,at);
        if(state==en::ClickerPerformer::Free)return true;
        if(state==en::ClickerPerformer::Unknown)++counts.unknownAction;
        else ++counts.localAction;
        return false;
    };
    auto& history=en::rootHistory[track.rosterSlot];
    if(!TryAcquireSRWLockExclusive(&history.lock)){++counts.busy;return false;}
    const en::ReleaseRoot release{&history.lock};
    const bool sameHistory=history.actor==map && history.key==track.key && history.ownership==track.ownership &&
        history.admission==track.admission;
    if(!free(now)){
        if(sameHistory)history.stalkerRootFrame=0;
        return false;
    }
    if(!bound()){
        if(sameHistory)history.stalkerRootFrame=0;
        ++counts.invalidBinding;return false;
    }
    auto budget=history.displayActor==map && history.displayKey==track.key?history.display:enemy_roots::OrdinaryDisplay{};
    // netsmooth.c hands off from what was displayed before the buffer took over.
    // Advance its blend once per render frame, within the ordinary writers' shared limit.
    auto entrance=history.stalkerRootEntrance;
    const auto last=sameHistory?history.stalkerRootFrame:0;
    if(!last || frame<last || frame-last>1 || now<entrance.frameAt || now-entrance.frameAt>150)
        entrance.Stock(now);
    auto target=host;
    if(!entrance.buffered || frame!=last){
        const auto blend=entrance.Draw({displayed.position,displayed.rotation},{host.position,host.rotation},now);
        target.position=blend.position;
    }
    const auto placed=budget.Select(displayed,target,frame,now,false,false);
    const auto at=Read::Uptime();
    en::Track live{};
    const auto route=en::channel.Raw();
    tw_player_root_commit::Parent again{};
    if(!placed || frame!=en::OrdinaryFrame() || !link.Same(route) || !en::LookupTrack(map,at,live) ||
       live.key!=track.key || live.binding!=track.binding || live.ownership!=track.ownership ||
       live.admission!=track.admission || live.current.sequence!=track.current.sequence ||
       !Fresh(live,map,route,at) || (sameHistory && !history.follow.AcceptsSource(track.current.capturedUs,at,true)) ||
       !en::worldActive || !native_join::shared.actorAllowed || native_join::practiceProfile ||
       !enemy_animation::nativeCommands || !infected_archetype::Stalker(map.spawner) ||
       !mem::Read(actor+0x100,again) || !tw_player_root_commit::SameParent(parent,again) || !bound()){
        if(sameHistory)history.stalkerRootFrame=0;
        ++counts.changed;return false;
    }
    if(!free(at)){
        if(sameHistory)history.stalkerRootFrame=0;
        return false;
    }
    history.Select(live,map,at);
    history.display=budget;
    history.stalkerRootEntrance=entrance;
    history.stalkerRootFrame=frame;
    if(enemy_roots::Distance(selected,*placed)<=.001f)return false;
    std::copy_n(placed->position.begin(),3,selected.position.begin());
    ++counts.replaced;
    if(away)++counts.replacedAwayOver1m;
    return true;
}

template<class Read=motion_writes::NativeRead,class Stock>
Id Submit(Id actor,Id caller,const void* argument,Stock stock){
    using motion_writes::Input;
    if(caller!=mem::game+retail::motion_writer::RootLocalPoseReturn)
        return motion_writes::AroundBody<Read>(actor,Input::Local,"local pose",caller,reinterpret_cast<Id>(argument),
            [&]{return stock(actor,argument);});
    const auto error=GetLastError();
    motion_writes::Probe<Read> probe;
    if(motion_writes::WatchingBody(actor))
        probe.Begin(actor,Input::Local,"local pose",caller,reinterpret_cast<Id>(argument));
    alignas(16) Pose selected{};
    if(Select<Read>(actor,argument,selected)){
        argument=&selected;
        probe.call.submitted=ordinary_transition::Position(selected.position);
    }
    SetLastError(error);
    const auto result=stock(actor,argument);
    const auto after=GetLastError();
    probe.End();
    SetLastError(after);
    return result;
}
}
