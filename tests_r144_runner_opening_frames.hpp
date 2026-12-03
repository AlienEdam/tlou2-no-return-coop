#pragma once
#include "tests_r133_contact_frames.hpp"
#include "tests_r131_native_impact_pair.hpp"

namespace runner_opening_frame_tests {
using namespace contact_frame_tests;
constexpr Id opening=0x0ccc8fdff17e9f1fULL; // Left-foot horizontal from idle.
constexpr nr_enemy::Pose recorded{{-389.3271789550781f,-13.8591947555542f,-52.0467529296875f},
                                  {0.f,.8676706552505493f,0.f,-.4971393644809723f}};
enum class Sample {Vestige,SeparateInputs,ShortRun};

inline void Exchange(bool ownerHost,bool modern,Sample sample){
    Fixture f;NativeLease route(f,!ownerHost);
    auto observer=route.link,owner=observer;owner.host=ownerHost;
    const Id scope=f.scope,now=owner.at,local=ownerHost?409396:100409396,other=ownerHost?100409396:409396;
    nr_enemy::View view{};
    view.key={owner.run,owner.encounter,1,standalone::runner_swing::Spawner,local,1};
    view.peerId=other;view.alive=view.paired=view.peerAlive=true;
    const auto physical=Address(f.physical.object),enemy=Address(f.enemy),partner=f.actor,action=Address(f.action);
    SetInfected(f);Put(physical+0xc0,Id{701});Put(enemy+0xc0,local);
    const vr::Pair actors{view.key,other,{f.enemyHandle,local},{f.physical.handle,701},enemy,physical};

    Frames frames{recorded,recorded};
    auto ownerEnemy=recorded,ownerPlayer=recorded,copyEnemy=recorded,copyPlayer=recorded;
    if(sample==Sample::ShortRun){
        ownerEnemy.position={-405.349640f,14.701972f,-166.361969f};
        ownerPlayer.position={-405.167480f,14.701972f,-164.201889f};
        copyEnemy.position={-403.183990f,14.701970f,-164.404114f};
        copyPlayer.position={-405.349823f,14.701972f,-164.010620f};
        // R143 retained the four bodies at selection. Its two input poses were unrecorded.
        frames={ownerEnemy,ownerEnemy};
    }else{
        copyEnemy.position[0]+=.6f;copyPlayer.position[2]-=.3f;
        if(sample==Sample::SeparateInputs){
            frames.secondary.position[0]+=.21f;frames.secondary.rotation={-.5f,.5f,.5f,.5f};
        }
    }
    SetPose(physical+0x100,ownerPlayer);SetPose(enemy+0x100,ownerEnemy);
    f.SetAction(opening,rootLineage);
    vr::OpeningAction input{};input.definition=Address(f.definition);input.actors[0]=f.enemyHandle;input.actors[1]=f.physical.handle;
    SetFrames(input,frames);
    melee::Messages tx(true),rx(true);
    const auto sign=[](auto data){return ej::Hmac(r41_wound_tests::PairKey(),data);};
    const auto verify=[&](auto data,auto tag){const auto wanted=sign(data);return tag.size()==wanted.size()&&std::equal(tag.begin(),tag.end(),wanted.begin());};
    const auto advertise=[&](auto bytes){return tx.Receive(bytes,owner,scope,now,verify);};
    rx.Send(observer,scope,now,sign,advertise,true,false,false,false,false,false,false,modern);
    Require(tx.SupportsRunnerOpeningFrames(scope)==modern&&!tx.SupportsRunnerContacts(scope),"opening support is scoped separately from contact and damage support");
    auto sent=melee::ActionOf(view,owner,opening,true,false);
    vr::CaptureRunnerOpening(sent,actors,&input,tx.SupportsRunnerOpeningFrames(scope));
    Id episode{};unsigned published{};
    const auto publish=[&](std::uintptr_t){++published;episode=tx.Publish(scope,now,sent);};
    vr::CommitForVictim(false,[]{return std::uintptr_t{};},[]{},publish);
    Require(!published,"declined owner start has no replica event");
    const auto started=vr::CommitForVictim(false,[&]{SetFrames(input,{});return action;},[]{},publish);
    Require(started==action&&episode&&published==1,"only the accepted original start is published");
    std::vector<std::uint8_t> packet;
    const auto save=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
    tx.Send(owner,scope,now,sign,save);
    Require(packet.size()==(modern?180u:124u),"ordinary swing preserves the legacy packet and sends just two optional poses");
    auto corrupt=packet;corrupt.back()^=1;rx.Receive(corrupt,observer,scope,now,verify);
    auto foreign=observer;++foreign.encounter;rx.Receive(packet,foreign,scope,now,verify);
    melee::Move got{},duplicate{};Require(!rx.Take(scope,now,got),"unverified or foreign opening discarded");
    rx.Receive(packet,observer,scope,now,verify);rx.Receive(packet,observer,scope,now,verify);
    Require(rx.Take(scope,now,got)&&!rx.Take(scope,now,duplicate)&&got.episode==episode&&got.hostId==409396&&
            got.guestId==100409396&&got.contactFrames==(modern?std::optional{frames}:std::nullopt),"one opening on the mapped receiver, exact captured inputs");
    view.key.id=other;Put(enemy+0xc0,other);
    const vr::Pair pair{view.key,local,{f.enemyHandle,other},f.proof.player,enemy,partner};
    SetPose(enemy+0x100,copyEnemy);SetPose(partner+0x100,copyPlayer);
    for(bool omitted:{false,true}){
        vr::OpeningAction selection{};selection.definition=Address(f.definition);selection.actors[0]=f.enemyHandle;
        if(!omitted)selection.actors[1]=f.replica.handle;
        SetFrames(selection,{copyEnemy,copyPlayer});
        Put(Address(selection)+0x3c0,Lineage{});
        const auto before=selection;auto expected=before;
        expected.actors[1]=f.replica.handle;
        if(modern)SetFrames(expected,frames);
        vr::Replay request{observer,scope,got,pair};request.preparedOpening=&selection;
        unsigned copies{};
        const auto stock=[&](void* args){
            ++copies;Require(std::memcmp(args,&expected,sizeof(expected))==0,"only local roles and the two original world poses reach the start");
            return action;
        };
        Require(!vr::SubmitSelected(request,&selection,[]{return false;},stock)&&!copies,"changed participants prevent construction");
        Require(vr::SubmitSelected(request,&selection,[]{return true;},stock)==action&&request.usedRunnerFrames==modern&&
                !vr::SubmitSelected(request,&selection,[]{return true;},stock)&&copies==1&&std::memcmp(&selection,&before,sizeof(before))==0,
                "one accepted construction with an untouched selection and no duplicate start");
        if(!omitted&&modern){
            auto parented=selection;Put(Address(parented)+0x60,3.f);
            vr::Replay fallback{observer,scope,got,pair};fallback.preparedOpening=&parented;
            Require(vr::SubmitSelected(fallback,&parented,[]{return true;},[&](void* args){Require(args==&parented,"preserve the connected local frame");return action;})==action&&
                    !fallback.usedRunnerFrames,"relative frame retains its local start");
            auto wrong=selection;wrong.actors[1]=f.physical.handle;
            vr::Replay redirected{observer,scope,got,pair};redirected.preparedOpening=&wrong;
            Require(!vr::SubmitSelected(redirected,&wrong,[]{return true;},stock)&&copies==1,"a local player's current fight cannot be retargeted");
        }
    }
    if(modern){
        auto bad=got;bad.partnerTarget=true;Require(!tx.Publish(scope,now,bad),"host proposals cannot carry physical swing inputs");
        bad=got;bad.ended=true;Require(!tx.Publish(scope,now,bad),"terminal updates cannot carry opening coordinates");
        bad=got;bad.contactFrames->secondary.rotation={};Require(!tx.Publish(scope,now,bad),"invalid rotations cannot enter the transport");
        auto strike=got;const vr::Action initial{action,opening,rootLineage,1},child{action+16,standalone::runner_swing::RunnerStrikeFor(opening),directionLineage,2};
        Require(vr::AdvanceOwner(got,initial,directionLineage,child,strike)&&!strike.contactFrames&&tx.Publish(scope,now+1,strike),
                "the observed strike follows the opening without inheriting its geometry");
        auto next=owner;++next.encounter;
        tx.Send(next,scope+1,now+2,sign,save);
        Require(!tx.SupportsRunnerOpeningFrames(scope+1),"a new encounter negotiates its own support");
    }
}
inline void Run(){
    for(bool ownerHost:{false,true})for(bool modern:{false,true}){
        Exchange(ownerHost,modern,Sample::Vestige);
        Exchange(ownerHost,modern,Sample::SeparateInputs);
        Exchange(ownerHost,modern,Sample::ShortRun);
    }
    std::puts("PASS r144 recorded runner opening frames on both observers");
}
}
