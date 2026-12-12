#pragma once
#include "generic_stage_inputs.hpp"
#include <fstream>

namespace human_melee_replication_tests {
using namespace contact_frame_tests;

inline void DebitFinishers(){
    Fixture f;
    NativeLease lease(f,true);
    const auto body=Address(f.enemy);
    using standalone::enemy_animation::game;
    Put(body,game+0x2b9c020);
    constexpr Id scope=430, now=1000;
    auto host=r42_root_tests::Link(true,now),guest=r42_root_tests::Link(false,now);
    melee::Messages peer(true);
    auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    auto verify=[&](auto bytes,auto tag){const auto h=sign(bytes);return std::equal(tag.begin(),tag.end(),h.begin(),h.end());};
    auto toGuest=[&](auto bytes){return peer.Receive(bytes,guest,scope,now,verify);};
    auto toHost=[&](auto bytes){return melee::victimRoots.Receive(bytes,host,scope,now,verify);};
    melee::victimRoots.Send(host,scope,now,sign,toGuest,true,true,true,true,false,true,true,true,true,true);
    peer.Send(guest,scope,now,sign,toHost,true,true,true,true,false,true,true,true,true,true);
    vr::OpeningAction descriptor{};
    descriptor.definition=Address(f.definition);
    descriptor.actors[0]=f.replica.handle;
    descriptor.actors[1]=f.enemyHandle;
    const Id move=6488330324074730224ULL;
    f.definition[0]=move;
    Require(!standalone::r20_off_guard::Infected(body)&&!vr::ReadDescriptor(&descriptor,true).a,
        "old target and descriptor checks refused the recorded human finisher");
    struct Row { Id wire,episode,target;bool ended; };
    // Six class refusals in the archived host journal. Two are ENDs.
    for(const Row row : std::array<Row,6>{{
        {1,1,4597218835118132888ULL,false},{2,1,4597218835118132888ULL,true},
        {3,3,7818795254180099464ULL,false},{4,3,7818795254180099464ULL,true},
        {5,5,4597219934629761099ULL,false},{7,7,6756684057875337227ULL,false}}}){
        melee::Move m{};m.name=move;m.spawner=1;m.episode=row.episode;m.serial=row.wire;
        m.hostId=m.guestId=row.target;m.witnessedPair=true;m.ended=row.ended;
        Require(melee::ValidPlayerMelee(m)&&melee::DebitFinisher(m)&&pd::DebitFinisherTarget(body,true,scope),
            "signed human finisher reaches normal stage or END processing");
        if(!m.ended){
            const auto selected=vr::ReadDescriptor(&descriptor,true,m.name);
            Require(selected.name==m.name&&selected.a==f.actor&&selected.b==body,
                "stock selection names the signed move, attacker and human victim");
        }
    }
    Require(!pd::DebitFinisherTarget(body,false,scope)&&!pd::DebitFinisherTarget(body,true,scope+1)&&
        !pd::DebitFinisherTarget(0,true,scope)&&!vr::ReadDescriptor(&descriptor,true,move+1).a,
        "wrong seat, scope, missing body or different move refused");
    Put(body,std::uintptr_t{1});
    Require(!pd::DebitFinisherTarget(body,true,scope),"unclassified target refused");
    std::cout<<"PASS r430 human debit finisher replay: four openings and two ends pass the target check\n";
}

inline void Wire(){
    DebitFinishers();
    auto guest=r42_root_tests::Link(false,1000),host=r42_root_tests::Link(true,1000);
    constexpr Id scope=17;
    melee::Messages tx(true),rx(true);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto h=sign(bytes);return std::equal(tag.begin(),tag.end(),h.begin(),h.end());};
    const auto toGuest=[&](auto bytes){return tx.Receive(bytes,guest,scope,1000,verify);};
    const auto toHost=[&](auto bytes){return rx.Receive(bytes,host,scope,1000,verify);};
    auto m=r42_root_tests::Move(false,0xde64531c4f1833fcULL);
    m.humanAttackerClip=12056387275357892621ULL;m.contactFrames=samples[0].frames;
    Require(!tx.Publish(scope,1000,m),"legacy peer cannot receive a human victim stage");
    rx.Send(host,scope,1000,sign,toGuest,true,true,true,true,false,true,true,true,true,true);
    tx.Send(guest,scope,1000,sign,toHost,true,true,true,true,false,true,true,true,true,true);
    Require(tx.SupportsHumanMelee(scope)&&rx.SupportsHumanMelee(scope),"both parties negotiated human melee");
    melee::Messages oldPeer(true);
    auto discard=[](auto){return true;};
    oldPeer.Send(guest,scope,1000,sign,discard,true,true,true,true,false,true,true,true,true,true);
    melee::Messages announcer(true);
    auto withoutPairCapability=[&](auto bytes){
        return bytes[6]==15||oldPeer.Receive(bytes,guest,scope,1000,verify);
    };
    announcer.Send(host,scope,1000,sign,withoutPairCapability,true,true,true,true,false,true,true,true,true,true);
    Require(oldPeer.SupportsHumanMelee(scope)&&!oldPeer.SupportsHumanPairs(scope),"old humans-only peer keeps the existing wire format");
    Require(tx.SupportsHumanPairs(scope)&&rx.SupportsHumanPairs(scope)&&!rx.SupportsHumanPairs(scope+1),
        "human two-performer playback requires negotiated capability in this encounter");
    auto opening=m;opening.contactFrames.reset();
    const vr::Action committed{27,m.name,{},6};
    Require(!vr::HumanOpeningFromContinuation(opening,committed,0,m.contactFrames)&&
            !vr::HumanOpeningFromContinuation(opening,committed,m.humanAttackerClip,{}),
        "victim-only or missing-input continuation cannot open an attack");
    Require(vr::HumanOpeningFromContinuation(opening,committed,m.humanAttackerClip,m.contactFrames)&&
            opening==m,"an independently verified continuation keeps both frames as a new opening");
    opening.episode=1;
    Require(!vr::HumanOpeningFromContinuation(opening,committed,m.humanAttackerClip,m.contactFrames),
        "an existing signed stage cannot be relabelled an opening");
    auto bad=m;bad.partnerTarget=true;Require(!tx.Publish(scope,1001,bad),"no remote physical target");
    bad=m;bad.contactFrames.reset();Require(!tx.Publish(scope,1001,bad),"no unsigned opening geometry");
    const auto transfer=[&](Id when){
        Require(tx.Publish(scope,when,m,&m.serial)!=0,"queue witnessed human stage");
        std::vector<std::uint8_t> packet;
        const auto save=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
        tx.Send(guest,scope,when,sign,save);
        Require(packet.size()>124&&packet[4]==7,"extended victim-root packet");
        auto broken=packet;broken.back()^=1;
        melee::Move got{},extra{};
        rx.Receive(broken,host,scope,when,verify);
        Require(!rx.Take(scope,when,got),"modified human stage rejected");
        rx.Receive(packet,host,scope,when,verify);rx.Receive(packet,host,scope,when,verify);
        Require(rx.Take(scope,when,got)&&!rx.Take(scope,when,extra),"human stage delivered once");
        if(!m.episode)m.episode=got.episode;
        Require(got==m,"phase, clip, life and both inputs round trip");
        rx.Send(host,scope,when,sign,toGuest);
    };
    transfer(1002);
    m.phase={m.name,m.name,1};++m.name;++m.humanAttackerClip;transfer(1003);
    m.ended=true;m.contactFrames.reset();transfer(1004);
    Fixture f;NativeLease lease(f,true);
    const auto enemy=Address(f.enemy),partner=f.actor;
    const auto view=r42_root_tests::View(true);
    const vr::Pair pair{view.key,view.peerId,{f.enemyHandle,view.key.id},f.proof.player,enemy,partner};
    vr::OpeningAction selected{};selected.definition=Address(f.definition);f.definition[0]=m.name;
    selected.actors[0]=f.enemyHandle;selected.actors[1]=f.replica.handle;
    auto local=samples[0].frames;local.primary.position[0]+=.2f;
    SetFrames(selected,local);SetPose(enemy+0x100,local.primary);SetPose(partner+0x100,local.secondary);
    m.ended=false;m.contactFrames=samples[0].frames;
    bool used=false;unsigned calls=0;
    Require(vr::StartWithRunnerFrames(m,pair,&selected,used,[&](void* arg){
        ++calls;Require(arg!=&selected&&frame::ReadContactInputs(reinterpret_cast<Id>(arg))==m.contactFrames,
            "signed human NPC receives the two original stock inputs");return Id{1};
    })&&used&&calls==1,"exactly one native constructor");
    selected.actors[1]=f.physical.handle;used=false;
    Require(!vr::StartWithRunnerFrames(m,pair,&selected,used,[&](void*){++calls;return Id{1};})&&calls==1&&!used,
        "human stage cannot use or fall back to the physical player");
    auto partnerPose=local.primary,humanPose=partnerPose;humanPose.position[0]+=4.f;
    SetPose(partner+0x100,partnerPose);SetPose(enemy+0x100,humanPose);
    SetFrames(selected,{humanPose,humanPose});const auto at=reinterpret_cast<Id>(&selected);
    Require(!frame::ReadContactFrames(at,partner,enemy)&&frame::ReadHumanContactFrames(at,partner,enemy),
            "a human parry can take both verified frame origins from its victim");
    SetFrames(selected,{partnerPose,humanPose});
    Require(!frame::ReadHumanContactFrames(at,partner,enemy),"a separated pair cannot supply mixed origins");
    humanPose.position[0]+=2.f;SetPose(enemy+0x100,humanPose);SetFrames(selected,{humanPose,humanPose});
    Require(!frame::ReadHumanContactFrames(at,partner,enemy),"distant selection cannot expand the placement bound");
    std::cout<<"PASS human victim-owned opening, phase and end use authenticated ordered clips and frames\n";
}

// Exercise the production constructor-input checks with closed-run poses.
// Each row supplies both owner descriptors, both host descriptors and both seats' role roots.
inline void Replay(const char* path){
    std::ifstream file(path);Require(file.good(),"recorded input file available");
    Fixture f;NativeLease lease(f,true);
    const auto physical=Address(f.physical.object),enemy=Address(f.enemy),partner=f.actor;
    Id move{};unsigned phase{},rows{},applied{};
    while(file>>move>>phase){
        std::array<nr_enemy::Pose,8> poses{};
        for(auto& p:poses){
            for(unsigned i=0;i<3;++i)file>>p.position[i];
            for(auto& q:p.rotation)file>>q;
            Require(file.good()&&nr_enemy::Valid(p),"complete valid recorded pose");
        }
        Frames owner{poses[0],poses[1]},local{poses[2],poses[3]};
        vr::OpeningAction desc{};SetFrames(desc,local);
        SetPose(partner+0x100,poses[4]);SetPose(enemy+0x100,poses[5]);
        vr::OpeningAction original{};SetFrames(original,owner);
        const auto captured=frame::ReadHumanContactFrames(reinterpret_cast<Id>(&original),partner,enemy);
        const auto windup=frame::KnifeWindup(move)?frame::ReadWindup(reinterpret_cast<Id>(&original),partner,enemy):std::nullopt;
        SetPose(partner+0x100,poses[6]);SetPose(enemy+0x100,poses[7]);
        desc.definition=Address(f.definition);f.definition[0]=move;
        desc.actors[0]=f.replica.handle;desc.actors[1]=f.enemyHandle;
        const auto view=r42_root_tests::View(true);
        pd::Replay replay{};replay.move=melee::ActionOf(view,lease.link,move,false,false);
        replay.move.phase.index=phase;replay.move.witnessedPair=move!=melee::PlayerDodgeRoot;
        replay.move.contactFrames=captured;replay.pair={view.key,view.peerId,f.proof.player,{f.enemyHandle,view.key.id},partner,enemy};
        replay.selectedOpening=&desc;
        const auto before=desc;
        bool placed=false;
        if(windup){
            replay.move.contactFrames.reset();replay.move.windupFrames=windup;
            vr::OpeningAction copy{};
            placed=pd::CopyWindupDescriptor(&desc,&desc,replay.move,replay.pair,physical,copy);
            if(placed){
                auto expected=desc;
                Require(frame::SetWindupOnCopy(reinterpret_cast<Id>(&expected),*windup,partner,enemy,physical)&&
                    !std::memcmp(&copy,&expected,sizeof(copy)),"windup uses the owner's two upright frames");
            }
        }else if(captured&&melee::ValidContactFrames(replay.move)){
            pd::StartContact(replay,&desc,[]{return true;},[&](void* actual){
                placed=actual!=&desc;
                if(placed)Require(frame::ReadContactInputs(reinterpret_cast<Id>(actual))==owner,"exact owner position and quaternion on both constructor inputs");
                return Id{1};
            });
            Require(replay.usedContactFrames==placed,"placement recorded for the accepted stock call");
        }
        auto bytes=std::as_writable_bytes(std::span{&desc,1});
        Require(!frame::PlaceContactFrames(bytes,owner,physical,enemy,physical),"physical player protected");
        Require(!std::memcmp(&before,&desc,sizeof(desc)),"the real observer selection is unchanged");
        ++rows;applied+=placed;
        std::cout<<"recorded "<<move<<" phase="<<phase<<" ownerReach="<<captured.has_value()<<" windup="<<windup.has_value()<<" placed="<<placed<<"\n";
    }
    Require(rows&&file.eof(),"read all recorded constructors");
    std::cout<<"PASS recorded player constructor inputs "<<applied<<"/"<<rows<<"\n";
}
}
