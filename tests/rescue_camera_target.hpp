#pragma once
#include "../src/rescue_camera_target.hpp"
#include "../src/victim_roots_native.hpp"

namespace rescue_camera_tests {
namespace g=standalone::grapple_rescue;
namespace b=standalone::bystander;
namespace f=r21_enemy_evaluation_fixture;
using g::Id;
inline void Scene(f::State& scene){
    constexpr Id scope=17,now=10000;
    g::Cast c;c.body={scene.host.address,scene.partner.address,scene.npc.address};
    for(unsigned i=0;i<3;++i)c.actor[i]=standalone::guest_combat::Identify(c.body[i]);
    Check(c.Bound(false),"guest cast bound");
    const g::Grab grab{{18,35,c.actor[2].id,2},6,g::Variant::Open,true};
    const g::Attempt id{grab,26};
    g::HelperChoice choice;
    Check(choice.Reserve(grab,id.press,now,true),"reserve guest rescue");
    const auto& move=grab.Stock();
    g::RescueDraws draws{};
    for(unsigned i=0;i<3;++i)draws[i]={move.clips[i],.2f,{}};
    nr_enemy::Link host{11,22,3,4,now,true,true,true},guest=host;guest.host=false;
    nr_enemy::Signer signer{ej::Digest{}};
    g::Channel sender,receiver;
    const auto send=[&](g::Step step,Id tick){
        sender.Publish(scope,tick,id,step,step==g::Step::Phase?draws:g::RescueDraws{});
        std::vector<std::uint8_t> packet;
        sender.SendFrames(host,scope,tick,[&](g::Bytes raw){return signer.Mac(raw);},
            [&](g::Bytes bytes){packet.assign(bytes.begin(),bytes.end());});
        Check(!packet.empty()&&receiver.Receive(packet,guest,scope,tick,[&](g::Bytes raw,g::Bytes tag){
            const auto mac=signer.Mac(raw);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
        }),"authenticated camera fixture");
        return receiver.Reply(scope,id);
    };
    auto m=send(g::Step::Phase,now);
    Check(choice.Reply(id,m.step),"host phase accepts press");
    g::Presentation p{id,c,move.clips,move.clips,now,m.sequence};p.lease=true;
    const auto alias=g::mem::Seat(1);
    f::Store(g::mem::game+0x41227c0,c.actor[1].handle);
    const auto liveBefore=b::scopeLive;
    const auto aliveBefore=b::returnBodyAlive;
    const auto oldConflict=b::localConflict.exchange(0);
    const auto oldLease=b::drawing.load();
    b::scopeLive=+[](Id room){return room==17;};
    b::returnBodyAlive=+[](const b::ReturnLocator& row){return g::mem::Resolve(row.handle)==row.body;};
    b::Lease l{};l.scope=scope;l.action=g::LeaseAction(id);l.stage.action=l.action;l.stage.target=grab.target;
    l.copy=c.body[1];l.infected=c.body[2];l.playerHandle=c.actor[1].handle;l.infectedHandle=c.actor[2].handle;
    l.copyId=c.actor[1].id;l.enemyId=c.actor[2].id;l.writer=b::Writer::Authored;
    const auto publish=[&]{l.wire=p.lastPacket=m.sequence;p.seen=m.received;b::PublishLease(l);};
    publish();
    bool connected=true,standing=true,context=true,dispatch=true;
    std::optional<g::Action> controller=g::Action{};
    std::optional<float> phase=.2f;
    Id target{},calls{},tickMs=now;
    const auto frame=[&](bool isHost=false){
        const auto count=calls;
        const auto* result=g::camera::Frame(p,m,isHost,tickMs,
            [&](Id who,Id clip){
                Check((who==c.actor[0].id&&clip==move.clips[0])||(who==c.actor[2].id&&clip==move.clips[2]),
                      "read exact playing tracks");
                return phase;
            },[&]{return connected&&standing&&context&&g::camera::FreeHelper(controller)&&
                g::camera::Placed(scope,p,m)&&receiver.StillPhase(scope,m);},
            [&](Id who){++calls;target=who;return dispatch;});
        Check(calls-count<=1,"at most one camera request per sample");
        g::cameraSamples.Observe(tickMs,{scope,grab.token,id.press,m.sequence,c.actor[2].id,m.draws[0].clip,
            c.actor[0].handle.generation,c.actor[2].handle.generation,result},tickMs);
        return calls!=count;
    };
    Check(frame()&&target==c.actor[2].id&&frame()&&calls==2,"renew the stock target on consecutive frames");
    Check(!frame(true),"host never takes guest camera");
    context=false;Check(!frame(),"partner context");context=true;
    std::swap(p.cast.actor[0],p.cast.actor[1]);Check(!frame(),"seat switch");p.cast=c;
    m.id.grab.victimHost=false;Check(!frame(),"reverse save");m.id=id;
    m.draws[0].clip=move.intro;Check(!frame(),"intro alone");m.draws=draws;
    m.draws[2]={};Check(!frame(),"missing infected");m.draws=draws;
    auto wrong=c;wrong.actor[2].handle.generation=0;p.cast=wrong;Check(!frame(),"missing target identity");p.cast=c;
    std::ostringstream trace;g::WriteCameraSamples(trace);
    Check(trace.str().find("target submitted")!=std::string::npos&&trace.str().find("targetGeneration")!=std::string::npos,
        "submission trace includes the signed target identity");
    std::puts("PASS r602 signed guest target, seats, exact tracks and submission evidence");
    connected=false;Check(!frame()&&!frame(),"disconnect before and after service");
    connected=true;Check(!receiver.StillPhase(scope+1,m),"room change rejects old sample");
    standing=false;Check(!frame(),"same body down or terminal");standing=true;
    controller.reset();Check(!frame(),"unreadable controller and missing birth identity");
    controller=g::Action{};Check(frame(),"empty controller with the original playing layers");
    controller=g::Action{1,move.sync,{},0};Check(!frame(),"partial action cannot own camera");
    controller=g::Action{1,move.entry,{},53};Check(!frame(),"generation recovery cannot authorize a stop");
    controller=g::Action{1,67,{},54};Check(!frame(),"direct slot reuse is an unrelated action");
    controller=g::Action{2,67,{},54};Check(!frame(),"moved action with unreadable back pointer");
    controller=g::Action{};Check(frame(),"no action filter remains after replacement");
    std::puts("PASS r602 B1 S1 S2 S5 disconnect, down, failed identity, recovery, unreadable and reused actions");
    dispatch=false;tickMs=10016;
    Check(frame()&&p.seen==10000&&p.lastPacket==m.sequence&&choice.state==g::Step::Started&&p.lease,
        "dispatch after clock advance cannot change the packet clock or press");
    dispatch=true;phase.reset();Check(!frame()&&p.ours==move.clips,"missing phase leaves ordinary layers intact");
    phase=1.f;Check(!frame(),"early local exit with empty controller");
    phase=.3f;tickMs=now-1;Check(!frame(),"reversed sample tickMs");
    tickMs=now+g::OfferLife+1;Check(!frame(),"silent phase expires without changing rescue");
    tickMs=now+32;m=send(g::Step::Phase,tickMs);
    Check(!frame(),"unapplied phase cannot borrow old placement");publish();
    Check(frame()&&p.seen==tickMs&&p.ours==move.clips&&choice.state==g::Step::Started,
          "fresh phase after transient loss resumes without restarting the press");
    std::puts("PASS r602 B3 S4 failed dispatch at 10016, phase loss, same press recovery and unchanged packet time");
    Check(b::Enemy(c.body[2])&&b::Copy(c.body[1])&&!b::localConflict.load(),"both placements after second phase");
    const auto original=c.body[2];const auto handle=c.actor[2].handle;
    std::array<Id,0x100/8> storage{};
    const auto moved=reinterpret_cast<Id>(storage.data());
    f::Store(moved+0x80,handle.slot);f::Store(moved+0x94,handle.generation);f::Store(moved+0xc0,c.actor[2].id);
    f::Store(handle.slot+8,moved);
    Check(!frame(),"moved target cannot reuse stale binding");
    const auto release=send(g::Step::Released,now+48);
    f::Store(handle.slot+8,original);
    Check(!frame()&&choice.Reply(release.id,release.step)&&choice.state==g::Step::Released,
        "release as next packet beats previously sampled phase even after recovery");
    m=release;Check(!frame(),"signed release requests no view");
    std::puts("PASS r602 B2 movement before signed release and late phase after handoff");
    b::Unpublish();
    for(unsigned i:{1u,2u}){
        const auto destination=i==1?b::Destination::PlayerStream:b::Destination::RunnerAI;
        b::ReturnLocator row{scope,l.action,1,c.actor[i].id,c.body[i],c.actor[i].handle,destination};
        row.glide.from.position[0]=.35f;b::handbacks.Arm(row,10060);
        g::Pose displayed{};
        Check(b::handbacks.Draw(destination,c.body[i],10070,{},displayed)&&displayed.position[0]>.3f,
            "first ordinary write preserves the displayed rescue position");
        Check(!b::handbacks.Draw(destination,c.body[i],12000,{},displayed),"ordinary handback completes");
    }
    b::PublishLease(l);
    std::array<unsigned char,0x1160> fight{};const auto actionAt=reinterpret_cast<Id>(fight.data());
    f::Store(actionAt+0x1108,g::mem::Seat(0));f::Store(actionAt+0x1118,handle);
    standalone::victim_roots::CheckPhysicalCommit(actionAt);
    Check(b::localConflict.load()==l.action&&!b::Enemy(c.body[2])&&!b::Copy(c.body[1]),
        "real physical attack takes both placements through the production commit");
    b::Unpublish();b::localConflict.store(oldConflict);b::scopeLive=liveBefore;b::returnBodyAlive=aliveBefore;
    if(oldLease)b::PublishLease(*oldLease);
    f::Store(g::mem::game+0x41227c0,alias);
    std::puts("PASS r602 B4 published roles, next phase, both handbacks and genuine physical takeover");
    g::HeldObserver held{};held.grab=grab;held.grab.victimHost=false;
    held.cast=c;std::swap(held.cast.actor[0],held.cast.actor[1]);std::swap(held.cast.body[0],held.cast.body[1]);
    held.hold={actionAt,77,{},39};
    std::atomic<std::shared_ptr<const g::NativeSync>> receipt;
    auto resolved=held.cast;resolved.body[2]=moved;f::Store(handle.slot+8,moved);
    Check(g::FollowWitness(held,resolved,scope,receipt)&&held.hold.generation==39&&!receipt.load(),
        "same witnessed grabber moved before acceptance");
    Check(g::SameHeldGeneration(held.hold,{actionAt,77,{},39})&&!g::SameHeldGeneration(held.hold,{actionAt,77,{},40}),"new hold cannot inherit witness");
    held.active={held.grab,10};held.victimIssued=true;held.seen=now;
    receipt.store(std::make_shared<const g::NativeSync>(g::NativeSync{scope,11000,held.active,held.cast,g::Family::Blade,true}));
    resolved.body[2]=original;f::Store(handle.slot+8,original);
    Check(g::FollowWitness(held,resolved,scope,receipt)&&receipt.load()->cast==resolved&&receipt.load()->through==11000&&
          held.seen==now&&held.victimIssued&&held.active.press==10,"same movement after acceptance preserves issuance and deadline");
    auto changed=resolved;++changed.actor[2].handle.generation;
    Check(!g::FollowWitness(held,changed,scope,receipt),"reject a new generation");
    changed=resolved;++changed.actor[2].id;Check(!g::FollowWitness(held,changed,scope,receipt),"reject a new entity");
    changed=resolved;changed.body[1]=moved;Check(!g::FollowWitness(held,changed,scope,receipt),"players stay fixed");
    receipt.store({});resolved.body[2]=moved;f::Store(handle.slot+8,moved);
    Check(!g::FollowWitness(held,resolved,scope,receipt)&&!receipt.load(),"cannot revive a retired reservation");
    f::Store(handle.slot+8,original);
    std::puts("PASS r602 S3 physical victim follows only the same witnessed infected before and after acceptance");
}
inline void Run(){f::NativeBoundary(&Scene);}
}
