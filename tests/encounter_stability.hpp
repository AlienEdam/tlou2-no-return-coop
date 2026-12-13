#pragma once

namespace encounter_stability_tests {
inline void Run(){
    using r249_revive_transport_tests::Check;
    standalone::lethal_contacts::DispatchEvidence hit{};
    hit.physical=true;hit.key.victim.component=123;
    hit.HealthRequest(123,12);hit.HealthRequest(123,4);hit.HealthRequest(456,50);
    hit.HealthSet(456,0);hit.HealthSet(123,1);
    Check(hit.debitCalls==2&&hit.maxDebit==12&&hit.setCalls==1&&hit.lastSet==1,
          "physical health requests must name the same enemy component");

    native_join::Control host,guest;
    join_flow::Bytes32 key{};key[0]=1;
    host.Start(key,false);guest.Start(key,true);
    native_join::Presence local{},peer{};
    local.scene=peer.scene=native_join::Scene::Encounter;
    native_join::ControlMessage received{};
    const auto heartbeat=guest.Encode(native_join::ControlKind::State,peer,100);
    Check(host.Receive(heartbeat,100,received),"accept the first signed encounter heartbeat");
    const auto timeout=native_join::DisconnectTimeout(true,local,host.Peer(),0);
    Check(!host.Fresh(5100)&&timeout==90000,"stale encounter data expires before the pairing");
    Check(!host.Receive(heartbeat,5200,received)&&host.SeenAt()==100,"replay cannot renew a silent peer");
    Check(host.Receive(guest.Encode(native_join::ControlKind::State,peer,6100),6100,received)&&host.Fresh(6100),
          "a new signed heartbeat can resume the same session after the original five-second limit");
    peer.scene=native_join::Scene::Hub;
    Check(native_join::DisconnectTimeout(true,local,peer,0)==5000,"ordinary scene mismatch keeps the original deadline");
    std::puts("PASS r468 downed owner health replacement and encounter disconnect grace");
}
}
