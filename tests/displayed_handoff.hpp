#pragma once
#include "paired_release.hpp"

namespace r216_tests {
namespace ot=standalone::ordinary_transition;
namespace ev=standalone::bystander::evidence;
using namespace standalone::bystander;
inline void Writers(bool host){
    // The endpoints are the archived #6736 frames. The intervening calls are controlled inputs.
    const ot::XYZ a{419.150269f,1.76648188f,237.692474f},b{414.899719f,1.95077848f,233.941727f};
    auto log=std::make_unique<ot::Journal>();
    standalone::r97_commands::Actor actor{};actor.key={13,8410816843716098218ULL,5};
    actor.id=8419387590394666736ULL;actor.peerId=33;actor.actor=9000;actor.look=7;
    actor.nativeHandle=74335810144ULL;actor.generation=98148;actor.room={1,2,3,4,5};actor.ordinaryTwin=true;
    log->Publish(std::span(&actor,1),13,{},nullptr,host);
    log->Post(13,actor.actor,actor.id,actor.generation,28105,a,a);
    log->Writer(actor,28105,{"navigation step",10,actor.actor,0,100,28105,a,a,a,a});
    auto changed=actor;++changed.generation;
    log->Writer(changed,28105,{"reused identity",11,actor.actor,0,101,28106,a,b,a,b});
    auto moved=actor;moved.actor+=0x880;
    log->Publish(std::span(&moved,1),13,{},nullptr,host);
    log->Writer(moved,28105,{"world pose",12,moved.actor,0,102,28106,a,b,a,b});
    log->PosePass(13,moved.actor,moved.id,moved.generation,28106,0,b);
    log->Writer(moved,28105,{"after next job",13,moved.actor,0,103,28106,b,b,b,b});
    log->Post(13,moved.actor,moved.id,moved.generation,28106,b,b);
    const auto text=log->Json();
    Check(std::abs(ot::Distance(a,b)-5.67179346f)<.0001f&&text.find("\"rigWriter\":\"world pose\"")!=text.npos&&
        text.find("\"first\":{\"writer\":\"navigation step\"")!=text.npos&&text.find("\"last\":{\"writer\":\"world pose\"")!=text.npos&&
        text.find("\"afterFrame\":28105,\"count\":3")!=text.npos&&text.find("reused identity")==text.npos&&text.find("after next job")==text.npos,
        "two actual draws bracket verified observations and reject stale identity or late writes");
    namespace loc=standalone::ordinary_locator;
    const Pose former{{a[0],a[1],a[2],1},{0,0,0,1}},target{{b[0],b[1],b[2],1},{0,0,0,1}};
    loc::Entrance entrance;entrance.Stock(1000);auto shown=former;
    for(unsigned t=1010;t<=1130;t+=10){
        auto next=entrance.Draw(former,target,t);
        Check(ot::Distance(ot::Position(shown.position),ot::Position(next.position))<1.f,"reference buffer at 100 Hz");
        shown=next;
    }
    Check(shown==target,"buffer reaches the destination");
}
inline void Release(){
    const ev::Bodies bodies{{{101,301,501,2},{102,302,502,3}}};
    ev::Journal log;auto f=r207_tests::Example();f.released=true;
    PlacedPhases placed{};Pose copy{},victim{};copy.position[0]=387.797058f;victim.position[0]=389.60788f;
    placed.Observe(0,490,71,.71f,copy);placed.Observe(1,491,72,.86f,victim);
    placed.Observe(1,499,72,-1.f,victim);
    Check(placed.phase[1]==.86f&&placed.phaseTick[1]==491&&placed.tick[1]==499,"missing final layer retains last verified placement");
    log.Writer(9,500,f,false,bodies,"final P2 runner stream","signed release",-1,false,MissingLayers,placed);
    const auto draw=[&](unsigned i,Id frame,Id tick){
        const auto p=i?victim:copy;
        log.After(9,tick,frame,i,bodies[i].actor,[&](const auto&,standalone::tw_trace::Pose& out){
            out.position={p.position[0],p.position[1],p.position[2]};out.rotation=p.rotation;return true;
        });
    };
    draw(0,40,502);draw(1,40,503);draw(0,41,514);draw(1,41,515);
    auto recycled=bodies[1];++recycled.generation;
    log.Ordinary(9,1,recycled,41,victim,"recycled");
    auto skipped=f;++skipped.sequence;skipped.released=false;
    log.Writer(9,521,skipped,false,bodies,"no new runner write","awaiting fresh runner sample",-1);
    Check(log.Json().find("\"state\":\"another signed writer\"")==std::string::npos,"a refused packet cannot supersede a draw");
    log.Ordinary(9,0,bodies[0],42,copy,"ordinary player locator");draw(0,42,532);
    ++f.sequence;++f.move.stage;f.released=false;log.Writer(9,533,f,false,bodies,"P2-stream","successor",-1);
    const auto json=log.Json();
    Check(json.find("\"state\":\"verified ordinary draw\",\"writer\":\"ordinary player locator\"")!=json.npos&&
        json.find("\"state\":\"another signed writer\"")!=json.npos&&json.find("\"writer\":\"recycled\"")==json.npos,
        "a second post pass alone proves no ordinary write and a signed successor cancels only the outstanding role");
    ev::Journal reused;auto priorExit=r207_tests::Example();priorExit.released=true;
    reused.Writer(9,700,priorExit,false,bodies,"final P2 runner stream","signed release",-1);
    auto newBodies=bodies;++newBodies[1].generation;
    ++priorExit.sequence;priorExit.released=false;
    reused.Writer(9,701,priorExit,false,newBodies,"P2-stream","new life",-1);
    const auto reassigned=reused.Json();
    Check(reassigned.find("\"state\":\"body identity changed\"")!=reassigned.npos&&
        reassigned.find("\"state\":\"another signed writer\"")==reassigned.npos,
        "a signed infected writer cannot claim the copy or a recycled address");

    std::array<ActorRow,2> order{{{100,10,400,17},{200,20,500,23}}};
    std::array<::native_join::native::Handle,4> partial{};partial[0]={400,17,0};
    Check(CompatibleSlots(partial,order),"registered proof can precede the second mirrored slot");
    partial[1]={500,24,0};Check(!CompatibleSlots(partial,order),"conflicting mirrored generation refused");
    placed.Observe(1,510,73,-1.f,victim);Check(placed.phase[1]<0,"no clock inherited by another clip");

    Lease prior{};prior.scope=9;prior.stage=f.move;prior.writer=Writer::Authored;
    prior.infected=200;prior.enemyId=20;prior.infectedHandle={500,23,0};
    const auto acquired=[&](const Lease* l){return ReleasedAuthoredRunner(l,9,f.move.target,20,{500,23,0},200);};
    Check(!acquired(nullptr)&&acquired(&prior),"a refused opening takes P2 directly, a released acquired puppet may glide");
    prior.writer=Writer::OwnerStream;Check(!acquired(&prior),"a stream cannot invent an authored local origin");
    prior.writer=Writer::Authored;++prior.infectedHandle.generation;Check(!acquired(&prior),"recycled body cannot transfer an entrance");

    Handbacks returns;Pose from{},target{},shown{};from.position[0]=3.4285f;
    auto saveScope=scopeLive;auto saveLife=returnBodyAlive;auto conflict=localConflict.exchange(0);
    scopeLive=[](Id scope){return scope==9;};returnBodyAlive=[](const ReturnLocator&){return true;};
    ReturnLocator slot{9,f.move.action,f.move.stage,20,200,{500,23,0},Destination::RunnerAI};
    slot.glide.from=from;slot.wire=80;slot.provenance=f.move;
    returns.RouteToStream(9,f.move,81,20,slot.handle,200);
    Check(!returns.Draw(Destination::RunnerStream,200,1000,target,shown),"first refusal has no fabricated glide");
    returns.Arm(slot,1001);returns.RouteToStream(9,f.move,81,20,slot.handle,200);
    Check(returns.Draw(Destination::RunnerStream,200,1002,target,shown)&&shown==from,"an unconsumed living return keeps its actual display");
    returns.RouteToStream(9,f.move,82,20,slot.handle,200);
    Check(!returns.Armed(),"a later signed opening does not recycle a sampled prior glide");
    returns.Arm(slot,1003);auto recycledHandle=slot.handle;++recycledHandle.generation;
    returns.RouteToStream(9,f.move,82,20,recycledHandle,200);
    Check(!returns.Armed(),"the signed stream refuses an old allocation");
    scopeLive=saveScope;returnBodyAlive=saveLife;localConflict=conflict;
}
inline void Run(){
    Writers(false);Writers(true);std::cout<<"PASS r216 ordinary game-frame locator and bracketed inter-job writers on both peers\n";
    Release();std::cout<<"PASS r216 displayed signed victim, independent exit layers and confirmed ordinary hand-backs\n";
}
}
