#pragma once
#include "enemy_motion_writers.hpp"
#include "rescue_alignment.hpp"

namespace standalone::infected_root {
namespace en=enemies;
namespace mem=native_join::native;
using Pose=en::RootPose;
using Id=enemy_motion::Id;

inline bool CanSubmit(const enemy_animation::Map& map,const Pose& pose){
    return root_write::Pose(root_write::Writer::EnemySetter,nr_enemy::pose::Finite(pose)&&std::isfinite(pose.position[3]),map.actor)&&
        root_write::Current(root_write::Writer::EnemySetter,map.actor&&mem::Resolve({map.handle,map.generation,0})==map.actor,map.actor);
}

template<class Read>
bool Select(Id actor,const void* argument,Pose& selected,enemy_motion::WriterCall& witness,enemy_animation::Map* chosen=nullptr){
    witness.disposition="inactive guest";
    if(!en::worldActive || enemy_animation::host || native_join::practiceProfile ||
       !enemy_animation::nativeCommands || !native_join::shared.actorAllowed)return false;
    witness.disposition="unmapped or unsupported";
    unsigned slot{};
    enemy_animation::Map map{};
    if(!enemy_animation::Find(actor,0,0,slot,map))return false;
    const auto kind=infected_archetype::registry.Find(map.spawner);
    if(!infected_archetype::OrdinaryRoot(kind))return false;
    auto& counts=enemy_motion::journal.infectedRoots[static_cast<unsigned>(kind)];
    struct LocalFrame {
        enemy_puppet::Counts& counts;
        Id scope,frame;
        const enemy_motion::WriterCall& call;
        ~LocalFrame(){counts.Note(enemy_puppet::Site::Setter,call.replaced?enemy_puppet::Decision::LocalCorrection:
            enemy_puppet::Decision::LocalStock,scope,frame);}
    } localFrame{counts.copyMotion,map.scope,en::OrdinaryFrame(),witness};
    ++counts.mapped;
    if(!en::RootLocatorEnabled(kind)){witness.disposition="disabled by configuration";return false;}
    const auto now=Read::Uptime(),frame=en::OrdinaryFrame();
    const auto link=en::channel.Raw();
    en::Track track{};
    if(!en::LookupTrack(map,now,track)||
       ordinary_locator::SelectRootSource(true,false,false,en::FreshRootPair(track,map,link,now))!=ordinary_locator::RootSource::HostPair){
        witness.disposition="no fresh host pair";++counts.noSource;return false;
    }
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
    witness.disposition="invalid binding or parent";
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
    witness.stockProposal=ordinary_transition::Position(selected.position);
    ++counts.measured;
    if(large)++counts.stockOver1m;
    if(away)++counts.stockAwayOver1m;
    const auto inspect=[&](Id at){
        witness.rootAction=en::OrdinaryRootOwner(track,map,at);
        ++counts.ownerReads[static_cast<unsigned>(witness.rootAction.reason)];
        if(!witness.rootAction.Allowed()){
            if(witness.rootAction.Unknown())++counts.unknownAction;
            else ++counts.localAction;
        }
        return witness.rootAction;
    };
    auto& history=en::rootHistory[track.rosterSlot];
    if(!TryAcquireSRWLockExclusive(&history.lock)){witness.disposition="history busy";++counts.busy;return false;}
    const en::ReleaseRoot release{&history.lock};
    const bool sameHistory=history.actor==map && history.key==track.key && history.ownership==track.ownership &&
        history.admission==track.admission;
    const auto initial=inspect(now);
    if(!initial.Allowed()){
        witness.disposition="owner retained stock";
        if(sameHistory)history.rootBlend={};
        return false;
    }
    if(!bound()){
        witness.rootAction={enemy_motion::RootAuthority::Unreadable};
        if(sameHistory)history.rootBlend={};
        ++counts.invalidBinding;return false;
    }
    auto budget=history.displayActor==map && history.displayKey==track.key?history.display:enemy_roots::OrdinaryDisplay{};
    // netsmooth.c hands off from what was displayed before the buffer took over.
    // Advance its blend once per render frame, within the ordinary writers' shared limit.
    auto blend=sameHistory?history.rootBlend:ordinary_locator::RootBlend{};
    auto target=host;
    target.position=blend.Target({displayed.position,displayed.rotation},{host.position,host.rotation},frame,now).position;
    const auto placed=budget.Select(displayed,target,frame,now,false,false,true);
    const auto at=Read::Uptime();
    en::Track live{};
    const auto route=en::channel.Raw();
    tw_player_root_commit::Parent again{};
    witness.disposition="changed before submission";
    if(!placed || frame!=en::OrdinaryFrame() || !link.Same(route) || !en::LookupTrack(map,at,live) ||
       live.key!=track.key || live.binding!=track.binding || live.ownership!=track.ownership ||
       live.admission!=track.admission || live.current.sequence!=track.current.sequence ||
       !en::FreshRootPair(live,map,route,at) || (sameHistory && !history.follow.AcceptsSource(track.current.capturedUs,at,true)) ||
       !en::worldActive || !native_join::shared.actorAllowed || native_join::practiceProfile ||
       !enemy_animation::nativeCommands || infected_archetype::registry.Find(map.spawner)!=kind ||
       !mem::Read(actor+0x100,again) || !tw_player_root_commit::SameParent(parent,again) || !bound()){
        witness.rootAction={enemy_motion::RootAuthority::Unreadable};
        if(sameHistory)history.rootBlend={};
        ++counts.changed;return false;
    }
    if(inspect(at)!=initial){
        witness.disposition="owner changed before submission";
        ++counts.changed;
        if(sameHistory)history.rootBlend={};
        return false;
    }
    const bool replace=enemy_roots::Distance(selected,*placed)>.001f;
    if(replace&&!counts.CountReplacement(map.scope,frame,initial,[&]{return en::scopeVersion==map.scope&&en::OrdinaryFrame()==frame;})){
        witness.rootAction={enemy_motion::RootAuthority::Unreadable};++counts.changed;return false;
    }
    if((!sameHistory||!history.rootBlend.Recent(frame,now))&&blend.largeEntrance)++counts.largeBufferedEntrances;
    history.Select(live,map,at);
    history.display=budget;
    history.rootBlend=blend;
    if(!replace){witness.disposition="stock already matched";return false;}
    witness.disposition="replaced translation";
    witness.replaced=true;
    std::copy_n(placed->position.begin(),3,selected.position.begin());
    if(chosen)*chosen=map;
    ++counts.replaced;
    if(away)++counts.replacedAwayOver1m;
    return true;
}

template<class Read=motion_writes::NativeRead,class Stock>
Id Submit(Id actor,Id caller,const void* argument,Stock stock){
    using motion_writes::Input;
    auto submit=[&](Id who,const void* pose){
        if(rescue_alignment::journal.Match(who)){
            rescue_alignment::ErrorGuard preserve;
            Pose read{};
            if(pose&&mem::Read(reinterpret_cast<Id>(pose),read))
                rescue_alignment::Value(pose==argument?"stock local setter":"infected override",who,read,true,0,0,caller-mem::game);
        }
        return stock(who,pose);
    };
    if(caller!=mem::game+retail::motion_writer::RootLocalPoseReturn)
        return motion_writes::AroundBody<Read>(actor,Input::Local,"local pose",caller,reinterpret_cast<Id>(argument),
            [&]{return submit(actor,argument);});
    const auto error=GetLastError();
    motion_writes::Probe<Read> probe;
    if(motion_writes::WatchingBody(actor))
        probe.Begin(actor,Input::Local,"local pose",caller,reinterpret_cast<Id>(argument),true);
    alignas(16) Pose selected{};
    unsigned slot{};
    enemy_animation::Map map{};
    en::host_root::Body bound{};
    if(en::host_root::ForActor(actor,bound,map)){
        Id result{};DWORD after{};
        const bool wrote=map.actor&&en::host_root::Drive(bound,map,host_motion::Site::Setter,Read::Uptime(),
            [&](const Pose& host,const auto& current){
                if(!argument||!mem::Read(reinterpret_cast<Id>(argument),selected)||!current())return false;
                en::host_root::Proposal(bound,selected);
                probe.call.stockProposal=ordinary_transition::Position(selected.position);
                std::copy_n(host.position.begin(),3,selected.position.begin());selected.rotation=host.rotation;
                probe.call.submitted=ordinary_transition::Position(selected.position);probe.call.replaced=true;
                if(!current()||!CanSubmit(map,selected))return false;
                SetLastError(error);result=submit(actor,&selected);after=GetLastError();return true;
            });
        if(wrote||!bound.human||host_timing::humanAllStates.load()){
            probe.call.disposition=wrote?"host body setter":"native body setter";
            if(!wrote){SetLastError(error);result=submit(actor,argument);after=GetLastError();}
            probe.End();SetLastError(after);return result;
        }
    }
    if(argument&&enemy_animation::Family(actor)==2&&enemy_animation::Find(actor,0,0,slot,map)&&
       mem::Read(reinterpret_cast<Id>(argument),selected)){
        Pose target{};
        const auto now=Read::Uptime();
        // A world callback may arrive after this frame's final matrix. Run the
        // same presenter decision here while the proposed local pose can still be replaced.
        if(!enemy_animation::host&&en::human_root::NeedsDecision(map,en::OrdinaryFrame(),now))
            en::PresentRoot(map,nullptr,now,nullptr,nullptr,&selected);
        if(en::human_root::Take(map,target,now)){
            probe.call.stockProposal=ordinary_transition::Position(selected.position);
            human_root_rules::Apply(selected,target);
            probe.call.submitted=ordinary_transition::Position(selected.position);
            probe.call.humanOrigin="authorized human correction";probe.call.replaced=true;
            probe.call.disposition="authorized human correction";
            const auto* outgoing=CanSubmit(map,selected)?static_cast<const void*>(&selected):argument;
            SetLastError(error);const auto result=submit(actor,outgoing);const auto after=GetLastError();
            probe.End();SetLastError(after);return result;
        }
    }
    const auto puppetKind=en::copyMotion.load(std::memory_order_relaxed)==ordinary_locator::CopyMotion::Puppet&&
        !enemy_animation::host&&!native_join::practiceProfile&&enemy_animation::Find(actor,0,0,slot,map)?
        infected_archetype::registry.Find(map.spawner):infected_archetype::Kind::Unknown;
    if(en::PuppetKind(puppetKind)){
        using namespace enemy_puppet;
        Id result{};
        DWORD after{};
        const auto decision=en::DrivePuppet(map,puppetKind,Site::Setter,Read::Uptime(),Read::Uptime,
            [&](const Pose& pose,const auto& current){
                if(!argument||!mem::Read(reinterpret_cast<Id>(argument),selected)||!nr_enemy::pose::Finite(selected))return false;
                const auto stockXYZ=ordinary_transition::Position(selected.position);
                probe.call.stockProposal=stockXYZ;
                const bool replaced=enemy_roots::Distance(selected,pose)>.001f;
                std::copy_n(pose.position.begin(),3,selected.position.begin());
                selected.rotation=pose.rotation;
                if(!current())return false;
                auto& counts=enemy_motion::journal.infectedRoots[static_cast<unsigned>(puppetKind)];
                const auto frame=en::OrdinaryFrame();
                if(replaced&&!counts.CountReplacement(map.scope,frame,probe.call.rootAction,[&]{
                    return map.scope==en::scopeVersion.load()&&frame==en::OrdinaryFrame();
                }))return false;
                if(replaced)++counts.replaced;
                probe.call.submitted=ordinary_transition::Position(pose.position);
                probe.call.replaced=replaced;
                SetLastError(error);
                if(!CanSubmit(map,selected))return false;
                result=submit(actor,&selected);
                after=GetLastError();
                return true;
            },&probe.call);
        if(probe.call.setterState)probe.call.setterState->owner=probe.call.rootAction;
        if(!Driven(decision)){
            SetLastError(error);result=submit(actor,argument);after=GetLastError();
        }
        probe.End();SetLastError(after);return result;
    }
    const bool replaced=Select<Read>(actor,argument,selected,probe.call,&map);
    if(replaced){
        probe.call.submitted=ordinary_transition::Position(selected.position);
    }
    if(probe.call.setterState){
        const auto decision=probe.call.rootAction;
        probe.call.setterState->owner=decision.reason!=enemy_motion::RootAuthority::Unobserved?decision:
            en::SampleRootState(probe.call.actor,Read::Uptime(),false,true).owner;
    }
    if(replaced&&CanSubmit(map,selected))argument=&selected;
    SetLastError(error);
    const auto result=submit(actor,argument);
    const auto after=GetLastError();
    probe.End();
    SetLastError(after);
    return result;
}
}
