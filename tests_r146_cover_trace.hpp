#pragma once
#include "tests_r145_cover_partner_motion.hpp"

namespace cover_trace_tests {
using namespace contextual_dodge_motion_tests;
namespace draw=standalone::infected_melee_draw;
namespace pd=standalone::player_dodge;

inline void Case(bool host,unsigned seat){
    physical_infected_melee_tests::Scene s;
    auto& f=s.f;
    s.Performer(seat);
    const Id name=nr_runner::Sid("switchblade-low-cover-attack-1-hit");
    f.SetAction(name,rootLineage);
    f.definition[0x10/8]=draw::ContextualImpactKind;
    f.definition[0x68/8]=117;f.definition[0x70/8]=119;
    const auto action=f.proof.action;
    const auto performer=seat?f.replica.handle:f.physical.handle;
    Put(action.instance+0x80,s.PlayerAction().slot);Put(action.instance+0x1108,performer);
    Put(action.instance+0x1118,f.enemyHandle);s.NpcAction(s.PlayerAction());
    const auto player=seat?f.actor:s.physical;
    pd::Pair pair{s.track.key,s.map.peerId,standalone::guest_combat::Identify(player),
                  {f.enemyHandle,s.map.id},player,s.body};
    auto link=s.session.link;link.host=host;link.run=pair.enemy.run;link.encounter=pair.enemy.encounter;
    pd::Move move{};move.witnessedPair=true;move.episode=27;move.serial=32;move.name=name;
    move.spawner=pair.enemy.spawner;move.ordinal=pair.enemy.occurrence;
    move.hostId=host?pair.enemy.id:pair.peer;move.guestId=host?pair.peer:pair.enemy.id;
    move.phase={0x6eb9b07ec002c33bULL,0x7b298fe79dfa07caULL,4};
    nr_enemy::Pose input{{400.375153f,1.910926f,240.005157f},{0.f,-.234634f,0.f,.972084f}};
    move.contactFrames=standalone::infected_melee_frame::ContactFrames{input,input};
    draw::Proof proof{s.scope,move.episode,seat,pair,action,draw::Kind::Impact,host,move.phase.index,Address(f.definition)};
    const auto savedScope=draw::activeScope.exchange(s.scope);
    nr_enemy::View view{};view.key=pair.enemy;view.peerId=pair.peer;view.alive=true;view.paired=true;
    draw::CoverTrace tape;
    const auto began=s.now;
    auto now=began;
    auto playerXYZ=cover_partner_motion_tests::shipyard[0].owner;
    std::array<float,3> enemyXYZ{400.373962f,1.884113f,240.205261f};
    unsigned sampled{};
    bool expectedAttached=true;
    const auto read=[&](const draw::Proof& current,bool mayFollow){
        ++sampled;
        const auto result=draw::MeasureCover(link,current,mayFollow,[&]{return view;},[&](std::uintptr_t actor,auto& xyz){
            if(actor!=player&&actor!=s.body)return false;
            xyz=actor==player?playerXYZ:enemyXYZ;return true;
        },[&]{return now;});
        Require(result.bodies.begin==now&&result.bodies.end==now&&result.bodies.seat==seat&&
                result.bodies.player==playerXYZ&&result.bodies.enemy==enemyXYZ&&result.attached==expectedAttached&&
                result.rosterDead==view.killed,"exact held or unconfirmed cover measurement and both selected actors");
        return result;
    };
    const auto poll=[&](Id dt){now=began+dt;link.at=now;tape.Poll(link,s.scope,now,read);};
    tape.Begin(proof,move,link,began);poll(0);poll(50);
    Require(sampled==1,"idle frames throttle the recorder");
    playerXYZ=cover_partner_motion_tests::shipyard[10].owner;enemyXYZ[2]+=.35f;
    poll(1000);Require(sampled==2,"subsequent cover measurement while the action stays attached");
    expectedAttached=false;s.NpcAction({});poll(1200);
    auto end=move;end.ended=true;
    tape.Advance(s.scope,seat,end,link,began+2015);
    view.killed=true;view.alive=false;poll(2015);
    poll(2115);poll(2500);poll(3415);poll(3615);
    Require(sampled==7,"confirmed death retains the two actors through the recorded fall and then retires");
    const auto json=tape.Json();
    Require(json.find("\"total\":7,")!=json.npos&&json.find("\"attachmentConfirmed\":true")!=json.npos&&
            json.find("\"attachmentConfirmed\":false,\"rosterDead\":true,\"signedClosed\":true")!=json.npos,
            "retained report distinguishes a confirmed attachment from an unconfirmed dead target");
    view.killed=false;view.alive=true;s.NpcAction(s.PlayerAction());
    const auto lost=draw::MeasureCover(link,proof,true,[&]{return view;},[&](std::uintptr_t,auto& xyz){
        xyz=enemyXYZ;view.peerId=0;return true;
    },[&]{return now;});
    Require(!lost.bodies.begin,"mapping changed between the two local reads");
    view.peerId=pair.peer;
    tape.Begin(proof,move,link,now);++link.run;
    tape.Poll(link,s.scope,now,read);Require(sampled==7,"next run cannot inherit either actor sample");
    --link.run;
    move.contactFrames.reset();tape.Begin(proof,move,link,now);poll(3900);
    Require(sampled==7,"an older peer with no signed cover start does not enable the recorder");
    draw::activeScope=savedScope;
}
inline void OwnerCommit(bool host,bool opening,bool frames,bool limit=false){
    physical_infected_melee_tests::Scene s;
    auto& f=s.f;
    const auto last=nr_runner::Sid("switchblade-low-cover-attack-1-hit");
    const std::array<Id,5> moves{0x6eb9b07ec002c33bULL,0xea2bf478433b6c07ULL,0x1f56a408820512edULL,0x7b298fe79dfa07caULL,last};
    static Id newScope=936000;
    const auto scope=++newScope;
    standalone::enemies::scopeVersion=scope;
    const auto slot=f.image.base+standalone::r20_off_guard::InfectedTable+standalone::r20_off_guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"fixture infected type");
    Put(slot,f.image.base+standalone::r20_off_guard::OffGuardRva);
    f.definition[0x10/8]=draw::ContextualImpactKind;f.definition[0x68/8]=117;f.definition[0x70/8]=119;
    const auto player=s.physical;
    pd::Pair pair{s.track.key,s.map.peerId,standalone::guest_combat::Identify(player),{f.enemyHandle,s.map.id},player,s.body};
    auto link=s.session.link;link.host=host;link.run=pair.enemy.run;link.encounter=pair.enemy.encounter;
    auto remote=link;remote.host=!host;
    nr_enemy::View row{};row.key=pair.enemy;row.peerId=pair.peer;row.paired=row.alive=row.peerAlive=true;
    nr_enemy::Pose input{{400.375153f,1.910926f,240.005157f},{0,-.234634f,0,.972084f}};
    const standalone::infected_melee_frame::ContactFrames contacts{input,input};
    melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
    auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    auto verify=[&](auto bytes,auto tag){const auto mac=sign(bytes);return std::equal(tag.begin(),tag.end(),mac.begin(),mac.end());};
    Id now=s.now;
    auto acknowledge=[&](auto packet){return tx.Receive(packet,link,scope,now,verify);};
    rx.Send<melee::PlayerCatalogue::IncludeContactFrames>(remote,scope,now,sign,acknowledge,true);
    const auto send=[&](auto packet){return rx.Receive(packet,remote,scope,now,verify);};
    const auto exchange=[&]{
        link.at=remote.at=now;
        tx.Send(link,scope,now,sign,send);rx.Send(remote,scope,now,sign,acknowledge);
        pd::Move got{};Require(rx.Take(scope,now,got),"signed publication reached the other role");return got;
    };
    pd::ClearOwner();
    unsigned count=opening?1:static_cast<unsigned>(moves.size());
    for(unsigned i=0;i<count;++i){
        const auto name=opening?last:moves[i];
        const Lineage lineage{27,i,117};
        f.SetAction(name,lineage);
        const auto action=f.proof.action;
        Put(action.instance+0x80,s.PlayerAction().slot);Put(action.instance+0x1108,f.physical.handle);
        Put(action.instance+0x1118,f.enemyHandle);s.NpcAction(s.PlayerAction());
        pd::vr::SwingPositions observed{};
        if(name==last&&frames)observed.contactFrames=contacts;
        pd::ObserveCommittedOwner(link,scope,now,pair,row,action,lineage,tx,observed);
        const auto got=exchange();
        Require(got.name==name&&got.phase.index==i&&got.contactFrames==observed.contactFrames,"source and peer agree on the accepted contact inputs");
        now+=80;
    }
    const auto seen=pd::owner;
    bool watched=false;
    draw::coverTrace.Poll(link,scope,GetTickCount64(),[&](const draw::Proof& proof,bool){
        watched=proof.scope==scope&&proof.seat==0&&proof.episode==seen.move.episode&&proof.action==seen.last;
        return draw::CoverMeasurement{};
    });
    Require(watched==frames,"physical publication enrolls the local cover recorder only with the contact inputs");
    if(host){row.peerAlive=false;row.peerKilled=true;}else{row.alive=false;row.killed=true;}
    const auto holds=[&]{return pd::PhysicalImpactAfterDeath(seen,row,link,scope)==pd::OwnerAttachment::Cover;};
    Require(holds()==frames,"original controllers can retain the accepted signed knife contact");
    if(!frames){pd::ClearOwner();return;}
    ++row.peerId;Require(!holds(),"foreign roster actor excluded");--row.peerId;
    ++link.joinBoot;Require(!holds(),"other session excluded");--link.joinBoot;
    s.DifferentInstance();Require(!holds(),"replacement or stale allocation cannot extend a terminal contact");
    s.NpcAction(s.PlayerAction());
    Put(seen.last.instance+0x1118,f.replica.handle);Require(!holds(),"other enrolled target excluded");
    Put(seen.last.instance+0x1118,f.enemyHandle);
    const auto poll=[&]{
        const auto attachment=holds()?pd::OwnerAttachment::Cover:pd::OwnerAttachment::Released;
        pd::FinishOwnerPoll(pd::owner,link,scope,now,false,{},attachment,tx,row.killed);
    };
    const auto deadAt=now;
    poll();now+=1100;poll();
    Require(pd::owner.impactDeathAt==deadAt&&pd::observing,"confirmed death keeps the same native action for the observed release interval");
    if(limit)now=deadAt+2000;
    else s.NpcAction({});
    poll();
    const auto ended=exchange();
    Require(!pd::observing&&ended.ended&&ended.episode==seen.move.episode&&ended.name==last&&
            !ended.contactFrames&&ended.playedMs==now-seen.started,"exactly one signed END at native release or the two-second bound");
    tx.Send(link,scope,now,sign,send);
    pd::Move duplicate{};Require(!rx.Take(scope,now,duplicate),"no second end for this contact");
}
inline void Run(){
    for(const bool host:{false,true})for(const unsigned seat:{0u,1u})Case(host,seat);
    std::puts("PASS r146 Shipyard infected contact sampling through release on both seats");
    for(const bool host:{false,true}){
        OwnerCommit(host,false,true);OwnerCommit(host,true,true,true);OwnerCommit(host,false,false);
    }
    std::puts("PASS r150 physical cover opening and four transitions, both death orders, bounded native release and signed END");
}
}
