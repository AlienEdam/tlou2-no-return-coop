#pragma once
#include "platform.hpp"
#include "owner_commit.hpp"

namespace nr::owner {
using Quaternion=std::array<float,4>;
using GroundOriginal=void(__fastcall*)(void*,const char*,unsigned,const char*,const void*,const void*);
inline Quaternion Multiply(const Quaternion& a,const Quaternion& b) {
    return {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],
        a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],
        a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],
        a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]};
}
inline std::optional<Quaternion> RotationDelta(const Quaternion& current,const Quaternion& desired) {
    Pose a,b;a.rotation=current;b.rotation=desired;if(!nr::Valid(a)||!nr::Valid(b))return std::nullopt;
    float norm=0;for(auto n:current)norm+=n*n;
    Quaternion inverse{-current[0]/norm,-current[1]/norm,-current[2]/norm,current[3]/norm};
    // Pinned GroundMove computes current * delta, then normalizes. Therefore
    // delta = inverse(current) * desired. This is actor pose, never a bone fix.
    auto delta=Multiply(inverse,desired);norm=0;for(auto n:delta)norm+=n*n;
    if(!std::isfinite(norm)||norm<.0001f)return std::nullopt;
    norm=std::sqrt(norm);for(auto& n:delta)n/=norm;return delta;
}
struct GroundCall {
    GroundOriginal original{};void* controller{};const char* file{};unsigned line{};const char* function{};
    const void* displacement{};const void* rotation{};
};
// This object exists for ONE naturally occurring ground callback. The boundary
// supplies audited reads and an exclusive legacy-steering lease. It must not
// fake an independent physics/animation readback with the locator cache.
struct ConservativeGroundLimit {
    static float Step(std::uint64_t elapsed){return static_cast<float>(std::min<std::uint64_t>(elapsed,50))*.001f;}
};
template<class Boundary,class Limit=ConservativeGroundLimit> class GroundTransaction {
    Boundary& boundary_;GroundCall call_;std::array<float,4> native_{};
    std::uint64_t actor_,elapsed_;bool invoked_{},yielded_{};
    std::array<float,4> suppliedDelta_{},suppliedRotation_{};bool supplied_{};
    DWORD entryError_=GetLastError(),nativeError_{};
    void Original(const void* displacement,const void* rotation){
        // CommitFrame and Finish share this latch: the engine is never called
        // a second time just to apply an owner correction.
        if(invoked_)return;invoked_=true;
        SetLastError(entryError_);
        call_.original(call_.controller,call_.file,call_.line,call_.function,displacement,rotation);
        nativeError_=GetLastError();
    }
public:
    GroundTransaction(Boundary& boundary,GroundCall call,std::uint64_t actor,std::uint64_t elapsed,
        std::array<float,4> nativeDisplacement):boundary_(boundary),call_(call),native_(nativeDisplacement),actor_(actor),elapsed_(elapsed){}
    bool Current(std::uint64_t actor){return actor==actor_&&boundary_.Current(actor)&&boundary_.NaturalBoundary(call_.controller);}
    bool AcquireExclusiveMovement(std::uint64_t actor){return Current(actor)&&boundary_.AcquireExclusiveMovement(actor);}
    bool RestoreMovement(std::uint64_t actor){return boundary_.RestoreMovement(actor);}
    void StopReplicaIntent(std::uint64_t actor){boundary_.StopReplicaIntent(actor);}
    bool NativeTransition(std::uint64_t actor){
        yielded_=boundary_.NativeTransition(actor);if(yielded_)boundary_.StopReplicaIntent(actor);return yielded_;
    }
    auto CollisionPose(std::uint64_t actor){return boundary_.CollisionPose(actor);}
    auto DisplayPose(std::uint64_t actor){return boundary_.DisplayPose(actor);}
    bool CommitFrame(std::uint64_t actor,const Render& render){
        if(invoked_||!Current(actor)||!boundary_.OwnsMovement(actor)||render.frozen||render.transitionHeld
            ||(render.sample.locomotion&owner::NativeTransition)||!elapsed_||elapsed_>150)return false;
        const auto before=boundary_.CollisionPose(actor);if(!before||!nr::Valid(*before)||!nr::Valid(render.sample.body))return false;
        // Ground locomotion preserves vertical simulation. Other vertical/parent
        // transitions need their own verified binding, not a horizontal writer.
        if(std::fabs(before->position[1]-render.sample.body.position[1])>.15f)return false;
        alignas(16) auto delta=native_;
        for(auto n:delta)if(!std::isfinite(n))return false;
        delta[0]=render.sample.body.position[0]-before->position[0];delta[2]=render.sample.body.position[2]-before->position[2];
        const auto length=std::hypot(delta[0],delta[2]);
        const auto limit=Limit::Step(elapsed_);
        if(!std::isfinite(limit)||limit<=0)return false;
        if(length>limit){delta[0]*=limit/length;delta[2]*=limit/length;}
        const auto rotation=RotationDelta(before->rotation,render.sample.body.rotation);if(!rotation)return false;
        alignas(16) const auto turn=*rotation;
        // Publish one immutable command for native direction/amount/motion/weapon
        // consumers before the solver. Failure means no commit and zero intent.
        if(!boundary_.PublishIntent(actor,render)){boundary_.StopReplicaIntent(actor);return false;}
        suppliedDelta_=delta;suppliedRotation_=turn;supplied_=true;
        Original(delta.data(),turn.data());
        if(!Current(actor)||!boundary_.CommitReadbacks(actor,render))return false;
        return true;
    }
    void Finish(){
        if(invoked_){SetLastError(nativeError_);return;}
        if(Current(actor_)&&boundary_.OwnsMovement(actor_)&&!yielded_&&!boundary_.NativeTransition(actor_)){
            // Stale/disconnected/proof-loss hold retains exclusive ownership.
            // Never let the old path walker move the final position on timeout.
            alignas(16) auto hold=native_;hold[0]=hold[2]=0;
            alignas(16) const Quaternion noTurn{0,0,0,1};
            suppliedDelta_=hold;suppliedRotation_=noTurn;supplied_=true;
            Original(hold.data(),noTurn.data());
        }else Original(call_.displacement,call_.rotation);
    }
    bool Invoked()const{return invoked_;}
    bool Supplied()const{return supplied_;}
    const auto& SuppliedDelta()const{return suppliedDelta_;}
    const auto& SuppliedRotation()const{return suppliedRotation_;}
};
}
