#pragma once
#include "src/r24_appearance_scope.hpp"
#include "method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/appearance_core.hpp"
#include <memory>

namespace r24_enemy_appearance_tests {
namespace appearance=nr_appearance;

inline appearance::Appearance RunnerLook(std::uint64_t look){
    appearance::Appearance a{};
    a.archetype=appearance::RunnerArchetype;
    a.actorId=0x74d7b167d7ce676fULL;
    a.look={look,0,77,8,9,101,102};
    a.geometry={111,222,333,181,69,2,1,{}};
    a.geometry.layout[0]={0,181,69};
    a.geometry.layout[1]={181,172,124};
    return a;
}

inline bool Deliver(appearance::Matches& from,appearance::Matches& to,appearance::Kind kind,appearance::Clock now){
    appearance::Message sent{},decoded{};
    return from.Next(now,sent)&&sent.kind==kind&&appearance::Decode(appearance::Encode(sent),decoded)&&to.Receive(decoded,now+1);
}

inline void Run(){
    using standalone::r97_look::Admission;
    using standalone::r97_look::AppearanceScope;
    const Admission pending{10,11,22,4,0,true,false};
    auto first=pending;first.encounter=1;
    AppearanceScope scope;
    Check(!scope.Enter(first)&&scope.Publish(pending)&&scope.Enter(first),"r24 only a signed worker-admitted run may establish its first local encounter");
    Check(!scope.Publish(pending)&&scope.Current().encounter==1,"r24 a delayed pre-encounter worker sample preserves the first natural spawn");
    auto confirmed=first;++confirmed.version;
    Check(scope.Publish(confirmed)&&scope.Enter(first)&&scope.Enter(confirmed),"r24 worker confirmation retains the in-flight first spawn across the zero-to-one transition");
    auto invalid=confirmed;invalid.version=0;
    Check(!scope.Enter(invalid),"r24 an unstamped native spawn cannot borrow the encounter");
    auto foreign=confirmed;++foreign.guestBoot;
    Check(!scope.Publish(foreign)&&!scope.Enter(foreign),"r24 equal worker epoch cannot admit another participant");
    auto another=confirmed;++another.encounter;
    Check(!scope.Enter(another),"r24 delayed native callbacks cannot change a known encounter");
    auto ended=confirmed;++ended.version;ended.active=false;
    Check(scope.Publish(ended)&&!scope.Enter(first)&&!scope.Enter(confirmed)&&!scope.Publish(pending),"r24 a retired lobby cannot be reopened by either delayed worker or native spawn");
    auto restart=first;restart.version=ended.version+1;++restart.guestBoot;
    Check(scope.Publish(restart)&&scope.Enter(restart)&&!scope.Enter(first),"r24 a restarted peer may reuse the same run and spawner without inheriting its old callback");

    const appearance::Context context{11,22,4,1,{5,6,7,12345,0}};
    const appearance::Key key{context,0x74b9395b6091f8aaULL,0};
    const auto source=RunnerLook(0x8f59b11251c2bc5aULL);
    auto replica=source;replica.look.base=replica.look.look;
    auto host=std::make_unique<appearance::Matches>(),guest=std::make_unique<appearance::Matches>();
    host->SetContext(context,true);guest->SetContext(context,false);
    constexpr appearance::Clock start=1000,oldDeadline=start+appearance::SpawnWaitMs,lateHost=oldDeadline+1360;
    Check(guest->WaitBeforeSpawn(key,start,true)&&guest->WaitBeforeSpawn(key,oldDeadline,true)&&guest->WaitBeforeSpawn(key,lateHost,true),"r24 the Gas Station runner is still pending when the host actually spawns 1.36 seconds after the old deadline");
    Check(host->Capture(key,source,lateHost)&&Deliver(*host,*guest,appearance::Kind::Offer,lateHost+1),"r24 the later genuine host runner supplies its complete look and measured rig over the existing wire");
    Check(!guest->WaitBeforeSpawn(key,lateHost+3,true)&&guest->counts.gateExtensions==1&&guest->counts.gateTimeouts==0,"r24 the exact offer releases the extended gate immediately");
    const auto ticket=guest->Begin(key,lateHost+3);
    Check(bool(ticket)&&guest->Finish(ticket,replica,appearance::Outcome::Applied,lateHost+4)&&Deliver(*guest,*host,appearance::Kind::Result,lateHost+5)&&Deliver(*host,*guest,appearance::Kind::Ack,lateHost+7),"r24 both endpoints verify and acknowledge the real spawned appearance");
    bool hostSide{};
    Check(guest->counts.applied==1&&host->counts.applied==1&&guest->LastResolved(hostSide)->actual==replica&&!hostSide,"r24 matching is counted after the full receiver rig is measured");

    auto attempt=key;++attempt.occurrence;
    const auto deadline=start+appearance::ConfirmedSpawnWaitMs;
    Check(guest->WaitBeforeSpawn(attempt,start,true)&&guest->WaitBeforeSpawn(attempt,deadline-1,false)&&!guest->WaitBeforeSpawn(attempt,deadline,false)&&!guest->WaitBeforeSpawn(attempt,deadline+1,true),"r24 roster jitter preserves a confirmed wait while a connected peer that never spawns cannot block the local wave indefinitely");
    Check(!guest->Begin(attempt,deadline+1),"r24 hard timeout releases an ordinary native runner without a borrowed recipe");
    const auto local=RunnerLook(91);
    guest->CommitPassThrough(attempt,guest->Epoch(),deadline+2,&local);
    Check(host->Capture(attempt,source,deadline+3)&&Deliver(*host,*guest,appearance::Kind::Offer,deadline+3),"r24 the late exact recipe is retained for comparison");
    Check(!guest->Begin(attempt,deadline+6)&&guest->counts.lateOffers==1&&guest->counts.applied==1&&Deliver(*guest,*host,appearance::Kind::Result,deadline+7),"r24 the late recipe cannot convert an already-created actor into a match");
    const auto* row=guest->LastResolved(hostSide);
    Check(row&&row->key==attempt&&row->gateTimedOut&&row->gateExtended&&row->gateFinished-row->waitingSince==appearance::ConfirmedSpawnWaitMs&&row->source==source&&row->actual==local&&row->outcome==appearance::Outcome::ArrivedEarly,"r24 the terminal result retains its independently measured guest look and host offer");
    guest->SetContext({},false);
    row=guest->LastResolved(hostSide);
    Check(!guest->Size()&&row&&row->key==attempt&&!hostSide&&row->actual==local,"r24 teardown retains the last completed diagnostic without keeping it eligible for replay");
    auto replacement=context;++replacement.joinBoot;
    guest->SetContext(replacement,false);
    appearance::Message stale;stale.key=attempt;stale.appearance=source;stale.serial=900;
    Check(!guest->Receive(stale,deadline+9)&&!guest->Finish(ticket,replica,appearance::Outcome::Applied,deadline+10),"r24 old roster offers and in-flight tickets cannot survive rekey");
    host->SetContext(replacement,true);
    attempt.context=replacement;
    const auto resumed=deadline+11,nextSpawn=resumed+appearance::SpawnWaitMs+1;
    Check(guest->WaitBeforeSpawn(attempt,resumed,false)&&!guest->WaitBeforeSpawn(attempt,nextSpawn-1,false),"r24 unannounced ordinary spawns retain their existing 15-second bound");
    ++attempt.occurrence;
    Check(guest->WaitBeforeSpawn(attempt,nextSpawn,true)&&host->CaptureSkip(attempt,nextSpawn+4)&&Deliver(*host,*guest,appearance::Kind::Skip,nextSpawn+5)&&!guest->WaitBeforeSpawn(attempt,nextSpawn+7,true),"r24 a genuine host skip releases an expected but unsupported occurrence immediately");
    ++attempt.occurrence;
    Check(host->Capture(attempt,source,nextSpawn+10)&&Deliver(*host,*guest,appearance::Kind::Offer,nextSpawn+11),"r24 exact runner offered before the mismatch check");
    const auto mismatched=guest->Begin(attempt,nextSpawn+13);
    auto differentRig=replica;++differentRig.geometry.topology;
    Check(mismatched&&!guest->Finish(mismatched,differentRig,appearance::Outcome::Applied,nextSpawn+14)&&guest->LastResolved(hostSide)->outcome==appearance::Outcome::RigMismatch&&guest->counts.applied==1,"r24 matching appearance name and actor ID cannot admit a different measured rig");
    host->SetContext({},true);host->SetContext(replacement,true);
    appearance::Message crossing{};
    Check(host->Capture(attempt,source,nextSpawn+201)&&host->Next(nextSpawn+200,crossing)&&crossing.age==0&&appearance::Valid(crossing),"r24 a worker clock sampled one millisecond before native capture cannot wrap and invalidate the first offer");
}
}
