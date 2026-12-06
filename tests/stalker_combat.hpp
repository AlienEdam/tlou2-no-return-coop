#pragma once
#include "stalker_swings.hpp"
#include "stalker_branches.hpp"
#include "physical_finisher_clock.hpp"
#include "infected_start_frame.hpp"
#include "paired_body_placement.hpp"

namespace r243_tests {
namespace ml=standalone::r97_melee;
namespace pd=standalone::player_dodge;
namespace ss=standalone::stalker_swings;
namespace frame=standalone::infected_melee_frame;
namespace body=standalone::paired_body;
namespace nativeFixture=infected_start_frame_tests;
using Id=std::uint64_t;

inline void Swing(std::istream& in,unsigned& previousConfirmed,unsigned& followups){
    Id episode{},host{},guest{},root{},strike{};std::uint16_t occurrence{};unsigned confirmed{};
    Id tell{},combo{};
    in>>episode>>host>>guest>>occurrence>>root>>strike>>confirmed>>tell>>combo;
    Check(in&&episode&&occurrence==1&&ss::FirstStrike(root)==strike,"recorded windup selects this native sweep");
    stalker_swing_tests::Observer o{host,guest,root,occurrence};
    auto next=o.Measure(strike);
    Check(!o.mirror.FirstStalkerReceipt(o.host.scope+1,o.actors,next)&&o.mirror.FirstStalkerReceipt(o.host.scope,o.actors,next)&&
          !o.mirror.FirstStalkerReceipt(o.host.scope,o.actors,next),"one reception sample for this stalker and signed opening");
    Check(o.starts==1&&o.mirror.signedStage.name==root,"exact opening arrived on the host");
    unsigned attempts{};
    auto call=[&]{++attempts;return standalone::victim_roots::Submission{};};
    auto foreign=o.local;foreign.name=nr_runner::Sid("switchblade-light-attack-1");++foreign.instance;
    Check(!o.mirror.StartIdleHostPhase(o.host.scope,next,o.actors,foreign,call)&&!attempts,
          "a newer local action keeps its stalker");
    auto wrong=next;++wrong.ordinal;
    Check(!o.mirror.StartIdleHostPhase(o.host.scope,wrong,o.actors,standalone::victim_roots::Action{},call)&&!attempts,
          "another spawn occurrence cannot consume this strike");
    auto stale=next;stale.ended=true;
    Check(!o.mirror.StartIdleHostPhase(o.host.scope,stale,o.actors,standalone::victim_roots::Action{},call)&&!attempts,
          "a closed attack cannot start a delayed sweep");
    o.local={};
    Check(o.Apply(next)&&o.mirror.action.name==strike&&o.mirror.originalSwingEnded&&o.starts==2&&
          !o.Apply(next)&&o.starts==2,"one native strike after the signed windup goes idle");
    if(tell){
        // The recorded peer pair negotiated the authored branches after the r108 catalogue.
        o.host.now+=2000;o.guest.now+=2000;
        stalker_branch_tests::Advertise(o.host,o.guest,true);stalker_branch_tests::Advertise(o.guest,o.host,true);
        Check(o.guest.wire.TracksStalkerBranches(o.guest.scope)&&ss::ComboSwing(tell)==combo,
              "owner's real follow-up is registered and both peers support it");
        auto invented=next;invented.phase={root,strike,2};invented.name=ss::RightAcross.tell;
        Check(!standalone::victim_roots::CanStartHostSwingFromIdle(invented),"another tell cannot use the recorded idle recovery");
        auto skip=next;skip.phase={root,tell,3};skip.name=combo;++skip.serial;
        Check(!o.mirror.StartIdleHostPhase(o.host.scope,skip,o.actors,standalone::victim_roots::Action{},call)&&!attempts,
              "the follow-up strike cannot skip the signed tell");
        o.Phase(tell,true);o.Phase(combo,true);++followups;
    }else Check(!combo,"no extra combo without a tell");
    previousConfirmed+=confirmed;
}

struct Draw {body::Pose reference;std::array<body::Pose,2> owner,observer;};
inline body::Pose Pose(std::istream& in){
    body::Pose p{};for(unsigned i=0;i<3;++i)in>>p.position[i];p.position[3]=1;
    for(auto& component:p.rotation)in>>component;
    Check(in&&standalone::r97_commands::ValidRoot(p),"signed stock pose with a valid quaternion");return p;
}
inline std::array<float,3> XYZ(const body::Pose& p){return {p.position[0],p.position[1],p.position[2]};}
inline float Radians(const body::Pose& p){
    const auto forward=standalone::player_math::Rotate(p.rotation,{0,0,1,0});
    return std::atan2(forward[0],forward[2]);
}
inline float Degrees(float radians){return std::abs(std::remainder(radians,2.f*std::numbers::pi_v<float>))*180.f/std::numbers::pi_v<float>;}

inline ml::Move Transfer(ml::Move stage){
    nr_enemy::Link guest{71,73,3,1,1000,true,false,true};auto host=guest;host.host=true;
    ml::Messages sender(ml::Stream::PlayerDodges),receiver(ml::Stream::PlayerDodges);
    using Exchange=finisher_clock_tests::Exchange;
    const auto ack=[&](auto bytes){return sender.Receive(bytes,guest,9,1000,Exchange::Verify);};
    const auto deliver=[&](auto bytes){return receiver.Receive(bytes,host,9,1000,Exchange::Verify);};
    receiver.Send<ml::PlayerCatalogue::IncludeBodyPlacement>(host,9,1000,Exchange::Sign,ack,true);
    sender.Send<ml::PlayerCatalogue::IncludeBodyPlacement>(guest,9,1000,Exchange::Sign,deliver,true);
    auto opening=r197_tests::Stage(false);opening.spawner=stage.spawner;opening.hostId=stage.hostId;opening.guestId=stage.guestId;
    opening.ordinal=stage.ordinal;opening.performers->player.move=opening.name=stage.phase.root;
    stage.episode=sender.Publish(9,1000,opening);
    Check(stage.episode!=0,"the opening identifies this physical encounter");
    sender.Send(guest,9,1000,Exchange::Sign,deliver);ml::Move got{};
    Check(receiver.Take(9,1000,got)&&got.name==opening.name,"delivered opening before the recorded finisher");
    receiver.Send(host,9,1001,Exchange::Sign,ack,true);
    Check(sender.Publish(9,1016,stage)==stage.episode,"publish the stock reference and the locally measured role pair");
    std::vector<std::uint8_t> packet;
    const auto save=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
    sender.Send(guest,9,1016,Exchange::Sign,save);
    auto corrupt=packet;Check(corrupt.size()>32,"finisher packet carries an authentication tag");corrupt.back()^=1;
    deliver(corrupt);Check(!receiver.Take(9,1016,got),"a changed execution packet cannot place either performer");
    deliver(packet);deliver(packet);
    Check(receiver.Take(9,1016,got)&&got.performers==stage.performers&&got.startFrame==stage.startFrame&&
          got.inputBasis==stage.inputBasis&&got.partnerRelative==stage.partnerRelative&&got.phase==stage.phase,
          "the exact original stock reference and both actors survive the signed path");
    ml::Move duplicate{};Check(!receiver.Take(9,1016,duplicate),"retries cannot restart the finisher");
    return got;
}
inline void Finisher(std::istream& in){
    using namespace nativeFixture;
    ml::Move stage{};Id pc{},ec{};unsigned pg{},eg{};
    in>>stage.hostId>>stage.guestId>>pc>>ec>>pg>>eg;
    stage.episode=177;stage.ordinal=1;stage.spawner=ss::Spawner;stage.name=nr_runner::Sid("switchblade-quick-left-ice-pick-sync");
    stage.phase={2879417780099698660ULL,7376963928221484420ULL,8};stage.witnessedPair=true;
    stage.performers=ml::NativePair{{stage.name,pc,pg,0},{stage.name,ec,eg,1}};
    Check(ml::StalkerIcePick(stage)&&ml::ValidPlayerAction(stage),"recorded native assignments identify the stalker execution");
    for(unsigned i=0;i<5;++i){
        auto other=stage;
        if(i==0)other.spawner=standalone::runner_swing::Spawner;
        if(i==1)std::swap(other.performers->player.clip,other.performers->infected.clip);
        if(i==2)other.performers->infected.generation=0;
        if(i==3)other.name=nr_runner::Sid("switchblade-chest-finisher");
        if(i==4)other.npcAttacks=true;
        Check(!ml::StalkerIcePick(other),"only the measured move, roles and infected class qualify");
    }
    std::array<Draw,2> draws{};
    for(auto& d:draws){
        d.reference=Pose(in);for(auto& a:d.owner)a=Pose(in);for(auto& a:d.observer)a=Pose(in);
    }
    const auto& entry=draws[0];const auto& next=draws[1];
    finisher_clock_tests::Fight fight{false,243};auto& f=fight.f;auto& pair=fight.pair;
    f.SetAction(stage.name,{1337,8,9});const auto action=f.proof.action;
    Put(action.instance+0x1108,pair.attacker.handle);Put(action.instance+0x1118,pair.defender.handle);
    fight.SetCurrent(action.instance);
    for(unsigned i=0;i<2;++i)Locator((i?pair.defenderBody:pair.attackerBody)+0x100,XYZ(next.owner[i]),Radians(next.owner[i]));
    Put(action.instance+0x270,XYZ(next.reference));Put(action.instance+0x280,next.reference.rotation);
    stage.startFrame=pd::InfectedStartFrame(pair,action,stage);
    Check(stage.startFrame&&stage.startFrame->position==XYZ(next.reference)&&Degrees(stage.startFrame->yaw-Radians(next.reference))<.01f&&
          pd::TrackPhysicalFinisher(pair,action,stage),"the physical actor's live definition supplies the constructor frame and clock");
    auto wrong=stage;wrong.performers.reset();
    Check(!pd::TrackPhysicalFinisher(pair,action,wrong),"unwitnessed actor cannot hold the finishing clock");
    auto recycled=action;++recycled.generation;
    Check(!pd::InfectedStartFrame(pair,recycled,stage),"recycled native action cannot publish a predecessor's reference");
    fight.SetCurrent(0);
    Check(!pd::InfectedStartFrame(pair,action,stage),"the signed actors no longer own this allocation");
    fight.SetCurrent(action.instance);
    auto view=fight.row;view.alive=false;view.killed=true;view.key.spawner=stage.spawner;view.key.occurrence=stage.ordinal;
    auto recordedPair=pair;recordedPair.enemy=view.key;auto local=stage;local.guestId=view.key.id;local.hostId=view.peerId;
    Check(pd::FinisherDeath(local,recordedPair,view,false),"the exact enemy's death keeps the witnessed physical action");
    ++local.guestId;Check(!pd::FinisherDeath(local,recordedPair,view,false),"a different enemy's death cannot hold this finisher");
    pd::FinisherClock clock{true};using State=pd::FinisherController;
    Check(!clock.ReleaseAt(State::Playing,1000,1031)&&!clock.ReleaseAt(State::LeftAction,1000,1050)&&
          clock.ReleaseAt(State::LeftAction,1000,1151)==1050,"early death cannot issue END while the local player is still in the execution");

    body::Pose relative{};Check(standalone::pair_alignment::Relative(next.owner[1],next.owner[0],relative),"owner's relative placement");
    stage.inputBasis=next.owner[1];stage.partnerRelative=body::Anchor{relative,8,14259,26237};
    auto got=Transfer(stage);
    auto historic=*stage.startFrame;Check(body::RebaseInput(*stage.inputBasis,next.observer[1],historic),"old observer-basis control");
    const auto oldError=Degrees(historic.yaw-stage.startFrame->yaw);
    Check(oldError>170.f&&oldError<171.f,"the r242 host basis rotates the constructor by the measured wrong heading");
    pd::RebasePlacementInputs(got,next.observer[1]);
    Check(got.startFrame==stage.startFrame,"a verified ice-pick keeps its owner's native world reference");
    ActorBuffer partner,infected,physical,temporary;
    const auto a=Address(partner.data),b=Address(infected.data),self=Address(physical.data),copy=Address(temporary.data);
    Locator(a+0x100,XYZ(next.observer[0]),Radians(next.observer[0]));Locator(b+0x100,XYZ(next.observer[1]),Radians(next.observer[1]));
    Locator(copy,XYZ(next.observer[0]),Radians(next.observer[0]));const auto original=temporary.data;
    float maxYaw{},maxDistance{};bool used{};unsigned starts{};
    const auto stock=[&]{
        ++starts;body::Pose reference{};reference.position[3]=1;std::array<float,3> centre{};
        Check(mem::Read(copy+0x30,centre)&&mem::Read(copy+0x40,reference.rotation),"read intact constructor input");
        for(unsigned j=0;j<3;++j)reference.position[j]=centre[j];
        for(unsigned i=0;i<2;++i){
            body::Pose offset{},drawn{};
            Check(standalone::pair_alignment::Relative(entry.reference,entry.owner[i],offset)&&
                  standalone::pair_alignment::Compose(reference,offset,drawn),"use the preceding independent native role sample");
            maxYaw=(std::max)(maxYaw,Degrees(Radians(drawn)-Radians(next.owner[i])));
            const auto& p=drawn.position;const auto& t=next.owner[i].position;
            maxDistance=(std::max)(maxDistance,std::hypot(p[0]-t[0],p[1]-t[1],p[2]-t[2]));
        }
    };
    Check(frame::StartCopy(copy,a,b,self,got.startFrame,used,[]{return true;},stock)&&used&&starts==1&&temporary.data==original,
          "the native constructor receives the signed frame once and the observer's temporary locator is restored");
    Check(maxYaw<1.f&&maxDistance<.05f,"previous role sample predicts the next independently captured draw");
    std::cout<<"r243 ice-pick originalDegrees="<<oldError<<" replayDegrees="<<maxYaw<<" maxMetres="<<maxDistance<<"\n";
}
inline void Run(){
    wchar_t path[MAX_PATH]{};if(!GetEnvironmentVariableW(L"NR_R243_STALKER",path,MAX_PATH))return;
    std::ifstream in{std::filesystem::path(path)};char tag{};unsigned swings{},oldConfirmed{},followups{},finishes{};
    while(in>>tag){
        if(tag=='S'){Swing(in,oldConfirmed,followups);++swings;}
        else{Check(tag=='F'&&swings==9&&!finishes,"the single recorded execution follows all nine attacks");Finisher(in);++finishes;}
    }
    Check(in.eof()&&swings==9&&oldConfirmed==2&&followups==3&&finishes==1,"all r242 encounter inputs were replayed");
    std::puts("PASS r243 three signed stalker follow-ups after their recorded first swings");
    std::puts("PASS r243 nine stalker sweeps and the owner's native ice-pick execution reference");
}
}
