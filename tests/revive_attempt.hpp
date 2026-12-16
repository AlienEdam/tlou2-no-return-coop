#pragma once
#include "revive_transport.hpp"
#include "../src/partner_health.hpp"
#include "../src/coop_death_scene.hpp"
#include "../src/coop_revive_pose.hpp"

namespace r256_revive_attempt_tests {
using namespace r249_revive_transport_tests;
using r249_revive_transport_tests::Check;
template<class Sign> void Run(const Sign& sign){
    for(bool hostPatient:{false,true}){
        const auto trial=[&](bool observe){
            Pair<Sign> pair(sign);pair.Ready();
            auto& patient=hostPatient?pair.host:pair.guest;
            auto& helper=hostPatient?pair.guest:pair.host;
            pair.Knock(patient);pair.Run(300);
            helper.metres=patient.metres=.60f;helper.held=true;pair.Run(950);
            Check(patient.See(pair.at).beingHelped,"help active at diagnostic boundary");
            // HUD reads at and beyond the continuity deadline must have no
            // effect on the signed frames still waiting to be processed.
            if(observe)for(unsigned i=0;i<64;++i){
                standalone::partner_health::Evidence trace{};
                trace.current.lease=1;
                trace.Visibility(true,false,patient.Time(pair.at)+400+i,51,"hide",standalone::coop_death::channel.Active()!=standalone::coop_death::Mode::Idle);
                Check(trace.hidden.tick&&!trace.hidden.terminal,"hide changed patient");
            }
            pair.Run(150);
            const auto result=patient.See(pair.at);
            Check(result.beingHelped,"diagnostic cancelled rescue");
            return std::array<Id,3>{result.progressMs,result.bleedRemainingMs,result.rescueAttempt};
        };
        Check(trial(false)==trial(true),"HUD observation changed rescue result");
    }
    std::cout<<"PASS r527 repeated HUD observations at help deadline preserve both rescue clocks\n";
    for(bool hostPatient:{false,true})for(bool loss:{false,true}){
        Pair<Sign> pair(sign);pair.Ready();
        auto& patient=hostPatient?pair.host:pair.guest;
        auto& helper=hostPatient?pair.guest:pair.host;
        pair.Knock(patient);pair.Run(300);
        auto ready=helper.See(pair.at);
        Check(ready.canOffer&&!ready.releaseToRetry&&!ready.helping&&!patient.See(pair.at).canOffer,"only the eligible rescuer sees Hold");
        helper.metres=.60f;patient.metres=.60f;helper.held=true;pair.Run(950);
        Check(helper.See(pair.at).helping&&patient.See(pair.at).beingHelped,"acknowledged rescue on both clocks");
        const auto oldAccept=patient.last;
        const auto previous=helper.See(pair.at).rescueAttempt;
        if(loss){
            (hostPatient?pair.gh:pair.hg)=false;pair.Run(525);
        }else{
            patient.metres=3.10f;pair.Run(150);
        }
        const auto denial=patient.last;
        rv::Packet denied{};Check(rv::Decode(denial,denied)&&denied.reply==rv::HelpReply::Cancelled&&
                                  denied.replyGesture==previous,"cancel identifies the exact old gesture");
        Check(!patient.See(pair.at).beingHelped&&!helper.See(pair.at).helping&&
              pair.Read(helper,oldAccept)&&!helper.See(pair.at).helping,"reordered acceptance cannot resurrect a denied gesture");
        patient.metres=.60f;pair.gh=pair.hg=true;pair.Run(650);
        const auto fresh=helper.See(pair.at);
        Check(fresh.helping&&fresh.rescueAttempt!=previous&&fresh.progressMs<650&&patient.See(pair.at).beingHelped,
              "a current offer and continuing mapped hold retry with fresh progress");
        Check(pair.Read(helper,denial)&&helper.See(pair.at).helping,"reordered denial cannot cancel a newer gesture");
        auto foreign=denied;foreign.serial+=10000;foreign.replyGesture+=40;
        foreign.bodies[0]++;Check(!pair.Read(helper,pair.Signed(foreign)),"patient cancellation cannot leave its own body pair");
        helper.channel.InterruptHelp(helper.Time(pair.at),helper.See(pair.at).binding);pair.Run(150);
        Check(helper.See(pair.at).rescueAttempt!=fresh.rescueAttempt&&helper.See(pair.at).progressMs<150,
              "damage discards the old gesture and its credit");
        helper.held=false;pair.Run(150);helper.held=true;pair.Run(4900);
        Check(!patient.See(pair.at).restorePending,"no early restore or credit from either earlier hold");
        pair.Run(550);auto restored=patient.See(pair.at);
        Check(restored.restorePending&&restored.progressMs==rv::HoldMs&&
              patient.channel.ConfirmRestore(patient.Time(pair.at),restored.localEpisode,restored.binding),
              "fresh full hold restores on the patient only");
        pair.Run(250);
        Check(!helper.See(pair.at).canOffer&&!helper.See(pair.at).releaseToRetry&&!helper.See(pair.at).helping,"recovery retires the old offer and input");
        const auto patientEvents=patient.channel.AttemptsJson(),helperEvents=helper.channel.AttemptsJson();
        Check(patientEvents.find(loss?"helper-packet-gap":"patient-out-of-range")!=std::string::npos&&
              patientEvents.find("five-seconds-complete")!=std::string::npos&&
              helperEvents.find("helper-damaged")!=std::string::npos&&helperEvents.find("patient-cancelled")!=std::string::npos,
              "each cause is attached to its role, episode and hold in the saved report");
        auto oldVersion=helper.last;oldVersion[3]='1';
        Check(!pair.Read(patient,oldVersion),"older signed-gesture protocol cannot arm this channel");
        auto invalid=denied;invalid.replyGesture=0;
        Check(!rv::Valid(invalid),"unsigned gesture decision rejected even in a signed packet");
        invalid=denied;invalid.phase=rv::Phase::Standing;invalid.rescued=invalid.episode;invalid.bleedMs=invalid.progressMs=0;
        Check(!rv::Valid(invalid),"standing patient cannot issue a cancellation or offer");
    }
    for(bool ownerIsHost:{false,true}){
        Pair<Sign> pair(sign);pair.Ready();
        auto& patient=ownerIsHost?pair.host:pair.guest;auto& helper=ownerIsHost?pair.guest:pair.host;
        pair.Knock(patient);pair.Run(300);patient.metres=4.f;helper.metres=.5f;pair.Run(250);
        helper.held=true;pair.Run(300);const auto pending=helper.See(pair.at);
        Check(!pending.pairUnavailable&&!pending.peerOffer&&!patient.See(pair.at).patientOffer,
              "in-range helper records a reachable pair with a withheld patient offer");
        Check(!pending.helping&&!pending.canOffer&&!pending.awaitingReply&&!patient.See(pair.at).beingHelped,
              "helper's close distance cannot offer or paint progress when the patient is out of reach");
        patient.metres=.5f;pair.Run(600);Check(helper.See(pair.at).helping,"ongoing held approach waits for genuine patient acceptance");
        (ownerIsHost?pair.hg:pair.gh)=false;pair.Run(525);
        const auto silent=helper.See(pair.at);
        patient.channel.SetCapable(false);
        const auto unavailable=patient.See(pair.at);
        Check(unavailable.pairUnavailable&&std::string_view(unavailable.pairUnavailable)=="local capability"&&
              !unavailable.patientOffer,"patient records the first failed pairing gate before a new gesture");
        patient.channel.SetCapable(true);Check(!silent.helping&&!silent.awaitingReply&&!silent.canOffer,
              "lost patient-to-helper traffic retires the displayed hold and any fresh offer");
        helper.held=false;(ownerIsHost?pair.hg:pair.gh)=true;pair.Run(350);
        Check(helper.See(pair.at).canOffer&&!patient.See(pair.at).beingHelped,"return path plus genuine release quickly reoffers");
        const auto room=helper.room.link;
        helper.channel.CloseEncounter(room.run,room.encounter);const auto left=helper.See(pair.at);
        Check(!left.helping&&!left.releaseToRetry&&!left.canOffer&&!left.awaitingReply,"no old controller hint after leaving");
    }
    for(bool hostPatient:{true,false}){
        Pair<Sign> pair(sign);pair.Ready();
        auto& patient=hostPatient?pair.host:pair.guest;
        auto& helper=hostPatient?pair.guest:pair.host;
        pair.Knock(patient);pair.Run(300);helper.held=true;pair.Run(650);
        const auto original=helper.See(pair.at).rescueAttempt;
        patient.channel.SetCapable(false);pair.Run(350);
        Check(original&&!helper.See(pair.at).helping&&!patient.See(pair.at).beingHelped,"pair-unavailable cancels a signed hold");
        patient.channel.SetCapable(true);pair.Run(500);
        const auto next=helper.See(pair.at);
        Check(next.helping&&next.rescueAttempt!=original&&next.progressMs<500&&
              patient.channel.AttemptsJson().find("local capability")!=std::string::npos,
              "held retry after pair-unavailable uses fresh patient offer and records the failing predicate");
        pair.Run(4300);Check(!patient.See(pair.at).restorePending,"interrupted time cannot count toward restore");
        pair.Run(600);Check(patient.See(pair.at).restorePending,"fresh signed hold completes after recovery");
    }
    for(bool release:{false,true}){
        Pair<Sign> pair(sign);pair.Ready();
        auto& patient=pair.host;auto& helper=pair.guest;
        pair.Knock(patient);pair.Run(350);helper.held=true;pair.Run(500);
        const auto old=helper.See(pair.at).rescueAttempt;
        Check(old&&patient.See(pair.at).beingHelped,"first gesture accepted");
        pair.hg=false;
        helper.channel.InterruptHelp(helper.Time(pair.at),helper.See(pair.at).binding);
        if(release){helper.held=false;pair.Step(15);helper.held=true;}
        pair.Step(15);
        rv::Packet pending{};
        Check(helper.See(pair.at).retryPending&&rv::Decode(helper.last,pending)&&!pending.helpTarget,
              "damage and re-press cannot recycle a cached patient offer");
        pair.hg=true;pair.Run(450);
        const auto retry=helper.See(pair.at);
        Check(retry.helping&&retry.rescueAttempt!=old&&retry.progressMs<450,"fresh offer restarts either input");
        pair.Run(5000);Check(patient.See(pair.at).restorePending,"patient owns the full retry");
    }
    for(bool hostPatient:{true,false}){
        Pair<Sign> pair(sign);pair.Ready();
        auto& patient=hostPatient?pair.host:pair.guest;
        auto& helper=hostPatient?pair.guest:pair.host;
        pair.Knock(patient);pair.Run(300);helper.held=true;pair.Run(500);
        auto owner=patient.See(pair.at);
        patient.channel.SetCapable(false,"partner health binding unavailable");pair.Run(350);
        Check(!patient.See(pair.at).patientOffer&&!helper.See(pair.at).helping,"lost pair capability interrupts");
        auto stale=owner;++stale.binding;
        patient.channel.SetCapable(false,"partner health binding unavailable",&stale);pair.Run(150);
        Check(!patient.See(pair.at).patientOffer,"stale owner cannot reoffer");
        patient.channel.SetCapable(false,"partner health binding unavailable",&owner);pair.Run(500);
        Check(patient.See(pair.at).verifiedPatientReady&&helper.See(pair.at).helping,"living owner renews offer");
        pair.Run(5000);
        const auto restored=patient.See(pair.at);
        Check(restored.restorePending&&patient.channel.ConfirmRestore(patient.Time(pair.at),owner.localEpisode,owner.binding),
              "full owner-verified retry can restore");
        pair.Run(250);
        Check(!patient.See(pair.at).armed&&!patient.See(pair.at).verifiedPatientReady&&!helper.See(pair.at).helping,
              "patient-only capability cannot arm a new injury");
    }
    std::puts("PASS r443 a verified living patient can reoffer on either seat after ordinary capability drops");
    std::puts("PASS r443 interrupted hold and re-press wait for a newer signed patient offer");
    std::puts("PASS r403 a held revive retries on renewed patient eligibility with a fresh five-second gesture");
    standalone::coop_revive_play::HoldInput input{};
    Check(!input.Read(false,false,true,0),"unbound raw keyboard E cannot start a rescue");
    Check(input.Read(true,false,false,0)&&input.Read(false,true,false,0)&&!input.Read(false,false,false,0),
          "a rebound keyboard or native DualSense uses the engine-mapped hold without default E or XInput");
    Check(input.Read(true,false,false,0x4000)&&input.Read(false,false,false,0x4000)&&!input.Read(false,false,false,0x1000),
          "a remapped pad pulse follows the same physical button until release");
    std::puts("PASS r256 acknowledged patient cancel, visible retry, reordered gestures and fresh full revives in both directions");
}
}
