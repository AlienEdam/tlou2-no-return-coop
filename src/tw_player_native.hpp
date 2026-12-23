// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "shield_trace.hpp"
#include "animation_native.hpp"
#include "rescue_alignment.hpp"
#include "partner_motion_guard.hpp"
#include "partner_health.hpp"
#include "player_traversal_native.hpp"
#include "tw_player_inputs.hpp"
#include "bench_backpack.hpp"
#include "tw_player_locator.hpp"
#include "partner_velocity.hpp"
#include "tw_player_weapon.hpp"
#include "bystander_lease.hpp"
#include "player_gait_rest.hpp"
#include "coop_revive_track_render.hpp"
#include "partner_collision_native.hpp"
#include "coop_revive.hpp"
#include "grapple_rescue_input.hpp"
#include "spawn_partner.hpp"

namespace standalone::tw_player_native {
using namespace animation;
struct PublicSession {std::uint64_t host{},guest{},ticket{},serial{};bool isHost{};};
inline std::atomic<std::shared_ptr<const PublicSession>> publicSession{};
inline partner_collision::Reason CollisionAction(unsigned seat,std::uintptr_t actor,mem::Handle handle,std::uint64_t now){
    using enum partner_collision::Reason;
    if(r97_players::ExclusiveFrame(actor)||!revive_tracks::drawing.AllowsOrdinary(seat,actor,handle.generation,now))return Revive;
    if(r97_players::NonDodgeHeld(actor,now))return PairedAction;
    switch(tw_player_paired::Classify(mem::game,actor,true)){
    case tw_player_paired::State::Paired:return PairedAction;
    case tw_player_paired::State::Ordinary:return Ready;
    default:return UnverifiedAction;
    }
}
inline partner_collision::Reason CollisionRoom(const partner_collision::native::Pair& pair,std::uintptr_t owner,std::uintptr_t other,std::uint64_t now){
    using enum partner_collision::Reason;
    const auto room=publicSession.load(std::memory_order_acquire);
    const auto lease=publishedBinding.load(std::memory_order_acquire);
    if(!room||!lease||room->serial!=pair.session||lease->traceId!=pair.lease||room->ticket!=lease->ticket||
       lease->local!=pair.owner||lease->partner!=pair.other||lease->look!=pair.look||!lease->place.node||!lease->place.sub||
       !native_join::shared.actorAllowed.load(std::memory_order_acquire)||!ReplicaReady(other,lease->ActorLook()))return Changed;
    if(!tw_state::frames.collisionPeer.load())return NoCapability;
    if(!tw_state::frames.CollisionCurrent(pair.epoch))return Changed;
    if(grapple_rescue::PlayersOverlap(pair.owner,pair.other,now))return PairedAction;
    const auto physical=CollisionAction(0,owner,pair.owner,now);
    if(physical!=Ready)return physical;
    const auto replica=CollisionAction(1,other,pair.other,now);
    if(replica!=Ready)return replica;
    tw_player_root_owner::Health life{};
    if(!tw_player_root_owner::HasLife(owner,life))return Dead;
    return room==publicSession.load()&&lease==publishedBinding.load()&&native_join::shared.actorAllowed.load()&&
           tw_state::frames.CollisionCurrent(pair.epoch)?Ready:Changed;
}
inline void RefreshCollision(const std::shared_ptr<const PublicSession>& scope,const Lease& lease,
                             const tw_state::Remote* latest,double seconds,bool reviving,bool rescuing){
    namespace collision=partner_collision;
    using Why=collision::Reason;
    const bool capable=tw_state::frames.collisionPeer.load();
    Why admission=Why::Ready;
    if(!scope||scope->ticket!=lease.ticket)admission=Why::NoSession;
    else if(!capable)admission=Why::NoCapability;
    else if(!latest)admission=Why::NoSample;
    else if(!latest->ownerAlive)admission=Why::Dead;
    else if(latest->cachedLocator)admission=Why::Cached;
    else if(reviving)admission=Why::Revive;
    else if(rescuing)admission=Why::PairedAction;
    else admission=collision::ShapeReason(latest->collisionShape);
    if(admission==Why::Ready&&tw_state::frames.CollisionCurrent(latest->collisionEpoch)){
        const auto& p=latest->ownerLocator.position;
        collision::native::Publish({scope->serial,lease.traceId,lease.look,latest->owner.stream,latest->lifeStartSeq,
            lease.local,lease.partner,latest->collisionEpoch},{latest->seq,latest->sourceUs,latest->received,
            {p[0],p[1],p[2]},tw_state::frames.measuredTransitMs.load(),latest->collisionShape},seconds);
    }else collision::native::Clear(admission==Why::Ready?Why::Changed:admission);
}

inline bool PartnerGroundStill(std::uintptr_t peer,std::uint64_t now) noexcept {
    const auto session=publicSession.load(std::memory_order_acquire);
    const auto lease=publishedBinding.load(std::memory_order_acquire);
    if(!session||!lease||session->ticket!=lease->ticket||!session->serial||!native_join::shared.actorAllowed.load())return false;
    const auto witness=[&]{return tw_state::frames.FootMotionWitness(lease->ticket,lease->place,lease->look,now);};
    const auto epoch=witness();if(!epoch)return false;
    const auto seats=[&]{
        const auto local=mem::Resolve(lease->local);
        return local&&local!=peer&&mem::Seat(0)==lease->local&&mem::Seat(1)==lease->partner&&
               mem::Resolve(lease->partner)==peer&&ReplicaReady(peer,lease->ActorLook());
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
        if(last){player_traversal::journal.FinishPending();ground_motion::reader.store(nullptr);motion_guard::room.Store({});motion_guard::Forget();tw_player_root_owner::Session(0);publicSession.store({});}
        return;
    }
    if(last&&last->host==host&&last->guest==guest)return;
    std::lock_guard guard(native_join::shared.mutex);
    if(native_join::shared.flow.Paired()){
        tw_trace::tape.StartSession(host,guest,isHost);
        player_traversal::journal.Session(host,guest);
        const auto ticket=native_join::shared.flow.Attempt();
        motion_guard::room.Store({});
        motion_guard::Forget();
        const auto serial=tw_player_root_owner::Session(ticket);
        publicSession.store(std::make_shared<const PublicSession>(PublicSession{host,guest,ticket,serial,isHost}));
        motion_guard::room.Store({ticket,serial});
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
    return tw_player_locator::Apply(mem::game,actor,body,admitted,nullptr,motion_guard::Forget);
}
inline void CommitNext(const std::shared_ptr<const PublicSession>& session,const LeasePtr& lease,const tw_trace::Token& token,
                       std::uint32_t stream,std::uint32_t interval,const tw_trace::Observation& pose){
    if(!session||session->ticket!=lease->ticket||!TryAcquireSRWLockShared(&tw_player_root_commit::admissionLock))return;
    struct Unlock {~Unlock(){ReleaseSRWLockShared(&tw_player_root_commit::admissionLock);}} unlock;
    if(tw_player_root_owner::MatchesSession(lease->ticket,session->serial)&&session==publicSession.load()&&
       lease==publishedBinding.load()&&native_join::shared.actorAllowed.load())
        tw_trace::tape.Next(token,{session->serial,stream,interval},pose.Body(),pose.Rig());
}
inline void Frame(std::uint64_t now,std::uint64_t frameNumber,partner_backpack::orientation::Pending& bags){
    std::lock_guard guard(renderLock);
    const auto spawnScope=enemies::scopeVersion.load();
    spawn_partner::latest.Store({});
    partner_velocity::nativeFrame.store(frameNumber,std::memory_order_relaxed);
    static tw_trace::ContactSampleWindow contactSamples;
    tw_player_root_owner::PreviousPlacement priorPlacement;
    r97_players::FrameStart();
    const auto lease=publishedBinding.load(std::memory_order_acquire);
    static std::uint64_t serial{};
    const auto tick=++serial;
    partner_health::Placement placement{tick};
    struct AlignmentOutcome {
        const partner_health::Placement& p;
        ~AlignmentOutcome(){
            if(!rescue_alignment::Watching())return;
            rescue_alignment::Row row("ordinary outcome",3,p.reason);
            row.sequence=p.sequence;row.detail=p.frame;rescue_alignment::journal.Add(row);
        }
    } alignmentOutcome{placement};
    partner_input::frameNumber.store(tick);
    namespace warn=motion_warning;
    struct WarningScope {
        partner_health::Placement& placement;
        warn::Key key{};
        ~WarningScope(){
            if(!key.actor){if(partner_input::enabled)warn::Begin({},0,0,0);return;}
            warn::Edit(key,[&](auto& r){
                warn::FinishPlacement(r,placement.reason);
            });
        }
    } warning{placement};
    const auto owned=retained.load();
    const bool match=owned&&native_join::shared.actorAllowed&&(!lease||
        (lease->ticket==owned->ticket&&lease->place==owned->place&&lease->partner==owned->partner&&lease->local==owned->local));
    placement.Begin(match?owned->serial:0,match?owned->partner.generation:0);
    if(match&&!lease)placement.reason="presentation held";
    static std::uint64_t releaseInterval{};
    const auto breakRelease=[&](finisher_release::Refusal why=finisher_release::Refusal::Continuity){
        ++releaseInterval;finisher_release::tracker.Lost(why);
    };
    player_traversal::watchedCopy.store(0,std::memory_order_relaxed);
    player_traversal::journal.Frame(tick);
    tw_trace::tape.BeginTick(lease?lease->traceId:0,tick);
    if(partner_velocity::enabled&&(!lease||!native_join::shared.actorAllowed))partner_velocity::Bind({},frameNumber,0);
    if(!lease||!native_join::shared.actorAllowed){placement.Decided();breakRelease();partner_collision::native::Clear(partner_collision::Reason::NoSession);r97_players::CollectHideout(0);r97_players::ShowHideout(0,{});contactSamples={};r97_players::StateAlive(false);tw_player_inputs::Reset();return;}
    placement.reason="seats or appearance changed";
    const auto local=mem::Resolve(lease->local),partner=mem::Resolve(lease->partner);
    if(partner_input::enabled)TraceBinding(lease,local&&local!=partner&&SeatsCurrent(local,partner)?partner:0);
    if(!SeatsCurrent(local,partner)||!ReplicaReady(partner,lease->ActorLook())){
        placement.Decided();breakRelease(finisher_release::Refusal::Rebind);
        if(partner_velocity::enabled)partner_velocity::Bind({},frameNumber,0);
        partner_collision::native::Clear(partner_collision::Reason::Changed);
        r97_players::CollectHideout(0);r97_players::ShowHideout(0,{});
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
    auto refusal=player_traversal::Gate::Unverified;
    namespace root=tw_player_root_owner;
    const bool generalOwner=playback_options::ownerRoot.load();
    auto rootAccess=root::LegacyAccess(partner,now,true,&refusal);
    const auto legacyGate=player_traversal::Decision(rootAccess.mode,refusal);
    auto policyGate=legacyGate;
    if(generalOwner){
        ++root::ownerFrames[static_cast<unsigned>(legacyGate)];
        rootAccess=root::GeneralAccess(partner,now,rootAccess,legacyGate);
        if(rootAccess.mode==root::RootMode::Blocked){
            if(playback_options::Holds(partner,now))++root::referenceYields;
            else ++root::nativePairYields;
        }
    }
    const bool referenceHeld=!generalOwner&&playback_options::Holds(partner,now);
    if(referenceHeld)rootAccess={};
    bool canPlace=rootAccess.mode!=tw_player_root_owner::RootMode::Blocked;
    auto permission=[&](const char* event){
        if(!rescue_alignment::Watching())return;
        rescue_alignment::Row row(event,3,referenceHeld?"reference held":player_traversal::Gates[static_cast<unsigned>(policyGate)]);
        row.detail=static_cast<unsigned>(rootAccess.mode);row.sequence=tick;
        rescue_alignment::journal.Add(row,partner,false,true);
    };
    permission("permission");
    static bystander::NativeRootEdge nativeRoot;
    if(rootAccess.mode!=tw_player_root_owner::RootMode::Ordinary)nativeRoot.Hold(partner);
    if(!canPlace&&player_traversal::mode.load()==player_traversal::Mode::Legacy)tw_trace::tape.Hold(lease->traceId);
    const auto previous=tw_trace::tape.Previous(lease->traceId,tick);
    const bool partnerObserved=previous&&scope&&canPlace&&tw_player_root_owner::AliveAtFrame(partner,lease->partner)&&
        TracePresentation(lease,SeatRole::Partner,partner,previous.look,partnerPose);
    placement.reason="local appearance unavailable";
    std::uint64_t ownLook{};
    if(!mem::Read(local+0x180,ownLook)||!ownLook){placement.Decided();breakRelease();partner_collision::native::Clear(partner_collision::Reason::Changed);r97_players::CollectHideout(0);r97_players::ShowHideout(0,{});return;}
    float seconds{};
    tw_state::Frame outgoing;
    std::uint64_t selectedBagDraw{};
    const bool inputs=tw_player_inputs::ReadLocal(local,frameNumber,outgoing.flags,seconds);
    const bool haveDelta=inputs||tw_player_inputs::FrameDelta(seconds);
    if(partner_velocity::enabled.load(std::memory_order_relaxed)){
        const auto encounter=scope&&scope->ticket==lease->ticket&&partner_velocity::encounterFor?
            partner_velocity::encounterFor(scope->host,scope->guest,lease->place.start):0;
        partner_velocity::Identity id{};
        if(encounter)id={scope->host,scope->guest,lease->place.start,encounter,lease->partner.slot,lease->partner.generation,partner};
        partner_velocity::Bind(id,frameNumber,haveDelta?seconds:0);
    }
    if(partner_input::enabled&&scope&&scope->ticket==lease->ticket){
        const auto c=partner_input::Actor(partner);
        if(c.life.actor&&c.life.handle==lease->partner.slot&&c.life.generation==lease->partner.generation&&
           partner_collision::native::WarningOwner(c.life.controller,partner,lease->partner,local)&&SeatsCurrent(local,partner)){
            warning.key=partner_input::KeyFor(c);
            warn::Begin(warning.key,lease->ticket,lease->partner.slot,now);
            std::uintptr_t pause{};unsigned char paused{};
            const bool known=mem::Read(mem::game+0x360e568,pause)&&pause&&mem::Read(pause+0x63,paused);
            warn::Edit(warning.key,[&](auto& r){
                r.paused=known?int(paused!=0):-1;
                if(haveDelta){r.seconds=seconds;r.present|=warn::Timing;}
            });
        }
    }
    if(haveDelta)r97_players::FrameDelta(seconds);
    tw_state::Remote latest;
    const bool haveRemote=tw_state::frames.Pump(lease->ticket,lease->place,lease->look,partner,&latest);
    if(scope&&scope->isHost&&haveRemote&&lease->place.start&&spawnScope==enemies::hostCensusScope){
        static spawn_partner::Publisher publisher;
        publisher.Publish(spawn_partner::Capture(spawnScope,*scope,*lease,latest));
    }
    if(scope&&scope->ticket==lease->ticket&&lease->place.start){
        placement.Owner({tick,lease->traceId,lease->partner.generation,haveRemote?latest.seq:0,scope->isHost,
            haveRemote&&latest.ownerAlive&&root::Fresh(now,latest.received),haveRemote?latest.received:0},GetTickCount64(),
            animation::ReadPools(partner),partner_health::cachedPrimary.load());
    }
    if(haveRemote&&rescue_alignment::Watching())
        rescue_alignment::Value(latest.cachedLocator?"cached receive":"partner receive",partner,latest.ownerLocator,
            true,latest.seq,now>=latest.received?now-latest.received:0,latest.sourceUs);
    if(haveRemote&&partner_input::enabled)partner_input::latestSeq=latest.seq;
    const bool releaseLive=!generalOwner&&!referenceHeld&&haveRemote&&scope&&scope->ticket==lease->ticket&&latest.ownerAlive&&
        !latest.cachedLocator&&root::Fresh(now,latest.received);
    const finisher_release::Stream releaseStream{lease->traceId,tick,now,latest.received,latest.continuity,latest.teleports,
        partner,lease->partner,latest.owner.stream,latest.lifeStartSeq,latest.seq,releaseLive,releaseInterval,
        latest.lastBreak,latest.lastTeleport};
    if(releaseLive){
        using enum player_traversal::Gate;
        const bool nativeHeld=legacyGate==Held||legacyGate==Paired||legacyGate==SignedHold;
        if(nativeHeld||legacyGate==Ordinary)finisher_release::tracker.Observe(releaseStream,nativeHeld);
        else breakRelease();
    }else breakRelease();
    namespace collision=partner_collision;
    using Why=collision::Reason;
    const bool capable=tw_state::frames.collisionPeer.load();
    const bool reviving=capable&&coop_revive::channel.NeedsPlayerOverlap(now);
    const bool rescuing=capable&&grapple_rescue::PlayersOverlap(lease->local,lease->partner,now);
    RefreshCollision(scope,*lease,haveRemote?&latest:nullptr,haveDelta?seconds:0.,reviving,rescuing);
    if(!generalOwner&&player_traversal::mode.load()==player_traversal::Mode::Owner){
        if(haveRemote&&latest.traversal&&scope&&scope->ticket==lease->ticket){
            player_traversal::Witness witness{latest.traversal,partner,latest.received,latest.traversalEpoch,&tw_state::frames.traversalEpoch};
            if(reviving||rescuing||!revive_tracks::drawing.AllowsOrdinary(1,partner,lease->partner.generation,now))
                witness.signal.solo=false;
            rootAccess=tw_player_root_owner::WithTraversal(partner,now,rootAccess,legacyGate,witness,&policyGate);
            canPlace=rootAccess.mode!=tw_player_root_owner::RootMode::Blocked;
            permission("traversal permission");
        }
        if(!canPlace)tw_trace::tape.Hold(lease->traceId);
    }
    if(haveRemote)warn::Edit(warning.key,[&](auto& r){
        r.gate=static_cast<unsigned>(policyGate);r.mode=static_cast<unsigned>(rootAccess.mode);
        r.stream=latest.owner.stream;r.ownerStart=latest.lifeStartSeq;r.sourceUs=latest.sourceUs;
        warn::Network(r,latest.seq,latest.received,latest.teleports,latest.cachedLocator,
            legacyGate==player_traversal::Gate::Paired||legacyGate==player_traversal::Gate::SignedHold||rescuing||reviving,
            r97_players::dodgeBody.load()==partner&&now<r97_players::dodgeUntil.load(),GetTickCount64());
    });
    static partner_head::Resume ordinaryPresentation;
    if(haveRemote&&(rootAccess.mode!=tw_player_root_owner::RootMode::Ordinary||r97_players::ExclusiveFrame(partner))){
        ordinaryPresentation.Hold(lease->traceId,latest.owner.stream,latest.lifeStartSeq,latest.seq);
        r97_players::RetirePostFrame(false);
    }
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
        if(tw_state::frames.collisionShapePeer.load()){
            outgoing.collisionShape=collision::Unknown;
            if(reviving)outgoing.collisionShape=collision::Reviving;
            else if(rescuing)outgoing.collisionShape=collision::Paired;
            else if(capturedBody&&outgoing.ownerAlive){
                const auto action=CollisionAction(0,local,lease->local,now);
                if(action==Why::Revive)outgoing.collisionShape=collision::Reviving;
                else if(action==Why::PairedAction)outgoing.collisionShape=collision::Paired;
                else if(action!=Why::Ready)outgoing.collisionShape=collision::Unverified;
                else if(!collision::native::Unattached(local))outgoing.collisionShape=collision::Attached;
                else outgoing.collisionShape=collision::native::OwnerWidth(local,lease->local);
            }
        }
        const bool ownerFree=revive_tracks::drawing.AllowsOrdinary(0,local,lease->local.generation,now);
        if(capturedBody){
            outgoing.locator={{actual.v[0],actual.v[1],actual.v[2]},{actual.v[4],actual.v[5],actual.v[6],actual.v[7]}};
            r97_players::OwnerSpine(local,outgoing.spine.data());
            r97_players::SolvedHead(local,outgoing.head,outgoing.spine.data(),&outgoing.target);
            static partner_hideout::Still stationary;
            const bool pairedDetails=partner_backpack::negotiated.load(std::memory_order_relaxed);
            const auto observedWeapon=tw_player_weapon::Selected(lease->local,local);
            const bool eligible=ownerFree&&pairedDetails&&!lease->place.start&&outgoing.ownerAlive&&inputs&&observedWeapon.valid&&
                !observedWeapon.switching&&partner_hideout::IdleAction(outgoing.flags)&&!r97_players::ExclusiveFrame(local);
            const bool captureIdle=stationary.Sample(lease->traceId,now,outgoing.locator.position,eligible,observedWeapon.id);
            if(ownerFree&&pairedDetails&&outgoing.ownerAlive)outgoing.details.bag=partner_backpack::Capture(lease->local);
            static partner_hideout::InventoryClock inventoryClock;
            const bool inventoryEligible=ownerFree&&partner_backpack::inventoryPeer.load(std::memory_order_relaxed)&&inputs&&outgoing.ownerAlive&&
                !(observedWeapon.valid&&observedWeapon.switching)&&
                partner_hideout::InventoryAllowed(outgoing.flags)&&!r97_players::ExclusiveFrame(local)&&tw_player_root_owner::StillOrdinary(local,now);
            const auto ordinaryPhase=inventoryClock.Sample(lease->traceId,now,inventoryEligible,outgoing.flags[9]!=0,outgoing.details.bag.off);
            const auto phase=bench::BackpackPhase(ordinaryPhase,lease->place,lease->local,outgoing.details.bag,now);
            const bool hasInventory=partner_hideout::Acting(phase);
            r97_players::CollectInventory(hasInventory?local:0);
            r97_players::CollectHideout(captureIdle||hasInventory?local:0);
            if(captureIdle&&!hasInventory)outgoing.details.pose=r97_players::SolvedHideout(local);
            if(phase!=partner_hideout::InventoryPhase::Unknown){
                auto& snapshot=outgoing.details.inventory;snapshot.phase=phase;snapshot.bag=outgoing.details.bag;
                if(hasInventory)snapshot.body=r97_players::SolvedHideout(local);
                partner_backpack::ObserveInventory(lease->local,snapshot,&selectedBagDraw);
            }
            outgoing.spineValid=partner_head::SpineValid(outgoing.spine.data());
            const auto& weapon=observedWeapon;
            outgoing.weapon=weapon.valid&&!weapon.switching?weapon.id:0;lastWeapon=outgoing.weapon;
            if(!inputs&&lastStream==outgoing.owner.stream)outgoing.flags=lastFlags;
            outgoing.commands=r97_players::CaptureFrame(outgoing.seq,static_cast<std::uint32_t>(GetTickCount64()));
            lastStream=outgoing.ownerAlive?outgoing.owner.stream:0;lastLocator=outgoing.locator;lastSpine=outgoing.spine;
            lastSpineValid=outgoing.spineValid;lastFlags=outgoing.flags;
        }else if(lastStream==outgoing.owner.stream){
            r97_players::CollectHideout(0);
            outgoing.locator=lastLocator;outgoing.spine=lastSpine;outgoing.spineValid=lastSpineValid;outgoing.flags=lastFlags;outgoing.weapon=lastWeapon;
        }
        // Observe only a freshly read physical root. The ordinary sender may legitimately retransmit a cached locator.
        player_gait::ownerRest.Observe({local,lease->local.slot,lease->local.generation},lease->traceId,now,
            capturedBody&&outgoing.ownerAlive&&ownerFree&&!r97_players::Held(local,now),
            outgoing.locator.position,outgoing.locator.rotation,outgoing.flags,inputs);
        if(capturedBody||!outgoing.ownerAlive||lastStream==outgoing.owner.stream){
            outgoing.at=now;outgoing.sourceUs=r97_players::Micros();outgoing.cachedLocator=!capturedBody;
            rescue_alignment::Value(capturedBody?"owner":"cached owner",local,outgoing.locator,true,outgoing.seq,0,outgoing.sourceUs);
            if(scope&&outgoing.ownerAlive){
                const auto state=player_traversal::PhysicalState(local);
                player_traversal::journal.Open({TraceScope(scope,*lease,outgoing.owner),lease->traceId,lease->local.generation,true},
                    {tick,outgoing.sourceUs,outgoing.seq},{player_traversal::Gate::Owner,capturedBody,false,outgoing.locator.position[1]},state);
                if(capturedBody&&tw_state::frames.traversalPeer.load()){
                    const auto action=player_traversal::journal.OwnerAction(lease->traceId,lease->local.generation,outgoing.sourceUs,state);
                    if(player_traversal::Traversing(action)){
                        const bool solo=ownerFree&&!reviving&&!rescuing&&!r97_players::Held(local,now)&&
                            CollisionAction(0,local,lease->local,now)==Why::Ready&&collision::native::Unattached(local);
                        outgoing.traversal={action,solo};
                    }
                }
            }
            tw_trace::tape.Owner(TraceScope(scope,*lease,outgoing.owner),lease->traceId,tick,outgoing.seq,capturedBody&&outgoing.ownerAlive,
                                 outgoing.locator,scope&&outgoing.ownerAlive?scope->serial:0,now);
            shield_trace::Locator(shield_trace::Owner,now,outgoing.seq,now,outgoing.locator.position,!capturedBody,outgoing.owner.stream);
            bags.seats[0].Stage(lease->local,local,{outgoing.owner.stream,outgoing.seq,0,0,0,outgoing.sourceUs,selectedBagDraw},
                                outgoing.details.inventory);
            tw_state::frames.Publish(std::move(outgoing));
        }
    }
    if(haveRemote&&scope&&scope->ticket==lease->ticket){
        shield_trace::Locator(shield_trace::Received,now,latest.seq,latest.received,latest.ownerLocator.position,latest.cachedLocator,latest.owner.stream);
        const bool live=latest.ownerAlive&&tw_player_root_owner::Fresh(now,latest.received);
        player_traversal::Values sample{live?legacyGate:player_traversal::Gate::Stale,live&&!latest.cachedLocator,false,latest.ownerLocator.position[1]};
        sample.traversal=latest.traversal.action;sample.policyGate=live?policyGate:player_traversal::Gate::Stale;
        sample.ownerPolicy=generalOwner||bool(rootAccess.traversal.signal);
        player_traversal::journal.Open({TraceScope(scope,*lease,latest.owner),lease->traceId,lease->partner.generation,false},
            {tick,r97_players::Micros(),latest.seq},sample);
        player_traversal::watchedCopy.store(partner,std::memory_order_relaxed);
    }
    if(!haveRemote||!scope||scope->ticket!=lease->ticket||!latest.ownerAlive||!tw_player_root_owner::Fresh(now,latest.received)){
        placement.reason=!haveRemote?"no owner sample":!scope||scope->ticket!=lease->ticket?"session changed":
            !latest.ownerAlive?"owner withdrawn":"owner stale";
        placement.Decided();
        r97_players::ShowHideout(partner,{});r97_players::ShowInventory(partner,{});
        partner_backpack::Restore(lease->local,lease->partner,lease->traceId,[&]{
            return scope&&scope==publicSession.load()&&scope->ticket==lease->ticket&&SeatsCurrent(local,partner)&&
                revive_tracks::drawing.AllowsOrdinary(1,partner,lease->partner.generation,now)&&
                tw_player_root_owner::StillOrdinary(partner,now)&&!r97_players::ExclusiveFrame(partner);
        });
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
    if(generalOwner&&latest.cachedLocator)++root::cachedOwnerFrames;
    if(!canPlace||!partnerAlive||(generalOwner&&latest.cachedLocator)){
        placement.reason=!canPlace?"root permission":!partnerAlive?"AliveAtFrame refused":"cached locator";
        placement.Decided();
        partner_backpack::ReleaseAuthority();r97_players::ShowInventory(partner,{});
        lease->verified=0;tw_trace::tape.Hold(lease->traceId);return;
    }
    if(partnerObserved&&tw_player_root_owner::Fresh(GetTickCount64(),latest.received)&&
       root::StillPermitted(partner,GetTickCount64(),rootAccess))
        CommitNext(scope,lease,previous,latest.owner.stream,latest.lifeStartSeq,partnerPose);
    placement.reason="DrawPrepared refused";
    tw_movement::Display draw;
    if(!tw_state::frames.DrawPrepared(lease->ticket,lease->place,lease->look,tw_movement::NowMs(),
                                     haveDelta?seconds*1000.:-1.,latest,draw,generalOwner))return;
    warn::Edit(warning.key,[&](auto& r){
        r.lower=draw.sourceSeq;r.upper=draw.upperSeq;r.present|=warn::Draw;
        if(!draw.buffered||!draw.animationTargetValid)r.flags|=warn::Fallback;
    });
    Body expected{};
    const auto watch=r97_commands::PlayerWatch(partner);
    tw_trace::tape.BeforeSet(lease->traceId);
    bool placed=false;
    float submittedY=player_traversal::Missing;
    placement.reason=draw.locatorValid?"seat, session or permission changed":"locator invalid";
    if(draw.locatorValid&&SeatsCurrent(local,partner)&&scope==publicSession.load()&&root::StillPermitted(partner,GetTickCount64(),rootAccess)){
        placement.reason="writer refused";
        priorPlacement.Retire();
        tw_player_root_commit::NetworkSetScope ownPlacement;
        // r220 (GOAL 62): arm the glide from where native animation left the copy.
        if(!generalOwner&&rootAccess.mode==tw_player_root_owner::RootMode::Ordinary){
            if(nativeRoot.Take(partner)&&bystander::returnCopyFromNative)bystander::returnCopyFromNative(partner,releaseStream);
            else finisher_release::tracker.Lost();
        }
        auto locator=draw.locator;
        const bystander::Pose stream{{locator.position[0],locator.position[1],locator.position[2],1},locator.rotation};
        bystander::Pose shown{};
        const auto ordinaryStream=rootAccess.mode==tw_player_root_owner::RootMode::Ordinary?&releaseStream:nullptr;
        bool handback=false;
        if(!generalOwner&&!rootAccess.traversal.signal&&bystander::handbacks.Present(bystander::Destination::PlayerStream,partner,stream,shown,ordinaryStream)){
            for(unsigned i=0;i<3;++i)locator.position[i]=shown.position[i];
            locator.rotation=shown.rotation;handback=true;
        }
        if(!root_write::Current(root_write::Writer::PartnerLocator,lease==publishedBinding.load()&&SeatsCurrent(local,partner),partner))return;
        auto trace=partner_input::Actor(partner);trace.seq=draw.sourceSeq;
        static_assert(sizeof(locator)==7*sizeof(float));
        motion_journal::CallScope placeCall(trace.life.actor!=0);
        motion_journal::Event request(trace,motion_journal::Placement,tw_player_locator::ObjectSetter.rva,draw.sourceSeq);
        request.Add(0,&locator,7);request.Add(8,reinterpret_cast<void*>(partner+0x100),20);request.Send();
        shield_trace::Locator(shield_trace::Request,now,draw.sourceSeq,0,locator.position,false,latest.owner.stream);
        partner_input::Observe(trace,partner_input::Stage::RootInput,&locator,7);
        warn::Edit(warning.key,[&](auto& r){
            r.placementOrder=++warn::serial;
            std::memcpy(r.requested.data(),&locator,sizeof(locator));
            warn::Read(r,r.before,reinterpret_cast<void*>(partner+0x130),warn::Before);
        });
        submittedY=locator.position[1];
        partner_velocity::RootSpan submission(partner,partner_velocity::Event::Submit,tw_player_locator::ObjectSetter.rva,reinterpret_cast<std::uintptr_t>(_ReturnAddress()),
            static_cast<unsigned>(rootAccess.mode),static_cast<unsigned>(policyGate),draw.sourceSeq,
            now>=latest.received?now-latest.received:0,true,locator.position.data());
        placement.reason="locator setter refused";
        rescue_alignment::Operation op(handback?"partner return":"ordinary locator",partner,tw_player_locator::ObjectSetter.rva);
        op.Pose("asked",locator);
        const auto refuse=[&](const char* why){
            if(op.id){
                rescue_alignment::Row row("permission refusal",3,why);row.op=op.id;
                rescue_alignment::journal.Add(row,partner,false,true,0,op.ticket);
            }
            return false;
        };
        {
            rescue_alignment::LocatorScope issuing(op);
            placed=ApplyLocator(partner,locator,expected,[&]{
                if(lease!=publishedBinding.load())return refuse("binding changed");
                if(mem::Seat(1)!=lease->partner)return refuse("partner seat changed");
                if(mem::Resolve(lease->partner)!=partner)return refuse("partner body changed");
                if(!generalOwner&&rootAccess.mode==tw_player_root_owner::RootMode::Ordinary&&!rootAccess.traversal.signal)
                    return !playback_options::Holds(partner,GetTickCount64())||refuse("reference held");
                const auto at=GetTickCount64();
                tw_player_root_owner::Health life{};
                if(!native_join::shared.actorAllowed.load())return refuse("actor disabled");
                if(scope!=publicSession.load())return refuse("session changed");
                if(lease!=publishedBinding.load())return refuse("binding changed");
                if(!tw_player_root_owner::Fresh(at,latest.received))return refuse("stale receipt");
                if(!tw_player_root_owner::HasLife(partner,life))return refuse("life unavailable");
                return root::StillPermitted(partner,at,rootAccess);
            });
        }
        op.Emit("finished",{},placed);
        if(rescue_alignment::Watching()){
            rescue_alignment::Value("buffered input",partner,stream,true,draw.sourceSeq,
                now>=latest.lowerReceived?now-latest.lowerReceived:0,draw.upperSeq);
            rescue_alignment::Row upper("buffer upper");upper.sequence=draw.upperSeq;
            upper.age=now>=latest.upperReceived?now-latest.upperReceived:0;upper.phase=draw.fraction;
            rescue_alignment::journal.Add(upper,partner);
        }
        tw_player_root_commit::Frame committed{};
        if(placed&&scope&&tw_player_root_commit::ReadAccepted(partner,expected,committed)){
            op.Raw("readback",committed.local.v.data());
            if(scope==publicSession.load()&&lease==publishedBinding.load()&&SeatsCurrent(local,partner))
                motion_guard::Commit(scope->serial,lease->traceId,lease->partner.slot,lease->partner.generation,partner,committed.local.v);
        }
        motion_journal::Event readback(trace,motion_journal::Readback,draw.sourceSeq,placed);
        readback.Add(0,&expected,8);readback.Add(8,reinterpret_cast<void*>(partner+0x100),20);readback.Send();
        if(trace.life.actor&&mem::Resolve(lease->partner)==partner){
            warn::Edit(warning.key,[&](auto& r){
                warn::Read(r,r.after,reinterpret_cast<void*>(partner+0x130),warn::After);
                warn::Placement(r,placed,draw,latest,GetTickCount64());
            });
            partner_input::Native(trace,partner_input::Stage::RootOutput,reinterpret_cast<const void*>(partner+0x130),8);
        }
        if(mem::Resolve(lease->partner)==partner)submission.Finish(partner_velocity::Event::Readback,partner+0x130);
        if(finisher_release::measurements.Wants(tick))finisher_release::measurements.Submitted(lease->traceId,tick,placed);
    }
    if(!SeatsCurrent(local,partner)||lease!=publishedBinding.load()){placement.reason="binding changed";return;}
    if(placed&&rootAccess.mode==tw_player_root_owner::RootMode::Ordinary&&bystander::WantsOrdinary(0)){
        const auto p=BodyPose(expected);
        bystander::OrdinaryWritten(0,partner,{{p.position[0],p.position[1],p.position[2],1},p.rotation},"ordinary player locator");
    }
    tw_player_root_owner::Health partnerLife{};
    const bool lifeAccepted=placed&&tw_player_root_owner::HasLife(partner,partnerLife);
    const bool admitted=lifeAccepted&&
        tw_player_root_owner::Publish(lease->ticket,scope->serial,tick,now,latest.received,lease->ActorLook(),partner,
                                      lease->local,lease->partner,partnerLife,expected,rootAccess,draw.sourceSeq,draw.upperSeq);
    if(generalOwner){
        const auto gate=static_cast<unsigned>(legacyGate);
        if(placed)++root::ownerSubmitted[gate];
        if(admitted)++root::ownerReadBack[gate];
    }
    // A later hit in inventory, pose or camera work cannot use this
    // earlier decision. Final readback only refines the outcome.
    placement.Decided();
    player_traversal::journal.SetResult(tick,placed,admitted,submittedY);
    rootAccess.ApplyOrdinary([&]{
        if(!tw_player_root_owner::StillOrdinary(partner,GetTickCount64()))return;
        const auto& flags=latest.handSample?latest.shownFlags:latest.flags;
        const auto weapon=latest.handSample?latest.shownWeapon:latest.weapon;
        tw_player_weapon::ArmPose arm{};
        const bool held=tw_player_weapon::Apply(lease->partner,partner,weapon,flags[12]!=0,&flags,&arm);
        const bool ordinary=ordinaryPresentation.Allow(lease->traceId,latest.owner.stream,latest.lifeStartSeq,draw.sourceSeq)&&
                            !r97_players::ExclusiveFrame(partner);
        const auto peerFree=[&]{return revive_tracks::drawing.AllowsOrdinary(1,partner,lease->partner.generation,GetTickCount64());};
        const bool detailsAllowed=ordinary&&peerFree();
        if(!detailsAllowed){partner_backpack::ReleaseAuthority();r97_players::ShowInventory(partner,{});}
        const bool idleAllowed=detailsAllowed&&!lease->place.start&&partner_backpack::negotiated.load(std::memory_order_relaxed)&&
            partner_hideout::IdleAction(latest.flags)&&partner_hideout::IdleAction(flags)&&weapon==latest.weapon;
        r97_players::ShowHideout(partner,idleAllowed?latest.details.pose:partner_hideout::Pose{});
        const auto& inventory=latest.details.inventory;
        const bool hasInventory=partner_backpack::inventoryPeer.load(std::memory_order_relaxed)&&inventory.phase!=partner_hideout::InventoryPhase::Unknown;
        const bool wantsInventory=detailsAllowed&&hasInventory&&partner_hideout::Acting(inventory.phase)&&
            partner_hideout::InventoryAllowed(latest.flags)&&partner_hideout::InventoryAllowed(flags);
        r97_players::ShowInventory(partner,wantsInventory?inventory.body:partner_hideout::Pose{});
        if(detailsAllowed)partner_backpack::DrawInventory(lease->local,lease->partner,lease->traceId,inventory,latest.details.bag,[&]{
            return peerFree()&&lease==publishedBinding.load()&&scope==publicSession.load()&&SeatsCurrent(local,partner)&&
                tw_player_root_owner::StillOrdinary(partner,GetTickCount64())&&!r97_players::ExclusiveFrame(partner);
        },partner_backpack::WornPart,latest.inventorySourceUs,(std::uint64_t(latest.owner.stream)<<32)|latest.lifeStartSeq);
        if(detailsAllowed)bags.seats[1].Stage(lease->partner,partner,{latest.owner.stream,latest.inventorySeq,
            latest.inventoryLower,latest.inventoryUpper,latest.inventoryFraction,latest.inventorySourceUs},inventory);
        r97_players::ApplyFrame(partner,draw.vectorsValid?draw.vectors.data():nullptr,ordinary?arm.Feather(flags[11]*(1.f/255.f)):0.f,
                                ordinary?&latest.head:nullptr,ordinary&&held&&arm.support,latest.headSample);
    });
    alignas(16) Body actual{};
    const bool measured=SeatsCurrent(local,partner)&&ReadWorldBody(partner,actual)&&native_join::ValidBody(actual)&&
                        SeatsCurrent(local,partner)&&lease==publishedBinding.load();
    warn::Edit(warning.key,[&](auto& r){
        if(measured){r.world=actual.v;r.present|=warn::World;r.readOrder=++warn::serial;}
        if(admitted)r.flags|=warn::ReadBack;
    });
    if(draw.locatorValid){
        const auto instant=BodyPose(actual);
        tw_trace::tape.Receiver(TraceScope(scope,*lease,latest.owner),lease->traceId,tick,draw,measured?&instant:nullptr,
                                draw.sourceInterpolated,placed,scope->serial,latest.lifeStartSeq,now);
    }
    const bool aligned=placed&&measured&&SameRoot(actual,expected);
    if(placed)placement.reason=partner_health::Outcome(lifeAccepted,admitted,measured,aligned);
    if(aligned){
        if(watch){
            const auto root=Transform(actual);
            r97_commands::PresentedPlayerRoot(watch,partner,lease->partner.generation,latest.sourceUs,now,{root.position,root.rotation});
        }
        lease->verified=now;++rootApplied;++applied;
    }else if(draw.locatorValid){tw_player_root_owner::Release();lease->verified=0;++rootRejected;}
}
}
