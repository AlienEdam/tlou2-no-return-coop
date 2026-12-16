// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>

namespace native_join {
// One launch, one idle interval. The join service can certify inactivity
// only before any networking starts. Even a cancelled request ends it.
class NetworkActivity {
    enum class Phase {Unknown,Idle,Started};
    std::atomic<Phase> phase{Phase::Unknown};
    using Notify=void(*)();
    std::atomic<Notify> revoke{};
public:
    bool Initialize(Notify close){
        if(!close||phase.load()!=Phase::Unknown)return false;
        revoke.store(close);
        auto expected=Phase::Unknown;
        return phase.compare_exchange_strong(expected,Phase::Idle);
    }
    bool Idle()const{return phase.load()==Phase::Idle;}
    // Called under the join mutex. A short-code worker can be publishing
    // or polling before the direct path has a peer (or even a socket).
    template<class Service> bool IdleLocked(const Service& service){
        if(service.path.active||service.path.peer.port||service.path.paired)Begin();
        if constexpr(requires{service.lobby;}){
            using PhaseType=decltype(service.lobby.phase);
            if(service.lobby.phase!=PhaseType::Off)Begin();
        }
        return Idle();
    }
    void Begin(){
        phase.store(Phase::Started);
        if(auto close=revoke.load())close();
    }
};
inline NetworkActivity networkActivity;
}
