// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "bite_down.hpp"
#include "enemy_evaluation_fiber.hpp"

namespace standalone::bite_down {
// The action dispatch and nested VM call are synchronous. A nested
// unrelated command masks the outer one, including across a fiber switch.
inline r21_enemy_evaluation::FiberValues<Id> quiet;
inline Id (*issuer)(){};
inline std::atomic<Id> held{};
template<class Call> auto Command(Id count,bool readable,Id first,Call call){
    const DWORD error=GetLastError();
    const auto action=count==3&&readable&&!first&&issuer?issuer():0;
    decltype(call()) result{};
    auto invoke=[&]{SetLastError(error);result=call();};
    quiet.Within(action?&action:nullptr,[](void* work){(*static_cast<decltype(invoke)*>(work))();},&invoke);
    return result;
}
inline Id IssuingAction(bool deferred,bool direct){
    if(!enabled||deferred||!direct||!quiet.Any())return 0;
    const auto* action=quiet.Current();
    return action&&issuer&&*action==issuer()?*action:0;
}
}
