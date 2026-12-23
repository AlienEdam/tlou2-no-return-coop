#pragma once
#include "types.hpp"
namespace nr_enemy {
// Game-thread only. The lease lives outside the enemy pairing book, so a
// network reset cannot discard responsibility for a native script-mode write.
class Lease {
    Link session_{};Key key_{};Binding binding_{};Clock started_{},commanded_{},priorAt_{},leashedAt_{};
    std::uint64_t priorSeq_{};unsigned fresh_{};bool owns_{},holding_{},restartRequired_{},lost_{},acquired_{},poseOwned_{};
    bool preparedRoot_{};
    Pose priorPose_{};std::uint32_t priorUs_{};
public:
    State state{State::Idle};std::uint64_t acquisitions{},restores{},holds{},walks{},refusals{},failures{},readoptions{}; // r86 readoptions
    // dev4: jumps for a copy far behind off screen, takeovers of a copy whose model differs from P1's, and copies let go
    // because they died or left on this PC.
    std::uint64_t leashes{},leashFailures{},lookDiffers{},releasedDead{};
    std::uint64_t runs{},sprints{},holdRetries{},walkRetries{};unsigned lastMotion{};
    // dev9: the last move-to sent, so an unchanged goal is not resent every 200 ms.
    std::array<float,3> lastGoal_{};Clock lastWalkAt_{};bool walkGoalSet_{};
    const char* reason{"manual_activation_required"};unsigned lastMode{},lastScriptFlags{},lastPriority{},lastPerception{};bool lastReadValid{};
    // The last distance from P1's copy (metres) and height difference, where both were known, for the control log.
    float lastGap{-1},lastHeight{};bool lastLookSame{true};
    void Observe(const Reading& r){lastReadValid=r.valid;if(r.valid){lastMode=r.mode;lastScriptFlags=r.scriptFlags;lastPriority=r.priority;lastPerception=r.perceptionFlags;}}
    const Key& OwnedKey()const{return key_;}const Binding& OwnedBinding()const{return binding_;}
    bool Owns()const{return owns_;}
    bool PreparedRoot()const{return preparedRoot_;}
    template<class Native> bool End(Native& game){
        if(!owns_){state=State::Ended;reason="no_native_lease";return true;}
        // A foreign native script is an explicit ownership transfer. Never
        // overwrite its mode or clear its requests during our teardown.
        if(game.Foreign(binding_)){lost_=true;owns_=false;state=State::Lost;reason="foreign_script_preserved";return true;}
        auto reading=game.Read(key_.id,binding_);Observe(reading);
        if(!reading.valid){state=State::Faulted;reason="restore_identity_unreadable";++failures;return false;}
        if(reading.binding!=binding_){state=State::Faulted;reason="restore_identity_changed";++failures;return false;}
        if(Ordinary(reading)){owns_=false;state=State::Ended;reason="ordinary_ai_confirmed";++restores;return true;}
        const bool controlled=Controlled(reading);
        if((!controlled&&(acquired_||!PartialAcquisition(reading)))||(controlled&&!game.Clear(binding_))||!game.SetMode(binding_,0,0)){
            state=State::Faulted;reason="native_restore_refused_or_failed";++failures;return false;
        }
        reading=game.Read(key_.id,binding_);Observe(reading);
        if(!Ordinary(reading)){state=State::Faulted;reason="restore_readback_unconfirmed";++failures;return false;}
        owns_=false;holding_=false;state=State::Ended;reason="ordinary_ai_restored";++restores;return true;
    }
    // Proven actor removal is reported separately from an unreadable lookup.
    // Only the former may retire a lease without calling through the old ID.
    void Removed(){owns_=false;holding_=false;state=State::Ended;reason="owned_instance_removed";}
    // dev7: the same enemy, moved in memory by the game; control carries on under its new binding.
    void Relocated(const Binding& b){binding_=b;}
    // The guest wave may create a local hostile before its host roster page
    // arrives. Park only an ordinary, generation-checked NPC. A subsequent
    // authenticated match uses this very lease without enabling local AI.
    template<class Native> void AwaitHost(const Link& link,const View& view,Clock now,Native& game){
        if(owns_||!view.key||!view.alive||view.paired||view.friendly||!view.following||
           !link.Fresh(now)||link.host||view.key.run!=link.run||view.key.encounter!=link.encounter)return;
        auto reading=game.Read(view.key.id);
        if(!Ordinary(reading))return;
        session_=link;key_=view.key;binding_=reading.binding;owns_=true;acquired_=holding_=false;
        restartRequired_=true;lost_=poseOwned_=preparedRoot_=false;fresh_=0;priorSeq_=priorAt_=0;
        game.Protect(binding_);
        if(!game.SetMode(binding_,2,1)||!Controlled(game.Read(key_.id,binding_))||!game.Clear(binding_)){
            ++failures;End(game);
            if(!owns_)game.Unprotect(binding_);
            return;
        }
        ++acquisitions;acquired_=holding_=true;state=State::Held;reason="waiting_for_host_spawn";
    }
    template<class Native> void Hold(Native& game,bool restart){
        restartRequired_|=restart;fresh_=0;
        if(!owns_)return;
        walkGoalSet_=false;
        if(!holding_){
            const auto r=game.Read(key_.id,binding_);
            // dev9: an unreadable identity (in the dev19 test, the game moving the enemy in memory) is retried next tick,
            // not latched as a fault: nothing is written to it, and the group looks the enemy up by id again first.
            if(!r.valid){state=State::Held;reason="hold_waiting_readable_identity";++holdRetries;return;}
            if(!Controlled(r)||!game.Clear(binding_)){state=State::Faulted;reason="native_hold_failed";++failures;return;}holding_=true;++holds;}
        state=State::Held;
    }
    template<class Native> void Tick(const Link& link,const View& view,const std::optional<Sample>& target,Clock now,bool toggle,bool foreground,bool paused,bool validWorld,Native& game,bool automatic=false){
        if(toggle&&owns_){End(game);return;}
        if(state==State::Faulted||state==State::Lost)return;
        if(owns_&&game.Foreign(binding_)){lost_=true;state=State::Lost;reason="foreign_script_observed";return;}
        // dev4: this PC's copy died or left (it was shot here, or P1's kill was copied). It can't act, so hand it back
        // the usual way; if a corpse can't be read back, just let go of it rather than holding it as a fault.
        if(owns_&&automatic&&view.key&&view.key==key_&&!view.alive){
            const auto failed=failures;
            if(!End(game)){failures=failed;owns_=false;holding_=false;state=State::Ended;reason="owned_enemy_died_unrestorable";}
            else reason="owned_enemy_died_released";
            ++releasedDead;return;
        }
        if(owns_&&!validWorld){
            // Attempt restoration only through an exact generation-aware native
            // lookup on the script thread; otherwise retain the pending lease.
            End(game);return;
        }
        if(automatic&&owns_&&(!session_.Same(link)||key_!=view.key)&&link.Fresh(now)
            &&view.key.id==key_.id&&view.key.spawner==key_.spawner&&view.key.occurrence==key_.occurrence
            &&view.key.run==key_.run&&view.key.encounter==key_.encounter&&target&&Valid(*target)&&Fits(*target,link)&&Fresh(*target,now)
            &&view.paired&&view.alive&&view.peerAlive&&!view.friendly){
            const auto current=game.Read(view.key.id,binding_);
            if(current.valid&&current.binding==binding_&&Controlled(current)){
                session_=link;key_=view.key;restartRequired_=true;preparedRoot_=poseOwned_=false;fresh_=0;priorSeq_=0;priorAt_=0;
            }
        }
        if(owns_&&(!session_.Same(link)||key_!=view.key)){
            // Losing pairing/boot state is not a world teardown. Keep the exact
            // native lease held across book resets; only explicit cancellation
            // or a proven world exit may return this body to independent AI.
            reason="session_or_pair_changed_cancel_required";Hold(game,true);return;
        }
        if constexpr(requires {game.LocalVictim(binding_,view,now);}){
            if(owns_&&validWorld&&foreground&&!paused&&link.Fresh(now)&&!link.host&&view.following&&view.paired&&
               view.alive&&view.peerAlive&&!view.friendly&&game.LocalVictim(binding_,view,now)){
                // Retail is already animating this exact victim. Keep its lease
                // while allowing the paired move to supply its movement.
                commanded_=0;walkGoalSet_=false;state=State::Following;reason="local_paired_melee_victim";return;
            }
        }
        if(!validWorld||!foreground||paused||!link.Fresh(now)||link.host||!view.following||!view.paired||!view.alive||view.friendly||!view.peerAlive
            ||!view.key||view.key.run!=link.run||view.key.encounter!=link.encounter
            ||!view.sampled||now<view.sampled||now-view.sampled>300
            ||!target||!Valid(*target)||!Fits(*target,link)||!Fresh(*target,now)||!target->poseReady
            ||target->spawner!=view.key.spawner||target->occurrence!=view.key.occurrence){
            reason=!validWorld?"outside_encounter":!foreground?"not_foreground":paused?"paused_or_world_held":!link.Fresh(now)?"peer_or_capability_stale":link.host?"join_only":
                !view.following||!view.paired?"enemy_not_paired":!view.alive||!view.peerAlive?"enemy_not_alive":view.friendly?"friendly_or_unknown_faction":
                !view.key||view.key.run!=link.run||view.key.encounter!=link.encounter?"local_pair_epoch_mismatch":
                !view.sampled||now<view.sampled||now-view.sampled>300?"local_enemy_sample_stale":!target?"no_host_sample":!Valid(*target)||!Fits(*target,link)?"host_sample_identity_invalid":
                !Fresh(*target,now)?"host_sample_stale":!target->poseReady?"host_pose_unavailable":"different_enemy_identity";
            if(owns_)Hold(game,!link.Fresh(now)||!target||!target->poseReady||!view.peerAlive);
            else if(toggle){state=State::Refused;++refusals;}return;
        }
        auto reading=game.Read(view.key.id,owns_?binding_:Binding{});Observe(reading);
        if(!reading.valid){
            reason="native_identity_or_pose_unreadable";
            if(owns_)Hold(game,true);else if(toggle){state=State::Refused;++refusals;}return;
        }
        // dev4: the two PCs pick an enemy's look (face, clothes) separately, so a different model is expected and no
        // longer blocks a takeover. Distance is checked only when taking over; a controlled copy keeps following.
        const float gap2=Distance2(reading.pose,target->pose),height=reading.pose.position[1]-target->pose.position[1];
        lastGap=std::sqrt(gap2);lastHeight=height;lastLookSame=reading.binding.look==target->look;
        bool rootDriven=false;
        if constexpr(requires{game.HostRootFamily(reading.binding);})rootDriven=automatic&&view.peerId&&
            game.HostRootFamily(reading.binding)&&!game.Foreign(reading.binding);
        if(!owns_&&!rootDriven&&(gap2>AcquireSeparation2||std::fabs(height)>AcquireHeight)){
            reason="separation_limit";if(toggle){state=State::Refused;++refusals;}return;
        }
        if(!owns_){
            // dev7: say so, instead of keeping whatever reason last stopped it.
            if(!toggle){reason="eligible_waiting_for_attempt";return;}
            // r86: the same enemy id still in exactly the state this lease puts enemies in (it lost the lease without restoring
            // it) is ours: take it back instead of refusing it for the rest of the encounter.
            const bool ours=binding_.id&&reading.binding.id==binding_.id&&Controlled(reading);
            if(!Ordinary(reading)&&!ours){state=State::Refused;reason="local_native_script_active";++refusals;return;}
            if(ours)++readoptions;
            if(!lastLookSame)++lookDiffers;
            session_=link;key_=view.key;binding_=reading.binding;owns_=true;holding_=false;restartRequired_=lost_=acquired_=poseOwned_=preparedRoot_=false;
            started_=now;commanded_=priorAt_=leashedAt_=0;priorSeq_=0;fresh_=0;walkGoalSet_=false;
            // Register protection BEFORE any write. A failed call/readback can
            // leave the engine changed, so it must retain restoration duty.
            game.Protect(binding_);
            if(!game.SetMode(binding_,2,1)||!Controlled(game.Read(key_.id,binding_))||!game.Clear(binding_)){
                state=State::Faulted;reason="acquisition_readback_or_clear_failed";++failures;return;
            }
            ++acquisitions;acquired_=true;holding_=true;state=State::Held;
        }else if(!Controlled(reading)){
            state=State::Faulted;reason="native_ownership_readback_changed";++failures;return;
        }
        if(now<started_||(!automatic&&now-started_>=60000)){End(game);return;}
        if(restartRequired_){
            if(!automatic){reason="cancel_and_rearm_required";Hold(game,true);return;}
            // All identity, freshness and ownership checks above passed. Retire
            // the first recovery sample; require later distinct samples.
            restartRequired_=false;fresh_=0;priorSeq_=target->sequence;priorAt_=now;priorUs_=target->capturedUs;priorPose_=target->pose;
            state=State::Held;reason="automatic_resync_waiting_fresh_samples";return;
        }
        // P1 sends a sample every 100 ms; dev3 required two within 150 ms, which a jittery link rarely gives. dev4 accepts
        // 300 ms, the same limit each sample's age already has.
        if(target->sequence!=priorSeq_){
            fresh_=(priorSeq_&&target->sequence>priorSeq_&&now>=priorAt_&&now-priorAt_<=SampleFreshMs)?fresh_+1:1;
            if(rootDriven&&!preparedRoot_&&fresh_>=2){
                const std::uint32_t dt=target->capturedUs-priorUs_;
                const float bound=.75f+20.f*static_cast<float>(dt)*.000001f;
                if(!dt||dt>600000||Distance2(target->pose,priorPose_)>bound*bound)fresh_=1;
            }
            priorSeq_=target->sequence;priorAt_=now;priorUs_=target->capturedUs;priorPose_=target->pose;
        }
        if(fresh_<2){state=State::Held;reason="waiting_for_two_fresh_samples";return;}
        if constexpr(requires{game.PrepareRoot(reading,view,*target,now);}){
            if(rootDriven){
                if(!preparedRoot_)preparedRoot_=game.PrepareRoot(reading,view,*target,now);
                if(!preparedRoot_){state=State::Held;reason="waiting_for_host_root";return;}
                // The animation boundary places this exact body. Independent walk and
                // teleport requests would compete with it during acquisition or a gap.
                state=State::Following;reason="host_root_authority";return;
            }
        }
        preparedRoot_=true;
        // Once a pose has actually driven this owned body, a stream gap must
        // not start independent pathfinding. Retain the native hold until the
        // next pose or normal lease release. Never latch from appearance alone.
        if constexpr(requires {game.ReplicatedPose(binding_,now);}){
            const bool driving=game.ReplicatedPose(binding_,now);poseOwned_|=driving;
            if(poseOwned_){
                if(!holding_){
                    if(!game.Clear(binding_)){state=State::Faulted;reason="pose_drive_clear_failed";++failures;return;}
                    ++holds;
                }
                holding_=true;walkGoalSet_=false;commanded_=0;state=State::Following;reason=driving?"host_pose_driving":"host_pose_waiting";return;
            }
        }
        if(!commanded_||now<commanded_||now-commanded_>=200){
            if constexpr(requires{game.BeforeFallback(binding_);})if(!game.BeforeFallback(binding_))return;
            if(gap2<.04f){if(!holding_){if(!game.Clear(binding_)){state=State::Faulted;reason="arrival_clear_failed";++failures;return;}++holds;}holding_=true;walkGoalSet_=false;}
            else{
                bool jumped=false;
                // Far behind, and neither place on this PC's screen (feet or head): jump, as
                // npc-teleport-to-locator-when-offscreen does, at most every LeashEveryMs. A refused jump just walks.
                if(gap2>LeashSeparation2&&(!leashedAt_||now<leashedAt_||now-leashedAt_>=LeashEveryMs)){
                    auto head=[](std::array<float,3> p){p[1]+=HeadHeight;return p;};
                    if(!game.OnScreen(reading.pose.position)&&!game.OnScreen(head(reading.pose.position))
                        &&!game.OnScreen(target->pose.position)&&!game.OnScreen(head(target->pose.position))){
                        leashedAt_=now;if(game.Teleport(binding_,target->pose.position)){++leashes;jumped=true;}else ++leashFailures;
                    }
                }
                const auto motion=MotionFor(GroundSpeed(*target),std::sqrt(gap2));const auto goal=Lead(*target);
                const bool resend=!walkGoalSet_||holding_||motion!=lastMotion||Distance2(goal,lastGoal_)>ResendGap2||now<lastWalkAt_||now-lastWalkAt_>=ResendMs;
                if(!jumped&&resend){
                    // dev11: a refused move-to is retried at the next send (dev21 test: 748 reason ticks of frozen copies).
                    if(!game.Walk(binding_,goal,motion)){++walkRetries;walkGoalSet_=false;commanded_=now;state=State::Held;reason="native_walk_retry";return;}
                    ++walks;lastMotion=motion;lastGoal_=goal;lastWalkAt_=now;walkGoalSet_=true;if(motion==MotionRun)++runs;else if(motion==MotionSprint)++sprints;
                }
                if(jumped)walkGoalSet_=false;holding_=false;
            }
            commanded_=now;
        }
        state=State::Following;reason=holding_?"at_host_position":"native_walking_request_active";
    }
};
}
