// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/tw_player_trace.hpp"
#include <stdexcept>

namespace tw_player_trace_tests {
namespace trace=standalone::tw_trace;
inline void Check(bool value,const char* message){
    if(!value)throw std::runtime_error(message);
}
inline void RetainedOwnerDodge(trace::Recorder& tape){
    constexpr trace::Scope scope{601,602,10,11,89,1,3};
    auto otherRun=scope;
    otherRun.start=2;
    tape.StartSession(scope.hostBoot,scope.guestBoot,false);
    const auto sample=[&](const trace::Scope& actor,unsigned seq,unsigned at,float x,bool fresh=true){
        const trace::Pose pose{{x,2,3},{0,0,0,1}};
        tape.BeginTick(42,seq);
        tape.Owner(actor,42,seq,seq,fresh,pose,17,at);
    };
    tape.RetainOwnerDodge(701,702,scope.start,800);
    sample(scope,1,850,10);
    sample(scope,2,900,471.375f);
    tape.RetainOwnerDodge(scope.hostBoot,scope.guestBoot,scope.start,1000);
    sample(scope,3,1020,537.125f);
    const auto post=tape.ObservePost(tape.Attachment(true,42));
    const trace::Pose physical{{537.25f,2,3},{0,0,0,1}};
    tape.Post(post,&physical,&physical);
    sample(scope,4,1050,542.375f,false);
    sample(otherRun,5,1070,10);
    sample(otherRun,6,1100,553.375f);
    sample(scope,7,2670,10);
    sample(scope,8,2680,564.375f);
    for(unsigned i=64;i<2300;++i)sample(scope,i,3000+16*i,80.f+.125f*i);
    const auto saved=tape.Json();
    Check(saved.find("[537.125,2,3,0,0,0,1]")!=std::string::npos&&
          saved.find("[537.25,2,3,0,0,0,1]")!=std::string::npos,
          "later ordinary travel preserves the signed dodge's original source and native readback");
    for(const char* p:{"471.375","542.375","553.375","564.375"})
        Check(saved.find(p)==std::string::npos,"foreign session, fallback, other run and expired samples have ordinary retention");
    tape.StartSession(701,702,false);
    Check(tape.Json().find("537.125")==std::string::npos,"reconnection clears retained owner dodges");
}
inline void Units(){
    trace::Recorder tape;
    constexpr trace::Scope local{9007199254741017ULL,9007199254743401ULL,10,11,89,0,2};
    constexpr trace::Scope partner{local.hostBoot,local.guestBoot,10,11,44,0,9};
    const trace::Pose good{{1.25f,2,3},{0,0,0,1}};
    const trace::Pose stale{{813.75f,0,0},{0,1,0,0}};
    const auto stable=[&](trace::Pose& p){p=good;return true;};
    const auto other=[&](trace::Pose& p){p=stale;return true;};
    const auto missing=[](trace::Pose&){return false;};
    const auto both=trace::ReadPresentation(stable,other);
    Check(both.Body()&&both.Rig()&&both.Body()->position==good.position&&both.Rig()->rotation==stale.rotation,
          "stable logical body brackets an independent rig observation");
    const auto noRig=trace::ReadPresentation(stable,missing);
    Check(noRig.Body()&&!noRig.Rig(),"a missing skeleton leaves the stable logical measurement observable");
    unsigned reads{};
    const auto changed=trace::ReadPresentation([&](trace::Pose& p){p=reads++?stale:good;return true;},other);
    Check(reads==2&&!changed.Body()&&!changed.Rig(),"a body change during the rig read discards both phases");
    constexpr std::uint64_t lease=422;
    tape.StartSession(local.hostBoot,local.guestBoot,false);
    tape.BeginTick(lease,100);
    constexpr std::uint64_t session=17;
    const trace::WitnessLife ownerLife{session,local.stream,0},remoteLife{session,partner.stream,52};
    trace::ContactSampleWindow window;
    Check(!window.Due(lease,remoteLife,1990,false)&&window.Due(lease,remoteLife,2000,true)&&
          !window.Due(lease,remoteLife,2016,true)&&window.Due(lease,remoteLife,2041,true),
          "only a dodge opens the limited-rate passive measurement window");
    Check(window.Due(lease,remoteLife,2055,false)&&!window.Due(lease,remoteLife,2070,false)&&
          window.Due(lease,remoteLife,2100,false)&&!window.Due(lease,remoteLife,2300,false),
          "record the release and a following presented frame before retiring the window");
    Check(window.Due(lease,remoteLife,2400,true)&&!window.Due(lease+1,remoteLife,2410,false)&&
          window.Due(lease,remoteLife,2500,true)&&!window.Due(lease,{session,partner.stream,53},2510,false)&&
          window.Due(lease,remoteLife,2600,true)&&!window.Due(lease,{session+1,partner.stream,52},2610,false),
          "a different actor, life interval or session cannot inherit a previous release");
    tape.ObserveContact(partner,lease,23501,8,52,true,true,false,noRig);
    tape.ObserveContact(partner,lease,23541,10,52,false,false,true,both);
    const auto passive=tape.Json();
    Check(passive.find("\"partnerContactObservations\":[[0,23501,422,8,52,1,1,0,[1.25,2,3,0,0,0,1],null]")!=std::string::npos&&
          passive.find("23541,422,10,52,0,0,1,[1.25,2,3,0,0,0,1],[813.75,0,0,0,1,0,0]")!=std::string::npos&&
          passive.find("\"receivers\":[]")!=std::string::npos,
          "passive held and released observations retain independent body and rig and never certify a placement");
    tape.StartSession(111,222,true);
    Check(tape.Json().find("\"partnerContactObservations\":[]")!=std::string::npos,"new pairing clears the passive journal");
    tape.StartSession(local.hostBoot,local.guestBoot,false);
    tape.Owner(local,lease,100,3,true,good,session,23450);
    auto localJob=tape.Attachment(true,lease);
    Check(localJob&&localJob.look==local.look,"movement owner capture is tied to the outfit");
    standalone::tw_movement::Display draw{};
    draw.locator=good;draw.sourceSeq=3;draw.upperSeq=4;draw.fraction=.25f;
    draw.locatorValid=draw.buffered=true;
    tape.BeforeSet(lease);
    tape.Receiver(partner,lease,100,draw,&good,true,true,session,remoteLife.interval,23451);
    const auto earlier=tape.Attachment(false,lease),later=tape.Attachment(false,lease);
    Check(earlier&&later&&earlier.look==partner.look,"remote entry points at the presented outfit");
    const auto laterReturn=tape.ObservePost(later),lastReturn=tape.ObservePost(earlier);
    tape.Post(lastReturn,&good,&good);
    tape.Post(laterReturn,&stale,&stale);
    Check(!tape.Attachment(false,lease+1),"movement job from a retired lease cannot claim the root");
    tape.Post(tape.ObservePost(localJob),&good,&good);
    tape.BeginTick(lease,101);
    Check(!tape.ObservePost(earlier),"attachment completion crossing the next game tick is rejected");
    const auto next=tape.Previous(lease,101);
    Check(bool(next),"next ordinary tick can read the last selection before placing another");
    const auto nextOwner=tape.PreviousOwner(lease,101);
    Check(nextOwner&&nextOwner.owner&&nextOwner.look==local.look&&!next.owner&&next.look==partner.look,
          "both late observations require the matching seat, appearance and tick");
    const trace::Pose ownerRig{{3.125f,2,3},{0,0,0,1}},peerRig{{4.375f,2,3},{0,0,0,1}};
    tape.Next(next,{session+1,partner.stream,52},&stale,&stale);
    tape.Next(next,{session,partner.stream+1,52},&stale,&stale);
    tape.Next(next,{session,partner.stream,53},&stale,&stale);
    Check(bool(tape.Previous(lease,101)),"a new session, stream or signed life cannot certify the prior placement");
    tape.Next(next,remoteLife,&good,&peerRig);
    tape.Next(next,remoteLife,&stale,&stale);
    Check(!tape.Previous(lease,101)&&bool(tape.PreviousOwner(lease,101)),
          "observing the replica leaves the owner's late phase available");
    tape.Next(nextOwner,{0,local.stream,0},&stale,&stale);
    Check(bool(tape.PreviousOwner(lease,101)),"a withdrawn local owner cannot certify the prior pose");
    tape.Next(nextOwner,ownerLife,&good,&ownerRig);
    tape.Next(nextOwner,ownerLife,&stale,&stale);
    std::string json;
    Check(tape.TakeJson(json,10000),"first private trace snapshot is flushed");
    Check(json.find("813.75")==std::string::npos&&json.find("9007199254741017")!=std::string::npos&&
          json.find("\"role\":\"guest\"")!=std::string::npos,"JSON preserves IDs, callback order and role");
    Check(json.find("\"schema\":2")!=std::string::npos&&json.find("[3.125,2,3,0,0,0,1]")!=std::string::npos&&
          json.find("[4.375,2,3,0,0,0,1]")!=std::string::npos,"the two actual late rig observations have distinct values");
    Check(json.find("\"sampleUptimeMs\":{\"owners\":[23450],\"receivers\":[23451]}")!=std::string::npos,
          "sample uptimes match their respective owner and receiver rows");
    Check(!tape.TakeJson(json,20000),"idle trace cannot rewrite its snapshot");
    tape.RetrySave();
    Check(tape.TakeJson(json,20001),"failed sidecar persistence can be retried");
    draw.sourceSeq=35;draw.upperSeq=36;draw.locator=stale;
    tape.Receiver(partner,lease,101,draw,&stale,true);
    const auto old=tape.Attachment(false,lease);
    const auto oldObservation=tape.ObservePost(old);
    tape.BeforeSet(lease);
    Check(!tape.ObservePost(old)&&!tape.Previous(lease,102),"a native SET retires old post and next observations");
    tape.Post(oldObservation,&good,&good);
    tape.Owner(local,lease,101,4,false,good);
    localJob=tape.Attachment(true,lease);
    tape.Hold(lease);
    Check(bool(tape.ObservePost(localJob)),"engine ownership of the partner leaves local capture available");
    Check(tape.Summary().find("\"fallbackFrames\":1")!=std::string::npos,"repeated owner body capture is marked");
    draw.sourceSeq=21;draw.upperSeq=22;
    tape.Receiver(partner,lease,101,draw,nullptr,true,false);
    Check(!tape.Attachment(false,lease)&&tape.TakeJson(json,20003,true)&&
          json.find("\"setFailures\":[[")!=std::string::npos&&json.find(",1,21,101]")!=std::string::npos,
          "a failed SET outside the sampled frame window remains a scoped failure");
    // Disconnect and rejoining under a different boot must not conflate identical
    // stream and source sequence numbers.
    tape.StartSession(0,0,true);
    Check(tape.Json().find("9007199254741017")!=std::string::npos,"disconnect retains the completed run");
    tape.StartSession(111,222,true);
    Check(tape.TakeJson(json,25000)&&json.find("\"hostBoot\":\"111\",\"guestBoot\":\"222\"")!=std::string::npos&&
          json.find("\"owners\":[]")!=std::string::npos,"an empty new paired session replaces the old sidecar evidence");
    tape.Owner(local,lease,102,5,true,good);
    Check(!tape.Attachment(true,lease)&&tape.Json().find("\"owners\":[]")!=std::string::npos,
          "late capture from prior boot cannot populate a new session");
    Check(tape.Json().find("\"role\":\"host\"")!=std::string::npos,"role changes are scoped to new boots");

    trace::Recorder standing;
    for(std::uint32_t i=1;i<=400;++i){
        standing.BeginTick(lease,i);standing.Owner(local,lease,i,i,true,good);
    }
    Check(standing.TakeJson(json,100000),"initial standing endpoints are preserved");
    for(std::uint32_t i=401;i<=2000;++i){
        standing.BeginTick(lease,i);standing.Owner(local,lease,i,i,true,good);
    }
    Check(!standing.TakeJson(json,120000),"standing characters leave the saved evidence intact");
    RetainedOwnerDodge(tape);
}
}

