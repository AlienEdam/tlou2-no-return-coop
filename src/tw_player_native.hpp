// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "animation_native.hpp"
#include "tw_player_inputs.hpp"
#include "tw_player_locator.hpp"
#include "tw_player_weapon.hpp"
#include "bystander_lease.hpp"

namespace standalone::tw_player_native {
using namespace animation;
struct PublicSession {std::uint64_t host{},guest{},ticket{},serial{};bool isHost{};};
inline std::atomic<std::shared_ptr<const PublicSession>> publicSession{};
inline bool PartnerGroundStill(std::uintptr_t peer,std::uint64_t now) noexcept {
    const auto session=publicSession.load(std::memory_order_acquire);
    const auto lease=publishedBinding.load(std::memory_order_acquire);
    if(!session||!lease||session->ticket!=lease->ticket||!session->serial||!native_join::shared.actorAllowed.load())return false;
    const auto witness=[&]{return tw_state::frames.FootMotionWitness(lease->ticket,lease->place,lease->look,now);};
    const auto epoch=witness();if(!epoch)return false;
    const auto seats=[&]{
        const auto local=mem::Resolve(lease->local);
        return local&&local!=peer&&mem::Seat(0)==lease->local&&mem::Seat(1)==lease->partner&&
               mem::Resolve(lease->partner)==peer&&ReplicaReady(peer,lease->look);
    };
    if(!lease->local.slot||!lease->partner.slot||lease->local==lease->partner||!seats()||r97_players::Held(peer,now))return false;
    const auto action=tw_player_paired::detail::Observe(mem::game,peer);
    tw_player_root_owner::Health alive{};
    return action.state==tw_player_paired::State::Ordinary&&!action.action.live&&
           tw_player_root_owner::HasLife(peer,alive)&&!r97_players::Held(peer,now)&&
           action==tw_player_paired::detail::Observe(mem::game,peer)&&
           session==publicSession.load()&&lease==publishedBinding.load()&&native_join::shared.actorAllowed.load()&&seats()&&witness()==epoch;
}
inline void TraceSession(bool paired,bool isHost,std::uint64_t host,std::uint64_t guest){
    // Only the network worker changes this pair. An attempt ID is local and is never exported.
    const auto last=publicSession.load();
    if(!paired||!host||!guest||host==guest){
        if(last){ground_motion::reader.store(nullptr);tw_player_root_owner::Session(0);publicSession.store({});}
        return;
    }
    if(last&&last->host==host&&last->guest==guest)return;
    std::lock_guard guard(native_join::shared.mutex);
    if(native_join::shared.flow.Paired()){
        tw_trace::tape.StartSession(host,guest,isHost);
        const auto ticket=native_join::shared.flow.Attempt();
        const auto serial=tw_player_root_owner::Session(ticket);
        publicSession.store(std::make_shared<const PublicSession>(PublicSession{host,guest,ticket,serial,isHost}));
        ground_motion::reader.store(&PartnerGroundStill,std::memory_order_release);
    }
}
inline tw_trace::Scope TraceScope(const std::shared_ptr<const PublicSession>& session,const Lease& lease,const tw_state::Identity& owner){
    if(!session||session->ticket!=lease.ticket)return {};
    return {session->host,session->guest,owner.place.node,owner.place.sub,owner.look,owner.place.start,owner.stream};
}
template<class Admitted> inline bool ApplyLocator(std::uintptr_t actor,const tw_movement::Locator& pose,Body& body,const Admitted& admitted){
    body.v={pose.position[0],pose.position[1],pose.position[2],1.f,
            pose.rotation[0],pose.rotation[1],pose.rotation[2],pose.rotation[3]};
    return native_join::ValidBody(body)&&tw_player_locator::Apply(mem::game,actor,body,admitted);
}
inline void CommitNext(const std::shared_ptr<const PublicSession>& session,const LeasePtr& lease,const tw_trace::Token& token,
                       std::uint32_t stream,std::uint32_t interval,const tw_trace::Observation& pose){
    if(!session||session->ticket!=lease->ticket||!TryAcquireSRWLockShared(&tw_player_root_commit::admissionLock))return;
    struct Unlock {~Unlock(){ReleaseSRWLockShared(&tw_player_root_commit::admissionLock);}} unlock;
    if(tw_player_root_owner::MatchesSession(lease->ticket,session->serial)&&session==publicSession.load()&&
       lease==publishedBinding.load()&&native_join::shared.actorAllowed.load())
        tw_trace::tape.Next(token,{session->serial,stream,interval},pose.Body(),pose.Rig());
}
inline void Frame(std::uint64_t now,std::uint64_t frameNumber){
    std::lock_guard guard(renderLock);
    static tw_trace::ContactSampleWindow contactSamples;
    tw_player_root_owner::PreviousPlacement priorPlacement;
    r97_players::FrameStart();
    const auto lease=publishedBinding.load(std::memory_order_acquire);
    static std::uint64_t serial{};
    const auto tick=++serial;
    tw_trace::tape.BeginTick(lease?lease->traceId:0,tick);
    if(!lease||!native_join::shared.actorAllowed){contactSamples={};r97_players::StateAlive(false);tw_player_inputs::Reset();return;}
    const auto local=mem::Resolve(lease->local),partner=mem::Resolve(lease->partner);
    if(!SeatsCurrent(local,partner)||!ReplicaReady(partner,lease->look)){
        contactSamples={};
        tw_trace::tape.Hold(lease->traceId);r97_players::StateAlive(false);tw_player_inputs::Remote(0,false);return;
    }
    const auto scope=publicSession.load();
    // Sample before receiver work changes the displayed pose. Commit only after this
    // frame has read the physical life and drained the signed state transitions.
    const auto ownerToken=tw_trace::tape.PreviousOwner(lease->traceId,tick);
    tw_trace::Observation ownerPose{},partnerPose{};
    const bool ownerObserved=ownerToken&&scope&&tw_player_root_owner::AliveAtFrame(local,lease->local)&&
        TracePresentation(lease,SeatRole::Local,local,ownerToken.look,ownerPose);
    const auto rootAccess=tw_player_root_owner::Access(partner,now,true);
    const bool canPlace=rootAccess.mode!=tw_player_root_owner::RootMode::Blocked;
    if(!canPlace)tw_trace::tape.Hold(lease->traceId);
    const auto previous=tw_trace::tape.Previous(lease->traceId,tick);
    const bool partnerObserved=previous&&scope&&canPlace&&tw_player_root_owner::AliveAtFrame(partner,lease->partner)&&
        TracePresentation(lease,SeatRole::Partner,partner,previous.look,partnerPose);
    std::uint64_t ownLook{};
    if(!mem::Read(local+0x180,ownLook)||!ownLook)return;
    float seconds{};
    tw_state::Frame outgoing;
    const bool inputs=tw_player_inputs::ReadLocal(local,frameNumber,outgoing.flags,seconds);
    const bool haveDelta=inputs||tw_player_inputs::FrameDelta(seconds);
    if(haveDelta)r97_players::FrameDelta(seconds);
    tw_state::Remote latest;
    const bool haveRemote=tw_state::frames.Pump(lease->ticket,lease->place,lease->look,partner,&latest);
    r97_players::StateAlive(haveRemote&&now>=latest.received&&now-latest.received<3000);
    tw_player_inputs::Remote(partner,haveRemote&&latest.flags[3]!=0);
    if(tw_state::frames.Begin(outgoing,lease->ticket,lease->place,ownLook)){
        // The stock sender repeats its last good state when capture briefly fails.
        // A new local/remote seat, outfit, room or session always gets a new stream.
        static std::uint32_t lastStream{};
        static tw_movement::Locator lastLocator{};
        static tw_movement::Vectors lastSpine{};
        static tw_state::Flags lastFlags{};
        static std::uint64_t lastWeapon{};
        static bool lastSpineValid{};
        outgoing.ownerAlive=tw_player_root_owner::AliveAtFrame(local,lease->local);
        if(ownerObserved&&outgoing.ownerAlive&&ownerToken.look==ownLook)
            CommitNext(scope,lease,ownerToken,outgoing.owner.stream,0,ownerPose);
        // A repeated living pose is valid only within the same uninterrupted life.
        // A withdrawal still travels when this frame cannot read a native locator.
        if(!outgoing.ownerAlive)lastStream=0;
        alignas(16) Body actual{};
        const bool capturedBody=ReadWorldBody(local,actual)&&native_join::ValidBody(actual);
        if(capturedBody){
            outgoing.locator={{actual.v[0],actual.v[1],actual.v[2]},{actual.v[4],actual.v[5],actual.v[6],actual.v[7]}};
            r97_players::OwnerSpine(local,outgoing.spine.data());
            outgoing.spineValid=tw_movement::detail::Finite(outgoing.spine);
            const auto weapon=tw_player_weapon::Selected(lease->local,local);
            outgoing.weapon=weapon.valid&&!weapon.switching?weapon.id:0;lastWeapon=outgoing.weapon;
            if(!inputs&&lastStream==outgoing.owner.stream)outgoing.flags=lastFlags;
            outgoing.commands=r97_players::CaptureFrame(outgoing.seq,static_cast<std::uint32_t>(GetTickCount64()));
            lastStream=outgoing.ownerAlive?outgoing.owner.stream:0;lastLocator=outgoing.locator;lastSpine=outgoing.spine;
            lastSpineValid=outgoing.spineValid;lastFlags=outgoing.flags;
        }else if(lastStream==outgoing.owner.stream){
            outgoing.locator=lastLocator;outgoing.spine=lastSpine;outgoing.spineValid=lastSpineValid;outgoing.flags=lastFlags;outgoing.weapon=lastWeapon;
        }
        if(capturedBody||!outgoing.ownerAlive||lastStream==outgoing.owner.stream){
            outgoing.at=now;outgoing.sourceUs=r97_players::Micros();
            tw_trace::tape.Owner(TraceScope(scope,*lease,outgoing.owner),lease->traceId,tick,outgoing.seq,capturedBody&&outgoing.ownerAlive,
                                 outgoing.locator,scope&&outgoing.ownerAlive?scope->serial:0,now);
            tw_state::frames.Publish(std::move(outgoing));
        }
    }
    if(!haveRemote||!scope||scope->ticket!=lease->ticket||!latest.ownerAlive||!tw_player_root_owner::Fresh(now,latest.received)){
        contactSamples={};lease->verified=0;tw_trace::tape.Hold(lease->traceId);return;
    }
    if(scope->isHost){
        Body copy{};
        if(ReadWorldBody(partner,copy)&&native_join::ValidBody(copy)&&SeatsCurrent(local,partner)&&
           scope==publicSession.load()&&lease==publishedBinding.load())
            tw_state::frames.PlacementCopy(lease->ticket,lease->place,lease->look,lease->traceId,
                                          tw_movement::NowMs(),BodyPose(copy),false);
    }
    // Observe the physical body and its rendered skeleton before this frame's
    // placement, including frames in which native animation owns the locator.
    const bool contactHeld=rootAccess.mode!=tw_player_root_owner::RootMode::Ordinary&&
        r97_players::dodgeBody.load()==partner&&now<r97_players::dodgeUntil.load();
    const bool sampleContact=contactSamples.Due(lease->traceId,{scope->serial,latest.owner.stream,latest.lifeStartSeq},now,contactHeld);
    const bool partnerAlive=(canPlace||sampleContact)&&tw_player_root_owner::AliveAtFrame(partner,lease->partner);
    if(sampleContact&&partnerAlive){
        tw_trace::Observation actual;
        if(TracePresentation(lease,SeatRole::Partner,partner,lease->look,actual,TracePurpose::Passive)&&
           scope==publicSession.load()&&lease==publishedBinding.load())
            tw_trace::tape.ObserveContact(TraceScope(scope,*lease,latest.owner),lease->traceId,now,latest.seq,latest.lifeStartSeq,
                                        contactHeld,r97_players::NonDodgeHeld(partner,now),canPlace,actual);
    }
    if(!canPlace||!partnerAlive){
        lease->verified=0;tw_trace::tape.Hold(lease->traceId);return;
    }
    if(partnerObserved&&tw_player_root_owner::Fresh(GetTickCount64(),latest.received)&&
       tw_player_root_owner::Access(partner,GetTickCount64())==rootAccess)
        CommitNext(scope,lease,previous,latest.owner.stream,latest.lifeStartSeq,partnerPose);
    tw_movement::Display draw;
    if(!tw_state::frames.DrawPrepared(lease->ticket,lease->place,lease->look,tw_movement::NowMs(),
                                     haveDelta?seconds*1000.:-1.,latest,draw))return;
    Body expected{};
    const auto watch=r97_commands::PlayerWatch(partner);
    tw_trace::tape.BeforeSet(lease->traceId);
    bool placed=false;
    if(draw.locatorValid&&SeatsCurrent(local,partner)&&scope==publicSession.load()&&tw_player_root_owner::Access(partner,GetTickCount64())==rootAccess){
        priorPlacement.Retire();
        tw_player_root_commit::NetworkSetScope ownPlacement;
        auto locator=draw.locator;
        const bystander::Pose stream{{locator.position[0],locator.position[1],locator.position[2],1},locator.rotation};
        bystander::Pose shown{};
        if(bystander::handbacks.Present(bystander::Destination::PlayerStream,partner,stream,shown)){
            for(unsigned i=0;i<3;++i)locator.position[i]=shown.position[i];
            locator.rotation=shown.rotation;
        }
        placed=ApplyLocator(partner,locator,expected,[&]{
            if(rootAccess.mode==tw_player_root_owner::RootMode::Ordinary)return true;
            const auto at=GetTickCount64();
            tw_player_root_owner::Health life{};
            return native_join::shared.actorAllowed.load()&&scope==publicSession.load()&&lease==publishedBinding.load()&&
                   tw_player_root_owner::Fresh(at,latest.received)&&tw_player_root_owner::HasLife(partner,life)&&
                   tw_player_root_owner::Access(partner,at)==rootAccess;
        });
    }
    if(!SeatsCurrent(local,partner)||lease!=publishedBinding.load())return;
    tw_player_root_owner::Health partnerLife{};
    if(placed&&tw_player_root_owner::HasLife(partner,partnerLife))
        tw_player_root_owner::Publish(lease->ticket,scope->serial,tick,now,latest.received,lease->look,partner,
                                      lease->local,lease->partner,partnerLife,expected,rootAccess,draw.sourceSeq,draw.upperSeq);
    rootAccess.ApplyOrdinary([&]{
        if(!tw_player_root_owner::StillOrdinary(partner,GetTickCount64()))return;
        r97_players::ApplyFrame(partner,draw.vectorsValid?draw.vectors.data():nullptr,latest.flags[11]*(1.f/255.f));
        tw_player_weapon::Apply(lease->partner,partner,latest.weapon,latest.flags[12]!=0);
    });
    alignas(16) Body actual{};
    const bool measured=SeatsCurrent(local,partner)&&ReadWorldBody(partner,actual)&&native_join::ValidBody(actual)&&
                        SeatsCurrent(local,partner)&&lease==publishedBinding.load();
    if(draw.locatorValid){
        const auto instant=BodyPose(actual);
        tw_trace::tape.Receiver(TraceScope(scope,*lease,latest.owner),lease->traceId,tick,draw,measured?&instant:nullptr,
                                draw.sourceInterpolated,placed,scope->serial,latest.lifeStartSeq,now);
    }
    if(placed&&measured&&SameRoot(actual,expected)){
        if(watch){
            const auto root=Transform(actual);
            r97_commands::PresentedPlayerRoot(watch,partner,lease->partner.generation,latest.sourceUs,now,{root.position,root.rotation});
        }
        lease->verified=now;++rootApplied;++applied;
    }else if(draw.locatorValid){tw_player_root_owner::Release();lease->verified=0;++rootRejected;}
}
}
