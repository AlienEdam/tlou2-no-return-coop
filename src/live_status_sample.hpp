#pragma once
#include "coop_profile.hpp"
#include "frame_cost.hpp"
#include "lib/run-join/encounter-join/run_socket_trace.hpp"
#include "encounter_wait.hpp"
#include "lib/join-run/network.hpp"

namespace standalone {
// A terminal sample survives the quiet A/B mode. A subsequent pairing opens a
// new reporting interval and needs its own terminal sample.
class LiveStatusSchedule {
    bool enabled;
    bool ended{};
public:
    explicit LiveStatusSchedule(bool periodic):enabled(periodic){}
    void Paired(){ended=false;}
    bool Due(bool cadence,bool leaving) const {return cadence&&(enabled||leaving);}
    void Published(bool leaving){ended=leaving;}
    bool NeedsFinal() const {return !ended;}
    static bool ReadOption(const wchar_t* ini){
        return GetPrivateProfileIntW(coop_profile::Section(ini),L"StatusReport",1,ini)!=0;
    }
};
struct LiveStatusSample {
    native_join::Network::StatusView join;
    encounter_join::RunSocketTrace runSocket;
    encounter_join::Role role{};
    std::uint64_t now{};
    bool runLive{},pinAuditComplete{};
    std::uint32_t sequence{};
    FrameCost frameCost;
    entry_wait::Controller entryBarrier;
    void CaptureWorker(std::uint64_t tick,encounter_join::Role localRole,bool live,std::uint32_t seq,
                       bool paired,FrameCost& costs,const entry_wait::Controller& entry,bool audited){
        costs.Observe(tick,native_join::shared.frames.load(),paired&&native_join::shared.actorAllowed.load());
        now=tick;role=localRole;runLive=live;sequence=seq;
        frameCost=costs;entryBarrier=entry;pinAuditComplete=audited;
    }
};
std::string BuildLiveStatus(const LiveStatusSample& sample);
}
