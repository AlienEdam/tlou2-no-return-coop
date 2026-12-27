#pragma once
#include "../src/encounter_wait.hpp"
#include "../src/script_clock.hpp"
#include "script_context.hpp"
#include <intrin.h>

namespace entry_fixture {
namespace wait=standalone::entry_wait;
namespace ej=encounter_join;
namespace nj=native_join;
namespace sc=standalone::script_clock;
struct ClockVm {
    std::uint64_t received{},response{};
    unsigned calls{};
    bool returnPointer=true;
};
inline std::uint64_t* __fastcall ClockWrapper(std::uint64_t* out,std::uint64_t count,const std::uint64_t* args,void* vm){
    auto& call=*static_cast<ClockVm*>(vm);
    if(count!=1||!args||!out)return nullptr;
    ++call.calls;call.received=args[0];out[0]=call.response;return call.returnPointer?out:nullptr;
}
__declspec(noinline) inline std::uint64_t* __fastcall IllegalClock(std::uint64_t* out,std::uint64_t,const std::uint64_t*,void*){
    __ud2();return out;
}
inline void ClockDispatch(){
    sc::Dispatch calls;
    const std::uintptr_t base=0x10000000;
    unsigned matched{};
    auto exact=[&](const sc::Wrapper& w){
        ++matched;
        return (w.entry==0xd3afb0&&w.length==0xa5&&w.fingerprint==0xbde95a0ca5e66cc5ULL)||
               (w.entry==0x423f00&&w.length==0x13b&&w.fingerprint==0x40277ab60535b0fbULL);
    };
    Check(calls.Bind(base,exact)&&matched==2&&reinterpret_cast<std::uintptr_t>(calls.current)==base+0xd3afb0&&
          reinterpret_cast<std::uintptr_t>(calls.multiplier)==base+0x423f00,"dispatch uses each full registered wrapper, including the current-time prologue");
    Check(!calls.Bind(base,[](const sc::Wrapper& w){return w.entry==0xd3afc0||w.entry==0x423f00;})&&
          !calls.current&&!calls.multiplier,"an r9 body-only clock match rejects and clears both callable addresses");
    calls={ClockWrapper,ClockWrapper};ClockVm vm;float seconds=8.f;
    Check(calls.Read(&vm,seconds)&&seconds==0.f&&vm.received==1&&vm.calls==1,"current-time uses one integer selector and zero seconds is valid");
    vm.response=std::bit_cast<std::uint32_t>(12.75f);
    Check(calls.Read(&vm,seconds)&&seconds==12.75f,"current-time decodes the float from retail's result slot");
    vm.response=1;
    Check(calls.Set(&vm,ej::HoldClock)&&vm.received==std::bit_cast<std::uint32_t>(ej::HoldClock)&&
          calls.Set(&vm,ej::TrimClock)&&vm.received==std::bit_cast<std::uint32_t>(ej::TrimClock),"the multiplier receives one float argument and native acknowledgement");
    vm.response=0;
    Check(!calls.Set(&vm,ej::HoldClock),"a multiplier refusal cannot count as a native hold");
    vm.returnPointer=false;
    Check(!calls.Read(&vm,seconds)&&seconds==12.75f,"a refused native leaves the last output untouched");
    r15_context_fixture::TestFiber owner;
    standalone::r15_context::Scope admission;
    Check(bool(admission),"injected clock runs in the same idle fiber admitted by the real script service");
    EXCEPTION_RECORD record{};EXCEPTION_POINTERS exception{&record,nullptr};
    record.ExceptionCode=EXCEPTION_ILLEGAL_INSTRUCTION;record.ExceptionAddress=reinterpret_cast<void*>(&ClockWrapper);
    Check(sc::ClockException(&exception,&IllegalClock)==EXCEPTION_CONTINUE_SEARCH,"a callee's illegal instruction retains its fault location");
    record.ExceptionAddress=reinterpret_cast<void*>(&IllegalClock);
    {r15_context_fixture::TestFiber foreign;Check(sc::ClockException(&exception,&IllegalClock)==EXCEPTION_CONTINUE_SEARCH,"a foreign idle fiber cannot refuse the clock's illegal instruction");}
    owner.SetDepth(0);
    Check(sc::ClockException(&exception,&IllegalClock)==EXCEPTION_CONTINUE_SEARCH,"a populated SsArgs stack keeps the original illegal instruction");
    owner.SetDepth(-1);record.ExceptionCode=EXCEPTION_BREAKPOINT;
    Check(sc::ClockException(&exception,&IllegalClock)==EXCEPTION_CONTINUE_SEARCH,"an actual breakpoint at the clock entry is still a stock assertion");
    calls={IllegalClock,IllegalClock};
    Check(!calls.Read(&vm,seconds)&&!calls.Set(&vm,ej::HoldClock),"illegal instructions inside a correctly entered leaf are refused");
    struct FailedReader {
        sc::Dispatch& dispatch;ClockVm& context;unsigned reads{},sets{};
        bool ReadClock(float& out){++reads;return dispatch.Read(&context,out);}
        bool SetClock(float rate){++sets;return dispatch.Set(&context,rate);}
    } game{calls,vm};
    wait::ClockLease lease;lease.Set(11,100,wait::Mode::Hold);
    lease.Script(game,100,11);lease.Script(game,101,11);
    Check(lease.Failed(11)&&lease.nativeFailures==1&&game.reads==1&&!game.sets&&!lease.Sample(11,101).key,
          "a failed clock read ends the encounter lease before a multiplier call or retry");
}
struct GameClock {
    std::uint64_t prior{};
    double seconds{};
    float frameRate=1.f;
    bool refuse{};
    unsigned reads{},holds{},trims{};
    void Frame(std::uint64_t now){
        if(prior)seconds+=static_cast<double>(now-prior)*frameRate/1000.;
        prior=now;frameRate=1.f;
    }
    bool ReadClock(float& out){out=static_cast<float>(seconds);++reads;return true;}
    bool SetClock(float rate){
        Check(rate==ej::HoldClock||rate==ej::TrimClock,"retail receives a nonzero, known per-frame multiplier");
        if(refuse)return false;
        frameRate=rate;
        if(rate==ej::HoldClock)++holds;else ++trims;
        return true;
    }
};
inline nj::Presence Ready(std::uint32_t seq,std::uint64_t now){
    nj::Presence p;p.scene=nj::Scene::Encounter;p.place={41,51,seq};p.rules=17;
    p.boardKnown=p.spawned=p.bodyReady=true;p.board[0]=11;p.body=Sample(16);
    p.replicaReadyAt=now;p.replicaReadyStart=seq;return p;
}
inline nj::Presence Send(nj::Control& sender,nj::Control& receiver,nj::Presence here,std::uint64_t now){
    nj::ControlMessage msg;
    Check(receiver.Receive(sender.Encode(nj::ControlKind::State,here),now,msg),"signed encounter report accepted");
    return msg.presence;
}
inline void Wire(){
    nj::Control a,b;join_flow::Bytes32 key{};key[1]=93;a.Start(key,false);b.Start(key,true);
    auto p=Ready(7,10);p.clockStart=7;p.entryElapsedMs=0;p.partnerSeenStart=7;
    auto packet=a.Encode(nj::ControlKind::State,p);
    auto changed=packet;changed[18]^=32;nj::ControlMessage read;
    Check(!b.Receive(changed,10,read),"readiness acknowledgement is authenticated");
    changed=packet;changed[132]^=4;
    Check(!b.Receive(changed,10,read),"elapsed clock is authenticated");
    Check(b.Receive(packet,10,read)&&read.presence.partnerSeenStart==7&&read.presence.replicaReadyStart==7&&
          read.presence.clockStart==7&&read.presence.entryElapsedMs==0,"zero elapsed game time and both scoped readiness flags survive encoding");
    p.place.start=8;const auto next=Send(a,b,p,20);
    Check(!next.partnerSeenStart&&!next.replicaReadyStart&&!next.clockStart&&next.entryElapsedMs==nj::UnknownElapsed,
          "old encounter data cannot be advertised under the next start");
    p.place.start=7;p.scene=nj::Scene::Hub;const auto hub=Send(a,b,p,30);
    Check(!hub.replicaReadyStart&&!hub.clockStart,"hideout cannot advertise encounter readiness or elapsed time");
    p.scene=nj::Scene::Encounter;p.bodyReady=false;const auto missingBody=Send(a,b,p,40);
    Check(!missingBody.partnerSeenStart&&!missingBody.replicaReadyStart,"a missing primary body withdraws the replica acknowledgement");
    Check(!b.Receive(packet,41,read),"stale ready packet cannot re-arm the barrier");
    auto slow=hub,fast=Ready(9,60);fast.readyStart=slow.readyStart=9;
    Check(nj::WaitingForLevel(fast,slow,9)&&nj::WaitingForLevel(slow,fast,9),
          "same signed departure gets streaming grace when a stalled loader's last scene is the hideout");
    slow.scene=nj::Scene::Encounter;
    Check(nj::WaitingForLevel(fast,slow,9)&&!nj::WaitingForLevel(fast,slow,0)&&!nj::WaitingForLevel(fast,slow,10),
          "the normal disconnect timeout returns after entry release or a different start");
}
inline void WaitingAndCleanup(){
    wait::Controller ctrl;
    wait::Observation x;x.epoch=3;x.seq=1;x.authorized=x.following=x.fresh=true;x.now=100;
    x.here=Ready(x.seq,x.now);x.peer=x.here;
    x.peer.scene=nj::Scene::Loading;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Settling&&ctrl.State()==wait::Reason::PeerLoad,"fast PC keeps retail setup time while awaiting the slow loader");
    x.now+=ej::SettleMs;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Hold,"first PC holds its game clock during partner loading");
    x.peer=Ready(x.seq,x.now);x.here=x.peer;
    x.peer.place.sub++;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Hold&&ctrl.State()==wait::Reason::Place,"a different level never releases entry");
    x.peer.place=x.here.place;x.peer.rules++;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Hold&&ctrl.State()==wait::Reason::Run,"a different ruleset never releases entry");
    x.peer=x.here;x.fresh=false;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Hold&&ctrl.State()==wait::Reason::PeerControl,"stale control never releases entry");
    x.fresh=true;x.peer.replicaReadyStart=0;
    x.now+=ej::ReadyMaxMs+10;x.here.replicaReadyAt=x.now;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Hold&&ctrl.State()==wait::Reason::PeerReplica,"scene arrival alone cannot exhaust r97's outfit timeout");
    x.peer.replicaReadyStart=x.seq;
    const auto partial=ctrl.Step(x,{});
    Check(partial.mode==wait::Mode::Hold&&partial.seenStart==1&&ctrl.State()==wait::Reason::Acknowledgement,
          "a local observation of both replicas must be acknowledged");
    x.here.replicaReadyAt=x.now-nj::ReplicaReportMs-1;
    Check(ctrl.Step(x,{}).seenStart==0&&ctrl.State()==wait::Reason::LocalReplica,"stale attachment verification withdraws readiness");
    x.authorized=false;x.failure=nj::Failure::Disconnected;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Idle&&ctrl.Json(x.now).find("peer_disconnected")!=std::string::npos,
          "authenticated session loss immediately releases the game");
    x.authorized=true;x.failure=nj::Failure::None;x.epoch++;
    x.here.replicaReadyAt=x.now;x.peer.partnerSeenStart=0;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Settling,"new pairing can reuse a start sequence from a disconnected run");
    x.now+=ej::MaxHoldMs;
    const auto timeout=ctrl.Step(x,{});
    Check(timeout.mode==wait::Mode::Idle&&timeout.fail==nj::Failure::EncounterWait&&ctrl.State()==wait::Reason::TimedOut&&
          ctrl.Step(x,{}).fail==nj::Failure::None,"a missing partner terminates the encounter wait exactly once");
    x.seq++;x.now+=20;x.here=Ready(x.seq,x.now);x.peer=x.here;x.peer.partnerSeenStart=x.seq;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Observe&&ctrl.State()==wait::Reason::Released,"new encounter accepts only its own ready pair");
    x.peer.replicaReadyStart=0;x.here.scene=nj::Scene::Hub;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Idle,"returning to the hideout gives up the encounter clock");
    x.here.scene=nj::Scene::Encounter;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Idle,"a completed old sequence cannot rehold after leaving");
    x.seq++;x.now+=20;x.here=Ready(x.seq,x.now);x.peer=x.here;x.peer.scene=nj::Scene::Loading;
    Check(ctrl.Step(x,{}).mode==wait::Mode::Settling,"the next board encounter starts a new loading barrier");
    x.clockFault=true;
    Check(ctrl.Step(x,{}).fail==nj::Failure::EncounterClock&&ctrl.State()==wait::Reason::ClockFailure,"a refused retail hold ends the wait without reporting both players ready");
}
// r828 play: both maps took longer than a minute. Both PCs gave up and asked to
// quit during the load, and neither game ever left the loading screen.
inline void SlowLoads(){
    for(const unsigned slowMs:{70000u,200000u,590000u}){
        wait::Controller gate;wait::Observation x;
        x.now=1000;x.epoch=5;x.seq=1;x.authorized=x.fresh=x.following=true;
        x.here=Ready(1,x.now);x.peer=x.here;x.here.readyStart=x.peer.readyStart=1;
        x.peer.scene=nj::Scene::Loading;
        const auto arrived=x.now;
        for(;x.now<arrived+slowMs;x.now+=500){
            // A busy loader may miss reports. Its last one can still name the hideout.
            x.fresh=x.now%2000!=0;x.peer.scene=x.fresh?nj::Scene::Loading:nj::Scene::Hub;
            Check(gate.Step(x,{}).fail==nj::Failure::None,"wait for a slow partner");
        }
        x.fresh=true;x.peer.scene=nj::Scene::Encounter;x.peer.spawned=false;
        const auto both=x.now;
        for(;x.now<both+wait::ArrivalMs-500;x.now+=500)
            Check(gate.Step(x,{}).fail==nj::Failure::None&&gate.State()!=wait::Reason::Released,"a full minute for the bodies after the load");
        // The clocks get their usual moment to line up, however long the load was.
        bool aligned{};
        for(const auto placed=x.now;x.now<placed+3000&&gate.State()!=wait::Reason::Released;x.now+=100){
            x.peer=Ready(1,x.now);x.here=x.peer;x.peer.partnerSeenStart=1;
            Check(gate.Step(x,{}).fail==nj::Failure::None,"line up the clocks");
            aligned|=gate.State()==wait::Reason::Alignment;
        }
        Check(aligned&&gate.State()==wait::Reason::Released&&!gate.Entering(),"a slow load still ends in the encounter");
    }
    {
        // Alive, but never leaving its hideout: a minute is enough.
        wait::Controller gate;wait::Observation x;
        x.now=1000;x.epoch=5;x.seq=1;x.authorized=x.fresh=x.following=true;
        x.here=Ready(1,x.now);x.peer=x.here;x.peer.scene=nj::Scene::Hub;
        gate.Step(x,{});x.now+=wait::ArrivalMs;
        Check(gate.Step(x,{}).fail==nj::Failure::EncounterWait,"a partner that never departs ends the wait");
    }
    {
        // Both load for longer than the partner cap. The first to arrive still waits its full time.
        wait::Controller gate;wait::Observation x;
        x.now=1000;x.epoch=5;x.seq=1;x.authorized=x.fresh=x.following=true;
        x.here=Ready(1,x.now);x.peer=x.here;x.here.readyStart=x.peer.readyStart=1;
        x.here.scene=x.peer.scene=nj::Scene::Loading;
        const auto step=[&](std::uint64_t until,bool lives){
            for(;x.now<until;x.now+=500)Check(gate.Step(x,{}).fail==nj::Failure::None,"both are alive");
            Check((gate.Step(x,{}).fail==nj::Failure::None)==lives,"the wait starts with the own arrival");
        };
        step(1000+wait::PartnerLoadMs+10000,true);
        x.now+=500;x.here.scene=nj::Scene::Encounter;
        const auto arrived=x.now;
        step(arrived+wait::PartnerLoadMs-1000,true);x.now=arrived+wait::PartnerLoadMs;step(x.now,false);
    }
    // No end asks for the menu during a load: not the first time, and not again on the way back.
    using nj::Failure;using nj::Scene;
    {
        // The start was given to the game, but the hideout is still there.
        nj::Shared s;s.entryReturnSupported=true;
        s.flow.AcceptHost(true,true,10);s.flow.Observe(Scene::Hub,true,true);
        s.local.scene=Scene::Hub;s.entryInProgress=true;s.travelAt=5000;s.Fail(Failure::EntryPeerLeft);
        Check(!s.MayQuit(Scene::Hub,5000)&&!s.MayQuit(Scene::Hub,19999)&&!s.MayQuit(Scene::Loading,20000)&&
              s.MayQuit(Scene::Encounter,5001)&&s.MayQuit(Scene::Hub,20000),"the issued start loads first");
    }
    for(const auto why:{Failure::EncounterWait,Failure::EntryPeerLeft,Failure::EncounterClock,Failure::HoldoutWait,Failure::SetupCancelled})
    for(const bool arriving:{false,true}){
        const auto before=nj::setup::enabled;nj::setup::enabled=true;
        nj::Shared s;s.entryReturnSupported=true;
        if(why==Failure::SetupCancelled){
            // A guest that leaves while it waits in the hideout. The host has already joined.
            s.ready=s.menuHooks=true;
            Check(s.BeginHosting()&&s.flow.OpenSetup()&&s.flow.StartTogether(20),"host setup");
            s.preRun.link.started=s.preRun.link.promoted=true;
        }else s.flow.AcceptHost(true,true,10);
        s.flow.Observe(Scene::Hub,true,true);
        s.local.scene=arriving?Scene::Loading:Scene::Encounter;s.entryInProgress=arriving;
        s.Fail(why);
        nj::setup::enabled=before;
        Check(s.flow.EndedStage()==nj::Stage::Joined&&s.EntryReturnCurrent()&&!s.entryInProgress&&!s.MayQuit(Scene::Loading)&&!s.MayQuit(Scene::Menu)&&!s.MayQuit(Scene::Other)&&
              s.MayQuit(Scene::Encounter)&&s.MayQuit(Scene::Hub),"no quit into a load");
        wait::MenuReturn back;unsigned quits{};bool menu{};
        const auto frame=[&](std::uint64_t now,Scene scene){return back.Step(s.entryReturnAttempt,now,[&]{return menu;},[&]{++quits;},s.MayQuit(scene));};
        for(unsigned t=1000;t<90000;t+=16)frame(t,Scene::Loading);
        Check(!quits,"the load finishes first");
        frame(90000,arriving?Scene::Encounter:Scene::Hub);Check(quits==1,"quit in the first frame of a level");
        for(unsigned t=90016;t<120000;t+=16)frame(t,Scene::Loading);
        Check(quits==1,"nothing is asked on the way to the menu");
        menu=true;Check(frame(120000,Scene::Menu),"the menu is confirmed");
        s.flow.AcceptHost(true,true,130000);
        Check(s.MayQuit(Scene::Hub),"a new session starts clean");
    }
    {
        // The service still names the entry when it reports the failure itself.
        auto& s=nj::shared;s.entryReturnSupported=true;
        Check(s.flow.AcceptHost(true,true,10),"host accepted");s.flow.Observe(Scene::Hub,true,true);s.actorAllowed=true;
        ej::Session session(ej::Role::Host,11);ej::BoardState board;board.known=true;board.encounters=1;
        session.BeginStart(0,false,board,10);
        const auto seq=session.CurrentSeq();
        s.local=Ready(seq,1000);s.other=s.local;s.other.scene=Scene::Hub;
        s.sessionPresent=s.peerFresh=true;
        wait::Controller gate;std::uint64_t now=1000;
        for(;now<1000+wait::ArrivalMs;now+=100){
            s.otherAt=now;wait::Service(gate,now,3,session,true);
            Check(s.flow.State()==nj::Stage::Joined&&s.entryInProgress,"waiting");
        }
        s.otherAt=now;wait::Service(gate,now,3,session,true);
        Check(s.flow.Error()==Failure::EncounterWait&&s.EntryReturnCurrent()&&!s.entryInProgress&&
              s.MayQuit(Scene::Encounter)&&!s.MayQuit(Scene::Loading),"a failed wait asks only from the level");
        s.NewRun();s.local=s.other={};s.otherAt=0;s.entryReturnAttempt=0;
        s.entryReturnSupported=s.sessionPresent=s.peerFresh=s.resetPending=s.leavePending=s.failurePending=s.restoreTypePending=false;
        wait::clock.Set(0,now,wait::Mode::Idle);
    }
}
inline void MissingArrival(){
    // r312's second pairing sent body-ready on both PCs, with neither spawned bit set.
    for(bool localLoads:{false,true})for(bool bothLoad:{false,true}){
        wait::Controller gate;wait::Observation x;
        x.now=100;x.epoch=5;x.seq=1;x.authorized=x.fresh=x.following=true;
        x.here=Ready(1,x.now);x.peer=x.here;
        x.here.readyStart=x.peer.readyStart=1;
        if(bothLoad)x.here.spawned=x.peer.spawned=false;
        else (localLoads?x.peer:x.here).scene=nj::Scene::Loading;
        const auto expected=bothLoad?wait::Reason::LocalReplica:localLoads?wait::Reason::PeerLoad:wait::Reason::LocalLoad;
        Check(gate.Step(x,{}).fail==nj::Failure::None&&gate.State()==expected,"record the missing entry condition");
        if(!bothLoad){
            // A load may take any time here, and ten minutes at the partner's PC.
            const auto begun=x.now;
            for(;x.now<begun+wait::PartnerLoadMs;x.now+=5000)
                Check(gate.Step(x,{}).fail==nj::Failure::None&&gate.State()==expected&&gate.Entering(),"a slow load is not a failure");
            if(localLoads)x.now=begun+wait::PartnerLoadMs-1;
            else{
                x.now+=wait::PartnerLoadMs;
                Check(gate.Step(x,{}).fail==nj::Failure::None,"the own load never ends the session");
                continue;
            }
        }else x.now+=wait::ArrivalMs-1;
        Check(gate.Step(x,{}).fail==nj::Failure::None,"allow progress through the last millisecond");
        ++x.now;
        const auto expired=gate.Step(x,{});
        Check(expired.mode==wait::Mode::Idle&&expired.fail==nj::Failure::EncounterWait&&!gate.Entering()&&
              gate.Json(x.now).find(std::string("lastTimeoutCause\":\"")+wait::Name(expected))!=std::string::npos,
              "record the cause once and withdraw clock ownership");
        Check(gate.Step(x,{}).fail==nj::Failure::None,"terminal entry cannot rearm");
    }
    SlowLoads();
    nj::Shared host,guest;host.entryReturnSupported=guest.entryReturnSupported=true;
    Check(host.flow.AcceptHost(true,true,10),"host accepted");
    host.flow.Observe(nj::Scene::Hub,true,true);
    guest.flow.Join(true,true,10);auto ticket=guest.flow.Attempt();
    guest.flow.Available(ticket,true,true);guest.flow.CharacterConfirmed(20);guest.flow.Connected(ticket,30);
    guest.flow.Rules(ticket,true,true,40);guest.flow.StartRun();guest.flow.Observe(nj::Scene::Hub,true,true);
    host.Fail(nj::Failure::EncounterWait);guest.entryInProgress=true;
    guest.Apply(guest.flow.RemoteLeave(guest.entryInProgress));
    Check(host.leavePending&&!guest.leavePending&&guest.flow.Error()==nj::Failure::EntryPeerLeft,"signed Leave ends peer entry once");
    for(auto* seat:{&host,&guest}){
        wait::MenuReturn recovery;unsigned calls=0;bool menu=false;
        auto frame=[&](unsigned now){return recovery.Step(seat->EntryReturnCurrent()?seat->flow.Attempt():0,now,
            [&]{return menu;},[&]{if(++calls==2)menu=true;});};
        Check(!frame(100)&&!frame(200)&&calls==1&&!frame(3100)&&frame(6100)&&calls==2,
              "frame-only recovery retries unavailable stock menu and confirms arrival");
        seat->NewRun();Check(!frame(10000)&&calls==2,"new attempt cannot inherit menu return");
    }
    std::cout<<"PASS r315 missing arrival and absent replicas end both entry waits and return through the frame callback\n";
}
inline void Lease(){
    wait::ClockLease lease;GameClock game;
    const auto key=(std::uint64_t{17}<<32)|2u;
    lease.Script(game,10,2);Check(!game.reads,"solo leaves the game clock alone");
    lease.Set(key,100,wait::Mode::Hold);lease.Script(game,100,1);
    Check(!game.reads,"a script from a previous encounter cannot drive the multiplier");
    for(std::uint64_t now=100;now<=1100;now+=50){
        game.Frame(now);lease.Set(key,now,wait::Mode::Hold);lease.Script(game,now,2);
    }
    Check(game.holds==21&&lease.Sample(key,1100).key==key&&game.seconds>.009&&game.seconds<.011,
          "one wall-clock second advances the waiting game roughly ten milliseconds");
    Check(!lease.Held(1600),"a stalled worker cannot hold the retail clock beyond 500 ms");
    lease.Script(game,1600,2);Check(game.holds==21,"an expired native hold never gets renewed by the script");
    lease.Set(key,1610,wait::Mode::Trim);lease.Script(game,1610,2);Check(game.trims==1&&!lease.Held(1610),"post-release clock trim does not block enemies");
    lease.Set(0,1611,wait::Mode::Idle);lease.Script(game,1611,2);Check(game.trims==1,"leaving never writes an explicit normal-rate override");
    lease.Set(key+1,1612,wait::Mode::Hold);game.refuse=true;lease.Script(game,1612,3);
    Check(lease.Failed(key+1)&&lease.nativeFailures==1&&lease.Sample(key+1,1612).key==key+1,
          "multiplier refusal is recorded against the requesting encounter");
    const auto reads=game.reads;lease.Script(game,1613,3);
    Check(game.reads==reads&&lease.nativeFailures==1,"a faulted clock is not called again");
    const bool wasAllowed=nj::shared.actorAllowed.exchange(true);
    wait::ObserveScene(true,3,2000);
    Check(wait::WorldHeld(2000)&&!wait::WorldHeld(2500),"first script waits for a fresh worker decision even before its first poll");
    nj::shared.actorAllowed=false;
    Check(!wait::WorldHeld(2000),"leave or failure withdraws clock ownership within the same frame");
    wait::ObserveScene(false,3,2001);nj::shared.actorAllowed=wasAllowed;
}
}
inline void PartnerEntryWaitUnits(){
    entry_fixture::ClockDispatch();entry_fixture::Wire();entry_fixture::WaitingAndCleanup();entry_fixture::MissingArrival();entry_fixture::Lease();
}
