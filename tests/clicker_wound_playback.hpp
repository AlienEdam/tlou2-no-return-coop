#pragma once
#include "../src/clicker_reaction_wire.hpp"
#include "../src/clicker_wound_playback.hpp"

namespace r238_tests {
using namespace standalone;
using namespace clicker_reaction;
using Control=standalone::clicker_reaction::Control;
constexpr Id announce=1592391175978718424ULL,phantom=14760970599635746728ULL;
struct Game {
    Id entity{},clip{};mutable unsigned starts{},fades{};
    float phase{};mutable float startPhase{};
    std::optional<float> CurrentPhase(Id e,Id c)const{
        Check(e==entity&&c==clip,"wound playback probes the same clicker and direction");return phase;
    }
    float Seconds(Id,Id)const{return 5.f;}
    template<class Current> bool PlayLayer(Id e,Id c,std::nullptr_t,float p,float,Current current)const{
        if(!current())return false;
        Check(e==entity&&c==clip&&p>0&&p<1,"only the verified victim's timed animation starts");
        startPhase=p;++starts;return true;
    }
    void Fade(Id,Id,float)const{++fades;}
};
inline void RoleReads(){
    struct Handle{Id slot{};unsigned generation{};};
    struct RowHandle{Id slot{};unsigned generation{};Id live{};};
    struct NativeRow{Id address{};RowHandle process{};};
    Handle victim{90,28110};std::array<Handle,4> slots{victim};
    std::array<Id,3> tracks{234,0,0};std::array<NativeRow,4> rows{};
    rows[0]={10,{90,28110,50}};
    auto inspect=[&](bool target=false){return SoloControl(victim,50,slots,tracks,target,rows);};
    Check(inspect()==Control::Solo,"a single bound infected can carry the reaction");
    slots[1]={100,21};
    Check(inspect()==Control::Unreadable&&inspect(true)==Control::Solo,"a named target must be verified and physically absent");
    rows[1]={24,{100,21,60}};
    Check(inspect(true)==Control::PhysicalPair,"the selected player's enrollment protects the grab");
    rows[1]={24,{}};
    Check(inspect(true)==Control::Unreadable,"an unresolved registered row cannot authorize the write");
    rows[1]={};tracks[1]=99;
    Check(inspect(true)==Control::PhysicalPair,"a two-track opening remains protected before the player enrolls");
    tracks[1]=0;tracks[2]=102;
    Check(inspect(true)==Control::PhysicalPair,"a third authored performer protects the action before enrollment");
    tracks[2]=0;slots[2]={42,12};
    Check(inspect(true)==Control::PhysicalPair,"a third handle protects the action");
    slots[2]={};++rows[0].process.generation;
    Check(inspect(true)==Control::Unreadable,"a recycled owner cannot verify the victim");
}
inline void RecordedShot(bool hostOrigin,bool first){
    const Id id=first?17821509623394298461ULL:17821508523882670250ULL;
    const Id received=first?141323656:141340296;
    const unsigned generation=first?28110:28090;
    Key key{{13419418057160035623ULL,1533613224239485736ULL,1,1},
            {8646814886783720135ULL,static_cast<std::uint16_t>(first?1:0),id,id},first?1u:3u,hostOrigin};
    Witness physical{};
    physical.symbol=stunClips[0];physical.onset=first?240020890:240037500;
    physical.firstTick=first?240020906:240037515;physical.firstFrame=first?10623:11659;
    physical.generation=first?23731:23715;physical.firstPhase=first?.0061198f:.00346487f;
    physical.nativeStun=2;physical.fromLayer=first;
    if(!first){physical.index=2;physical.candidates=3;physical.zone=0;physical.hasImpact=true;physical.impactLocal={-.113306f,1.44044f,.329048f};}
    encounter_join::Digest secret{};secret[0]=238;
    auto testLedger=std::make_unique<Ledger>();
    auto send=[&](Id t){
        ++physical.copyNumber;
        Key decoded{};Witness witness{};const auto packet=Encode(secret,key,physical);
        Check(Decode(secret,packet,decoded,witness)&&decoded==key,"the filmed wound keys and shooter provenance survive the signed wire");
        testLedger->Peer(decoded,witness,t);
    };
    send(received);send(received+1);
    testLedger->Wound(key,!hostOrigin,90,generation,50,{},0,received-15);testLedger->Settled(key,true);
    Game game{id,stunClips[0]};ControlRead access{first?Control::Unreadable:Control::Free,first?announce:phantom};
    unsigned calls{};Playback observed{};
    auto draw=[&](Id t){
        testLedger->Present(key.scope,t,[&](const Row& r){
            ++calls;
            observed=PresentLayer(r,id,t,12.f,game,[]{return true;},[&]{return access;},
                [&]{return testLedger->CanStart(key,physical.symbol,generation);},[&]{return t;});
            return observed;
        });
    };
    draw(received);
    if(first){
        Check(observed.state==Presentation::Waiting&&observed.unreadableWaits==1&&!game.starts,"one unverified frame defers the first shot");
        access={Control::Solo,announce};draw(received+16);
        Check(observed.startedOnSolo&&observed.firstControl.kind==Control::Unreadable,"the same clicker resumes on its first verified solo frame");
    }
    Check(game.starts==1&&observed.state==Presentation::Witness&&game.startPhase>physical.firstPhase,"the surviving shot starts once at the advancing phase");
    send(received+19);game.phase=.08f;draw(received+32);
    Check(observed.firstTick==received+32&&observed.phase==.08f&&game.starts==1,"duplicate delivery preserves the native measured frame");
    if(first){
        physical.endTick=physical.firstTick+1200;send(received+1200);draw(received+1216);
        Check(observed.state==Presentation::Ended&&game.fades==1,"a signed recovery ends the same layer");
    }else{
        access={Control::PhysicalPair,3173401631547541929ULL};draw(141342140);
        Check(observed.state==Presentation::Yielded&&observed.exit==141342140&&!game.fades,"the recorded knife takeover keeps both physical roles");
    }
    const auto before=calls;draw(received+3000);
    Check(calls==before&&game.starts==1,"finished and interrupted wounds cannot restart");
}
inline void Boundaries(){
    Row r{};r.peerAt=200;r.peer.symbol=stunClips[1];r.peer.firstPhase=.02f;r.settledBullet=true;
    Game game{90,r.peer.symbol};
    auto step=[&](Id t,auto read,bool start=true){
        return PresentLayer(r,90,t,0.f,game,[]{return true;},read,[&]{return start;},[]{return 14u;});
    };
    const auto unknown=[]{return ControlRead{Control::Unreadable};};
    Check(step(324,unknown).state==Presentation::Waiting&&step(325,unknown).state==Presentation::Unavailable,"the original packet bounds a transient refusal");
    unsigned read{};
    auto latePair=[&]{return ControlRead{++read==1?Control::Solo:Control::PhysicalPair,announce};};
    Check(step(215,latePair).state==Presentation::Yielded&&read==2&&!game.starts,"a player joining during resolution blocks the actual commit");
    auto solo=[]{return ControlRead{Control::Solo,announce};};
    r.playback=step(215,unknown);
    Check(step(326,solo).state==Presentation::Unavailable&&!game.starts,"a clean reading after the retry deadline cannot start a stale flinch");
    r.playback={};r.settledBullet=false;
    Check(step(215,solo).state==Presentation::Yielded&&!game.starts,"a wound without a confirmed firearm receipt cannot replace a solo move");
    r.settledBullet=true;
    Check(step(215,solo,false).state==Presentation::Yielded&&!game.starts,"a newer wound or signed end at commit prevents the start");
    r.peer.endTick=202;
    Check(step(216,solo).state==Presentation::Ended&&!game.starts&&!game.fades,"an end arriving before presentation creates no animation");
    r.peer.endTick=0;r.superseded=true;
    Check(step(218,solo).lastControl.kind==Control::Superseded&&!game.starts,"the next wound supersedes a waiting sample");
    r.superseded=false;
    Check(step(218,[]{return ControlRead{Control::SignedStage};}).state==Presentation::Yielded,"the bystander pair keeps its presentation");
    r.peer.symbol=encounter_start::Sid("inf-hr-add-right");game.clip=r.peer.symbol;
    Check(step(219,solo).state==Presentation::Yielded&&!game.starts,"the solo exception requires a measured directional standing stun");
    r.peer.symbol=stunClips[1];game.clip=r.peer.symbol;game.phase=.12f;
    Check(step(220,solo).state==Presentation::Stock&&!game.starts,"an already playing native flinch is observed once");
}
inline void Run(){
    RoleReads();Boundaries();
    for(bool host:{false,true}){RecordedShot(host,true);RecordedShot(host,false);}
    std::cout<<"PASS r238 scoped clicker flinch on a verified solo performer, timed retry and paired knife takeover on both seats\n";
}
}
