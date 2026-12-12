#pragma once
#include "human_melee_replication.hpp"

namespace host_human_attack_tests {
using namespace contact_frame_tests;

struct Recorded {
    bool host{};
    Id call{}, spawner{}, ordinal{}, hostId{}, guestId{}, move{}, attackerClip{}, victimClip{};
    bool previouslyMatched{}, committed{};
    Frames inputs{};
    nr_enemy::Pose human{}, player{};
};

inline bool Replay(const Recorded& row){
    Fixture f;
    NativeLease lease(f,!row.host);
    const Id scope=f.scope, now=lease.link.at;
    auto observer=lease.link,owner=observer;owner.host=row.host;
    melee::Messages sender(true),receiver(true);
    auto sign=[](auto data){return ej::Hmac(r41_wound_tests::PairKey(),data);};
    auto verify=[&](auto data,auto tag){const auto h=sign(data);return std::equal(tag.begin(),tag.end(),h.begin(),h.end());};
    auto receive=[&](auto data){return receiver.Receive(data,observer,scope,now,verify);};
    // A version-7-only viewer can still receive an attack on its remote P2.
    melee::Messages legacy(true),announcer(true);
    auto legacyAd=[&](auto packet){return packet[6]==16||legacy.Receive(packet,owner,scope,now,verify);};
    announcer.Send(observer,scope,now,sign,legacyAd,true,true,true,true,false,true,true,true,true,true);
    legacy.Send(owner,scope,now,sign,receive,true,true,true,true,false,true,true,true,true,true);
    Require(legacy.SupportsHumanMelee(scope)&&!legacy.SupportsHumanMelee(scope,true),"legacy direction only");
    sender.Send(owner,scope,now,sign,receive,true,true,true,true,false,true,true,true,true,true);
    auto capabilities=[&](auto packet){return sender.Receive(packet,owner,scope,now,verify);};
    receiver.Send(observer,scope,now,sign,capabilities,true,true,true,true,false,true,true,true,true,true);
    Require(sender.SupportsHumanMelee(scope,row.host)&&receiver.SupportsHumanMelee(scope,row.host),"negotiated physical victim stage");

    const auto enemy=Address(f.enemy),physical=Address(f.physical.object),partner=f.actor;
    Put(enemy,standalone::enemy_animation::game+0x2b9c020);
    const auto localId=row.host?row.hostId:row.guestId,peerId=row.host?row.guestId:row.hostId;
    Put(enemy+0xc0,localId);Put(physical+0xc0,Id{701});
    const auto view=r42_root_tests::View(row.host);
    vr::Pair pair{view.key,peerId,{f.enemyHandle,localId},standalone::guest_combat::Identify(physical),enemy,physical};
    pair.enemy.id=localId;pair.enemy.spawner=row.spawner;pair.enemy.occurrence=static_cast<std::uint16_t>(row.ordinal);
    vr::OpeningAction desc{};desc.actors[0]=f.enemyHandle;desc.actors[1]=f.physical.handle;
    desc.definition=Address(f.definition);f.definition[0]=row.move;
    std::array<Id,5> attacker{},victim{};
    attacker.back()=row.attackerClip;victim.back()=row.victimClip;
    Put(desc.definition+0x120,Id{});
    Put(desc.definition+0x68,Address(attacker));Put(desc.definition+0x70,row.victimClip?Address(victim):Id{});
    SetPose(enemy+0x100,row.human);SetPose(physical+0x100,row.player);
    SetFrames(desc,row.inputs);
    melee::Move m{};m.name=row.move;m.hostId=row.hostId;m.guestId=row.guestId;
    m.ordinal=pair.enemy.occurrence;m.spawner=row.spawner;m.npcAttacks=true;
    Require(vr::HumanRoleClip(desc.definition,0,m.humanAttackerClip),"read authored attack");
    if(row.host)m.humanVictimClip=vr::HumanVictimClip(desc.definition);
    m.contactFrames=vr::ReadStrikeSelection(pair,&desc,m.humanVictimClip);
    Require(row.committed,"owner controller still held the archived action");
    if(!m.contactFrames){std::cout<<"owner input refusal ";return false;}
    if(row.host&&!row.victimClip&&!frame::ReadHumanContactFrames(reinterpret_cast<Id>(&desc),physical,enemy)){
        Require(!vr::ReadStrikeSelection(pair,&desc,Id{1}),"distant pair cannot claim a victim reaction");
        auto displaced=row.inputs;displaced.secondary.position[0]+=1.f;
        SetFrames(desc,displaced);
        Require(!vr::ReadStrikeSelection(pair,&desc,Id{0}),"distant windup requires both origins on the human");
        SetFrames(desc,row.inputs);
    }
    Require(!row.host||!legacy.Publish(scope,now,m),"old viewer never queued for a host attack");
    Require(sender.Publish(scope,now,m)!=0,"owner queued the signed stage");
    std::vector<std::uint8_t> packet;
    auto save=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
    sender.Send(owner,scope,now,sign,save);
    Require(packet.size()>124&&packet[4]==(row.host?8:7),"correct directional format");
    auto corrupt=packet;corrupt.back()^=1;receive(corrupt);
    receiver.Receive(packet,owner,scope,now,verify);
    melee::Move got{},duplicate{};
    Require(!receiver.Take(scope,now,got),"wrong direction and damaged signature rejected");
    receive(packet);receive(packet);
    Require(receiver.Take(scope,now,got)&&!receiver.Take(scope,now,duplicate)&&got.contactFrames==m.contactFrames&&
        got.humanAttackerClip==row.attackerClip&&got.humanVictimClip==m.humanVictimClip,"exact stage delivered once");

    Put(enemy+0xc0,peerId);pair.enemy.id=peerId;pair.peer=localId;pair.attacker.id=peerId;
    pair.defender=f.proof.player;pair.defenderBody=partner;
    SetPose(partner+0x100,row.player);
    vr::Replay request{observer,scope,got,pair,nullptr};request.preparedOpening=&desc;
    unsigned starts{};
    const auto constructor=[&](void* arg){
        const auto d=vr::ReadDescriptor(arg,true,0,row.move);
        Require(d.a==enemy&&d.b==partner&&frame::ReadContactInputs(reinterpret_cast<Id>(arg))==got.contactFrames,
            "constructor got only the observer bodies and both signed inputs");
        ++starts;return Address(f.action);
    };
    const auto submit=[&]{return vr::SubmitSelected(request,&desc,[]{return true;},constructor);};
    Require(!submit()&&!starts,"physical victim cannot be driven by replay");
    desc.actors[1]=f.replica.handle;
    if(row.host){
        Put(desc.definition+0x70,Address(victim));++victim.back();
        Require(!submit()&&!starts,"different authored victim clip refused");
        --victim.back();
    }
    ++attacker.back();Require(!submit()&&!starts,"different authored attacker clip refused");--attacker.back();
    vr::HostRoot mirror{};
    const auto start=[&]{const auto instance=submit();return vr::Submission{instance?request.result:vr::Action{},false};};
    const auto read=[&]{return std::optional{request.result};};
    const auto cancel=[](vr::Action){return vr::EndResult::Refused;};
    mirror.Apply(scope,got,pair,start,read,cancel);
    mirror.Apply(scope,got,pair,start,read,cancel);
    if(row.host&&got.humanVictimClip&&row.victimClip){
        auto ack=[&](auto bytes){return sender.Receive(bytes,owner,scope,now,verify);};
        receiver.Send(observer,scope,now,sign,ack);
        auto phase=got;phase.phase={got.name,got.name,1};++phase.name;
        ++phase.humanAttackerClip;phase.humanVictimClip=0;
        Require(sender.Publish(scope,now+1,phase),"signed continuation queued");
        sender.Send(owner,scope,now+1,sign,save);
        receiver.Receive(packet,observer,scope,now+1,verify);
        melee::Move next{};
        Require(receiver.Take(scope,now+1,next)&&next.phase==phase.phase&&
            next.humanVictimClip==phase.humanVictimClip&&next.humanAttackerClip==phase.humanAttackerClip,
            "successor retains its own role tracks");
        receiver.Send(observer,scope,now+1,sign,ack);
        auto end=next;end.ended=true;end.contactFrames.reset();
        Require(sender.Publish(scope,now+2,end),"signed END queued");
        sender.Send(owner,scope,now+2,sign,save);
        receiver.Receive(packet,observer,scope,now+2,verify);
        Require(receiver.Take(scope,now+2,next)&&next.ended&&next.episode==got.episode&&
            next.humanVictimClip==end.humanVictimClip&&!next.contactFrames,"END delivered on the same episode");
    }
    return starts==1&&request.usedRunnerFrames&&mirror.action.instance==Address(f.action);
}

inline void Archive(const char* path,unsigned hostTotal,unsigned guestTotal,unsigned guestKept){
    std::ifstream in(path);Recorded r{};unsigned rows[2]{},starts[2]{},kept{},paired{};
    while(in>>r.host>>r.call>>r.spawner>>r.ordinal>>r.hostId>>r.guestId>>r.move>>r.attackerClip>>r.victimClip>>r.previouslyMatched>>r.committed){
        for(auto* pose:{&r.inputs.primary,&r.inputs.secondary,&r.human,&r.player}){
            for(unsigned i=0;i<3;++i)in>>pose->position[i];
            for(auto& q:pose->rotation)in>>q;
        }
        Require(in.good(),"complete archive record");
        ++rows[r.host];
        const bool started=Replay(r);
        if(started){++starts[r.host];if(r.host&&r.victimClip)++paired;if(!r.host&&r.previouslyMatched)++kept;}
        else std::cout<<"refused archived call "<<r.call<<" host="<<r.host<<"\n";
    }
    std::cout<<"host attacks "<<starts[1]<<"/"<<rows[1]<<", paired "<<paired<<", existing direction retained "
             <<kept<<"/"<<guestKept<<", existing direction admitted "<<starts[0]<<"/"<<rows[0]<<"\n";
    Require(in.eof()&&rows[1]==hostTotal&&rows[0]==guestTotal&&starts[1]==hostTotal&&paired==1&&kept==guestKept,
        "both room denominators, known paired reaction and retained older starts");
    std::cout<<"PASS archived physical-victim stages through signed wire and observer constructor\n";
}
}
