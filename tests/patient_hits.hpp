#pragma once
#include "revive_transport.hpp"
#include "../src/coop_revive_damage.hpp"

namespace r251_patient_hit_tests {
namespace fixture=r249_revive_transport_tests;
using fixture::Check;

template<class Sign> void Run(const Sign& sign){
    Check(standalone::coop_revive_health::PatientDispatchResult(0xb7c7b6)==1&&
          standalone::coop_revive_health::PatientDispatchResult(0xb7c7b7)==0,"verified stock caller skips patient response");
    nr_enemy::View hostile{};
    hostile.key.run=12;hostile.key.encounter=8;hostile.key.book=3;
    hostile.key.spawner=7;hostile.key.occurrence=1;hostile.key.id=42;hostile.alive=true;
    nr_enemy::Link room{};room.run=12;room.encounter=8;
    const auto eligible=[&]{return standalone::coop_revive_health::PatientHitSource(hostile,room,42);};
    Check(eligible(),"current hostile contact reaches patient policy");
    hostile.friendly=true;Check(!eligible(),"friendly contact passes");hostile.friendly=false;
    hostile.killed=true;Check(!eligible(),"retired attacker passes");hostile.killed=false;
    hostile.alive=false;Check(!eligible(),"dead attacker passes");hostile.alive=true;
    ++room.encounter;Check(!eligible(),"wrong encounter passes");--room.encounter;
    ++room.run;Check(!eligible(),"wrong run passes");--room.run;
    ++hostile.key.id;Check(!eligible(),"unrelated roster occurrence passes");
    for(bool hostPatient:{true,false}){
        fixture::Pair<Sign> pair(sign);pair.Ready();
        auto& patient=hostPatient?pair.host:pair.guest;
        auto& helper=hostPatient?pair.guest:pair.host;
        const auto initial=patient.See(pair.at);
        Check(!initial.ProtectsFromHits(initial.binding,true),"standing owner takes ordinary hits");
        pair.Knock(patient);pair.Run(600);
        const auto down=patient.See(pair.at),observed=helper.See(pair.at);
        Check(down.bleedRemainingMs==fixture::rv::InitialBleedMs-600&&down.ProtectsFromHits(down.binding,true)&&
              !down.ProtectsFromHits(down.binding,false)&&!down.ProtectsFromHits(0,true)&&
              !down.ProtectsFromHits(down.binding+1,true),"only this binding's downed physical seat is protected");
        Check(observed.remoteEpisode==down.localEpisode&&observed.ProtectsFromHits(observed.binding,false)&&
              !observed.ProtectsFromHits(observed.binding,true),"helper can be hit beside the signed downed copy");
        const auto stale=patient.last;
        pair.Run(775);const auto later=patient.See(pair.at);
        Check(later.bleedRemainingMs==fixture::rv::InitialBleedMs-1375&&later.ProtectsFromHits(later.binding,true),"normal elapsed time controls the rescue window");
        helper.held=true;pair.Run(5500);
        const auto finishing=patient.See(pair.at);
        Check(finishing.restorePending&&finishing.ProtectsFromHits(finishing.binding,true)&&
              patient.channel.ConfirmRestore(patient.Time(pair.at),finishing.localEpisode,finishing.binding),
              "the patient is protected through native health handback");
        pair.Run(300);Check(pair.Read(helper,stale),"packet from the completed down is an inert duplicate");
        const auto recovered=patient.See(pair.at),partner=helper.See(pair.at);
        Check(!recovered.firstPatientBinding&&!recovered.ProtectsFromHits(recovered.binding,true)&&!partner.ProtectsFromHits(partner.binding,false),
              "ordinary targeting and health are eligible again after rescue");
        helper.held=false;pair.Run(150);pair.Knock(patient);pair.Run(350);
        pair.hg=pair.gh=false;pair.Run(1100);
        const auto disconnected=helper.See(pair.at);
        Check(!disconnected.ProtectsFromHits(disconnected.binding,false),"a stale partner report cannot protect an unrelated copy");
        patient.channel.CloseEncounter(patient.room.link.run,patient.room.link.encounter);
        Check(!patient.See(pair.at).ProtectsFromHits(recovered.binding,true),"ordinary stock encounter closure revokes the patient");

        fixture::Pair<Sign> rebound(sign);rebound.Ready();
        auto& original=hostPatient?rebound.host:rebound.guest;
        rebound.Knock(original);const auto injury=original.See(rebound.at);
        const unsigned helperSlot=hostPatient?1u:0u;
        for(unsigned n=0;n<2;++n){
            ++rebound.host.room.bodies[helperSlot];++rebound.guest.room.bodies[helperSlot];rebound.Run(300);
            const auto saved=original.See(rebound.at);
            Check(saved.binding>injury.binding&&saved.firstPatientBinding==injury.binding&&saved.localEpisode==injury.localEpisode,
                  "successive helper replacements retain the original physical injury binding");
        }
        ++original.physical.generation;rebound.Run(200);
        const auto replacement=original.See(rebound.at);
        Check(!replacement.firstPatientBinding&&!replacement.localDown,"a new physical actor cannot inherit a previous-generation rescue");
    }
    std::puts("PASS r251 follow-up hits protect only the current downed owner and signed copy until the health handback");
}
}
