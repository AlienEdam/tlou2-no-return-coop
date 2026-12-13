#pragma once
#include "contact_frames.hpp"

namespace human_melee_replication_tests { inline void NegotiateHumanPair(std::uint64_t,std::uint64_t); }
namespace dodge_input_tests {
using namespace contact_frame_tests;
inline constexpr Id policeDodge=0xafe699985ffee433ULL;
// A rotated fixture pose exercises both descriptor inputs on either seat.
inline constexpr nr_enemy::Pose dodgePose{{-24.f,3.5f,41.f},{0.f,.8f,0.f,.6f}};

enum class InputTarget { Signed, Omitted, Different };

inline void Check(bool host,bool current,InputTarget offered,bool differentFrames=false,
                  Id moveName=policeDodge,bool retainedTarget=false,bool human=false){
    Fixture f;NativeLease native(f,!host);
    struct Restore {pd::Owner value=pd::owner;bool observing=pd::observing;
        ~Restore(){pd::owner=value;pd::observing=observing;}} restore;
    pd::ClearOwner();SetInfected(f);
    auto observer=native.link,owner=observer;owner.host=host;
    const Id scope=f.scope,now=owner.at,local=host?1701:2701,remote=host?2701:1701;
    const auto physical=Address(f.physical.object),enemy=Address(f.enemy),instance=Address(f.action);
    if(human){
        Put(enemy,standalone::enemy_animation::game+0x2b9c020);
        human_melee_replication_tests::NegotiateHumanPair(scope,now);
    }
    nr_enemy::View view{};view.key={owner.run,owner.encounter,1,8410816843716098218ULL,local,0};
    view.peerId=remote;view.alive=view.peerAlive=view.paired=true;
    Put(physical+0xc0,Id{701});Put(enemy+0xc0,local);
    const pd::Pair owned{view.key,remote,{f.physical.handle,701},{f.enemyHandle,local},physical,enemy};
    Frames frames{dodgePose,dodgePose};
    if(differentFrames){frames.secondary.position[2]+=.15f;frames.secondary.rotation={.5f,.5f,-.5f,.5f};}
    SetPose(physical+0x100,frames.primary);SetPose(enemy+0x100,frames.secondary);
    vr::OpeningAction input{};input.definition=Address(f.definition);input.actors[0]=f.physical.handle;
    if(offered==InputTarget::Signed)input.actors[1]=f.enemyHandle;
    if(offered==InputTarget::Different)input.actors[1]=f.replica.handle;
    f.definition[0]=moveName;Put(Address(f.definition)+0x68,Address(f.playerRow));
    Put(Address(input)+0x3c0,Lineage{});SetFrames(input,frames);
    melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto expected=sign(bytes);return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());};
    const auto offer=[&](auto bytes){return tx.Receive(bytes,owner,scope,now,verify);};
    if(current)rx.Send<melee::PlayerCatalogue::IncludeDodgeFrames>(observer,scope,now,sign,offer,true);
    else rx.Send<melee::PlayerCatalogue::IncludeContactFrames>(observer,scope,now,sign,offer,true);
    Require(tx.SupportsContactFrames(scope)&&tx.SupportsDodgeFrames(scope)==current,"only a peer with dodge-input support receives the new geometry");
    unsigned starts{};
    const auto value=pd::CommitOwner(&input,vr::ReadDescriptor(&input,true),owner,scope,[&]{
        ++starts;f.SetAction(moveName,rootLineage);
        Put(instance+0x1108,f.physical.handle);Put(instance+0x1118,f.enemyHandle);
        if(retainedTarget)Put(instance+0x1128,f.replica.handle);
        SetFrames(input,{});return instance;
    },[&]{return now;},[&](Id id){return id==local?view:nr_enemy::View{};},[&](const auto& actors,Id){return actors==owned;},tx);
    Require(value==instance&&starts==1,"starting the physical dodge consumes its original inputs once");
    std::vector<std::uint8_t> bytes;
    const auto save=[&](auto packet){bytes.assign(packet.begin(),packet.end());return true;};
    tx.Send(owner,scope,now,sign,save);
    const bool geometry=current&&offered!=InputTarget::Different;
    Require(bytes.size()==(geometry?180u:124u),"r141 receives its original dodge packet even though it supports hit locators");
    auto corrupt=bytes;corrupt.back()^=1;rx.Receive(corrupt,observer,scope,now,verify);
    melee::Move got{},duplicate{};Require(!rx.Take(scope,now,got),"a changed dodge message cannot assign the geometry");
    rx.Receive(bytes,observer,scope,now,verify);rx.Receive(bytes,observer,scope,now,verify);
    Require(rx.Take(scope,now,got)&&got.name==moveName&&got.hostId==1701&&got.guestId==2701&&
            !rx.Take(scope,now,duplicate),"the opposite role receives the original mapped open exactly once");
    if(retainedTarget){
        const std::string history=pd::playerMeleeJournal.Json();
        const auto start=history.rfind("\"event\":\"owner-started\"");
        const char* evidence=geometry?"original inputs confirmed":current?"initial target differs":"peer lacks dodge inputs";
        Require(start!=std::string::npos&&history.find(std::string("\"dodgeInputEvidence\":\"")+evidence+"\"",start)!=std::string::npos,
                "the actual owner start records the reason for including or omitting its original inputs");
    }
    Require(got.contactFrames==(geometry?std::optional{frames}:std::nullopt),"original transforms belong to the target retail actually selected");

    pd::Replay play{observer,scope,got,{view.key,remote,f.proof.player,{f.enemyHandle,local},f.actor,enemy}};
    auto offset=frames.primary;offset.position[0]+=.72f;offset.rotation={0,0,0,1};SetPose(f.actor+0x100,offset);
    for(bool omitted:{false,true}){
        vr::OpeningAction selected{},repaired{};selected.definition=Address(f.definition);selected.actors[0]=f.replica.handle;
        if(!omitted)selected.actors[1]=f.enemyHandle;
        Put(Address(selected)+0x3c0,Lineage{});SetFrames(selected,{offset,offset});
        play.selectedOpening=&selected;play.usedContactFrames=false;
        const auto original=selected;
        if(omitted)Require(pd::CompleteDodgeTarget(play,&selected,vr::ReadDescriptor(&selected,true),repaired),
                           "the signed local target completes the exact one-performer selection");
        auto* chosen=omitted?&repaired:&selected;
        auto expected=*chosen;if(geometry)SetFrames(expected,frames);
        unsigned copies{};
        const auto result=pd::StartContact(play,&selected,[]{return true;},[&](void* args){
            ++copies;Require(std::memcmp(args,&expected,sizeof(expected))==0,"the stock dodge gets the source poses and the observer's own roles");
            return instance;
        },chosen);
        Require(result==instance&&copies==1&&play.usedContactFrames==geometry&&std::memcmp(&original,&selected,sizeof(original))==0,
                "both authored inputs use a local copy and the stock action starts once");
        if(geometry){
            auto nested=selected;play.usedContactFrames=false;
            pd::StartContact(play,&nested,[]{return true;},[&](void* args){Require(args==chosen,"a different selector call keeps its original poses");return instance;},chosen);
            Require(!play.usedContactFrames,"a nested selector cannot borrow the signed placement");
        }
    }
    if(geometry){auto phase=got;phase.phase={moveName,moveName,1};Require(!melee::ValidContactFrames(phase),"a following dodge cannot borrow an opening's contact frames");}
}

inline void Run(){
    for(bool host:{false,true}){
        for(bool modern:{false,true})for(auto target:{InputTarget::Signed,InputTarget::Omitted,InputTarget::Different})Check(host,modern,target);
        Check(host,true,InputTarget::Signed,true);
    }
    std::puts("PASS r142 infected dodge inputs through signed transport and the observer constructor, both roles and r141");
}
}
