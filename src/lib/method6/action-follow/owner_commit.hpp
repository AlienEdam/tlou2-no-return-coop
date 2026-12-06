#pragma once
#include "owner_snapshot.hpp"

namespace nr::owner {
// A byte match alone is insufficient. The game-specific adapter must supply a
// probe result covering ALL three representations before it can own movement.
struct BoundaryProof {
    bool pinnedBuild{},nativeThread{},collisionReadback{},displayReadback{},animationReadback{},transitions{};
    constexpr bool Complete() const {return pinnedBuild && nativeThread && collisionReadback && displayReadback && animationReadback && transitions;}
};
enum class CommitState { Gated,Owned,Transition,AwaitingFreshSample,Disconnected,Faulted };
class Reconciler {
    std::uint64_t actor_{},lastTick_{},afterSequence_{};
    bool owned_{},transition_{};
    template<class Game> void StopOwned(Game& game) {
        if(owned_ && game.Current(actor_))game.StopReplicaIntent(actor_);
    }
    template<class Game> bool Fault(Game& game) {
        StopOwned(game);state=CommitState::Faulted;++failures;return false;
    }
public:
    CommitState state{CommitState::Gated};
    std::uint64_t writes{},resynchronizations{},failures{};
    bool OwnsMovement() const {return owned_;}
    // Game methods must operate inside one audited native movement boundary.
    // CommitFrame must update the collision controller and displayed/animation
    // pose together; it MUST NOT call the script teleport or path-walk APIs.
    template<class Game> bool Tick(Game& game,const BoundaryProof& proof,std::uint64_t actor,
        const Render& render,std::uint32_t localCaps,std::uint32_t peerCaps,std::uint64_t now,bool fresh) {
        if(state==CommitState::Faulted)return false;
        const auto required=Samples|CollisionCommit;
        if(!proof.Complete() || (localCaps&required)!=required || (peerCaps&required)!=required) {
            StopOwned(game);lastTick_=now;afterSequence_=render.sample.sequence;transition_=owned_;
            state=CommitState::Gated;return false;
        }
        if(!actor || !game.Current(actor) || (owned_ && actor_!=actor))return Fault(game);
        if(!owned_) {
            if(!fresh || render.frozen)return false;
            // False must mean no mutation. An adapter unable to guarantee an
            // atomic acquire must retain its own rollback record and fault.
            if(!game.AcquireExclusiveMovement(actor))return Fault(game);
            actor_=actor;owned_=true;lastTick_=now;
        }
        if(!fresh || render.frozen) {
            state=CommitState::Disconnected;lastTick_=now;afterSequence_=render.sample.sequence;transition_=true;
            StopOwned(game);return false;
        }
        if(game.NativeTransition(actor) || render.transitionHeld || (render.sample.locomotion&NativeTransition)) {
            StopOwned(game);
            transition_=true;afterSequence_=render.sample.sequence;lastTick_=now;state=CommitState::Transition;return false;
        }
        if(transition_ && render.sample.sequence<=afterSequence_) {state=CommitState::AwaitingFreshSample;return false;}
        if(now<=lastTick_)return false;
        const auto elapsed=now-lastTick_;lastTick_=now;
        if(elapsed>150){state=CommitState::AwaitingFreshSample;afterSequence_=render.sample.sequence;transition_=true;StopOwned(game);return false;}
        auto collision=game.CollisionPose(actor);if(!collision || !nr::Valid(*collision))return Fault(game);
        auto commit=render;
        const float gain=1-std::exp(-12.0f*static_cast<float>(elapsed)*.001f);
        commit.sample.body=BlendPose(*collision,render.sample.body,gain);
        if(!game.CommitFrame(actor,commit))return Fault(game);
        auto body=game.DisplayPose(actor);collision=game.CollisionPose(actor);
        if(!body || !collision || !nr::Valid(*body) || !nr::Valid(*collision) || Distance2(*body,*collision)>0.0025f) {
            return Fault(game);
        }
        if(transition_){++resynchronizations;transition_=false;}
        ++writes;state=CommitState::Owned;return true;
    }
    template<class Game> bool EndSession(Game& game) {
        StopOwned(game);
        if(owned_ && game.Current(actor_) && !game.RestoreMovement(actor_))return Fault(game);
        owned_=false;actor_=lastTick_=afterSequence_=0;transition_=false;state=CommitState::Gated;return true;
    }
};
// No runtime option may claim that an unobserved native boundary has passed.
inline constexpr BoundaryProof ProductionMovementProof{};
static_assert(!ProductionMovementProof.Complete());
}
