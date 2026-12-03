#include "player_dodge_callback.hpp"

namespace standalone::player_dodge::dodge_callback {
extern "C" std::uintptr_t NrSignedDodgeTypeCheck(std::uintptr_t candidate,const void* descriptor,
    std::uintptr_t attacker,std::uintptr_t fallback,std::uintptr_t action){
    const auto selected=typeCheck(candidate);
    auto* scope=active;
    const auto decision=Decide(scope,descriptor,attacker,fallback,selected);
    if(decision==Merge::Stock||!action||(scope->action&&scope->action!=action))return selected;
    scope->action=action;
    switch(decision){
    case Merge::Null:++dodgeCallbackNull;break;
    case Merge::Agreed:++dodgeCallbackAgreed;break;
    case Merge::Fallback:{
        const auto error=GetLastError();
        const bool bound=scope->stillBound&&scope->stillBound(scope->binding);
        SetLastError(error);
        if(!bound){Refuse("dodge callback signed actors changed during initialization");break;}
        ++dodgeCallbackTargetsKept;
        return 0; // The original cmove picks the already resolved descriptor defender.
    }
    case Merge::Stock:break;
    }
    return selected;
}

extern "C" std::uintptr_t NrObserveDodgeEvent(std::uintptr_t out,std::uintptr_t target,std::uintptr_t action){
    const auto result=makeHandle(out,target);
    // The pinned instructions after this call unconditionally write the handle.
    if(auto* scope=active;scope&&action&&(!scope->action||scope->action==action)){
        ++scope->eventRetargets;
        ++dodgeEventRetargetsInScope;
    }
    return result;
}
}
