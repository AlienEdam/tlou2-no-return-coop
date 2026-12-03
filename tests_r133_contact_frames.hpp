#pragma once
#include "tests_r122_infected_start_frame.hpp"
#include "tests_infected_finisher_handoff.hpp"

namespace contact_frame_tests {
using namespace infected_start_frame_tests;
namespace pd=standalone::player_dodge;
namespace vr=standalone::victim_roots;
namespace guard=standalone::r20_off_guard;
using Frames=frame::ContactFrames;
struct Sample { Id name,hostEnemy; Frames frames; };
// The two original world-space inputs of each archived stock selection, in order.
inline constexpr Sample samples[]{
    {0xc8a90aa45c0dfcfcULL,58866,{{{-69.4807205f,.0438324213f,139.008377f},{0,.976717293f,0,.214530125f}},
                                 {{-69.6336975f,.195782185f,138.886108f},{0,.883221269f,0,.468956441f}}}},
    {0x12446500ea6dfb55ULL,58845,{{{-385.611816f,-13.8583593f,-53.5092354f},{0,-.617836773f,0,.786306143f}},
                                 {{-384.724304f,-13.8625164f,-53.5097923f},{0,-.738396943f,0,.674366236f}}}},
    {0xf707de4c571b35ccULL,58884,{{{-70.1231995f,.0480368584f,133.545563f},{0,.552577615f,0,.833461285f}},
                                 {{-70.1231995f,.0480368584f,133.545563f},{0,.552577615f,0,.833461285f}}}},
    {0x92e1c8d16420ffceULL,423213,{{{-395.736542f,-13.8591967f,-39.8216705f},{0,.996056557f,0,.0887175947f}},
                                  {{-395.736542f,-13.8591976f,-39.8216705f},{0,.996050417f,0,.0887888148f}}}}
};

inline void SetPose(std::uintptr_t at,const nr_enemy::Pose& p){
    Locator(at,p.position,0.f);Put(at+0x40,p.rotation);
}
inline void SetFrames(vr::OpeningAction& selection,const Frames& frames){
    const auto at=reinterpret_cast<std::uintptr_t>(&selection);
    SetPose(at+0x50,frames.primary);SetPose(at+0xa0,frames.secondary);
}
inline void SetInfected(Fixture& f){
    const auto table=f.image.base+guard::InfectedTable,slot=table+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
            "infected identity page");
    Put(slot,f.image.base+guard::OffGuardRva);Put(Address(f.enemy),table);
}

inline void Exchange(const Sample& sample,bool host,bool compatible,bool redirect=false){
    Fixture f;NativeLease native(f,!host);
    struct Restore { pd::Owner owner=pd::owner;bool observing=pd::observing;
        ~Restore(){pd::owner=owner;pd::observing=observing;} } restore;
    pd::ClearOwner();
    auto observer=native.link,owner=observer;owner.host=host;
    const Id scope=f.scope,now=owner.at;
    const Id local=host?sample.hostEnemy:sample.hostEnemy+10000,remote=host?sample.hostEnemy+10000:sample.hostEnemy;
    nr_enemy::View view{};view.key={owner.run,owner.encounter,1,standalone::runner_swing::Spawner,local,0};
    view.peerId=remote;view.paired=view.peerAlive=view.alive=true;
    const auto attacker=Address(f.physical.object),enemy=Address(f.enemy),instance=Address(f.action);
    Put(attacker+0xc0,Id{701});Put(enemy+0xc0,local);SetInfected(f);
    SetPose(attacker+0x100,sample.frames.primary);SetPose(enemy+0x100,sample.frames.secondary);
    const pd::Pair physical{view.key,remote,{f.physical.handle,701},{f.enemyHandle,local},attacker,enemy};
    vr::OpeningAction input{};input.definition=Address(f.definition);input.actors[0]=f.physical.handle;input.actors[1]=f.enemyHandle;
    f.definition[0]=sample.name;SetFrames(input,sample.frames);
    melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto expected=sign(bytes);return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());};
    const auto offer=[&](auto bytes){return tx.Receive(bytes,owner,scope,now,verify);};
    if(compatible)rx.Send<melee::PlayerCatalogue::IncludeContactFrames>(observer,scope,now,sign,offer,true);
    else rx.Send<melee::PlayerCatalogue::IncludeKnifeFinishHealth>(observer,scope,now,sign,offer,true);
    Require(tx.SupportsContactFrames(scope)==compatible&&tx.SupportsKnifeFinishHealth(scope),"independent old/new negotiation");
    unsigned starts{};
    const auto captured=pd::CommitOwner(&input,vr::ReadDescriptor(&input,true),owner,scope,[&]{
        ++starts;f.SetAction(sample.name,rootLineage);
        Put(instance+0x1108,f.physical.handle);Put(instance+0x1118,redirect?f.replica.handle:f.enemyHandle);
        // Stock owns its input once it begins. A later read of these slots would lose the originals.
        SetFrames(input,{});return instance;
    },[&]{return now;},[&](Id id){return id==local?view:nr_enemy::View{};},[&](const pd::Pair& p,Id){return p==physical;},tx);
    Require(captured==instance&&starts==1,"physical constructor completed exactly once");
    std::vector<std::uint8_t> packet;
    auto save=[&](auto data){packet.assign(data.begin(),data.end());return true;};
    tx.Send(owner,scope,now,sign,save);
    Require(!packet.empty(),"owner selection published");
    auto foreign=observer;++foreign.encounter;
    rx.Receive(packet,foreign,scope,now,verify);
    auto corrupt=packet;corrupt.back()^=1;rx.Receive(corrupt,observer,scope,now,verify);
    melee::Move got{};Require(!rx.Take(scope,now,got),"foreign or corrupt contact declined");
    rx.Receive(packet,observer,scope,now,verify);rx.Receive(packet,observer,scope,now,verify);
    Require(rx.Take(scope,now,got)&&got.name==sample.name&&got.hostId==sample.hostEnemy,"opposite seat received the same infected");
    const bool received=compatible&&!redirect;
    Require(got.contactFrames==(received?std::optional{sample.frames}:std::nullopt),"capture before stock, verify actors after stock");
    auto recycled=f.proof.action;++recycled.generation;
    Require(!pd::CommittedContact(physical,recycled,input.definition),"a recycled action with the same definition and actors cannot confirm placement");
    melee::Move repeat{};Require(!rx.Take(scope,now,repeat),"duplicate contact dropped");
    const auto receivedSize=124u+(got.startFrame?16u:0u)+(received?56u:0u);
    Require(packet.size()==receivedSize,"receiver-specific wire layout");
    const auto partner=f.actor;
    auto offset=sample.frames.primary;offset.position[0]+=.37f;offset.rotation={0,0,0,1};
    SetPose(partner+0x100,offset);
    vr::OpeningAction selected{};selected.definition=Address(f.definition);selected.actors[0]=f.replica.handle;selected.actors[1]=f.enemyHandle;
    SetFrames(selected,{offset,offset});
    pd::Replay play{};play.move=got;play.pair={view.key,remote,f.proof.player,{f.enemyHandle,local},partner,enemy};
    play.selectedOpening=&selected;
    const auto before=selected;auto expected=selected;
    if(received)SetFrames(expected,sample.frames);
    unsigned copies{};
    const auto stock=[&](void* p)->std::uintptr_t{
        ++copies;Require(std::memcmp(p,&expected,sizeof(expected))==0,"every stock byte matches the local selection with the two original inputs");
        Require((p!=&selected)==received,"only negotiated geometry needs private storage");return instance;
    };
    const auto result=pd::StartContact(play,&selected,[]{return true;},stock);
    Require(result==instance&&copies==1&&play.usedContactFrames==received&&std::memcmp(&before,&selected,sizeof(before))==0,
            "one local construction, original local selection untouched");
    if(!received)return;
    auto invalid=got;invalid.contactFrames->secondary.rotation.fill(0);
    Require(!melee::ValidContactFrames(invalid),"zero rotation declined");
    invalid=got;invalid.contactFrames->primary.position[0]=std::numeric_limits<float>::quiet_NaN();
    Require(!melee::ValidContactFrames(invalid),"non-finite position declined");
    vr::OpeningAction scratch{};
    auto pair=play.pair;pair.defender.handle.generation++;
    Require(!pd::CopyContactDescriptor(&selected,&selected,got,pair,attacker,scratch)&&
            !pd::CopyContactDescriptor(&selected,&input,got,play.pair,attacker,scratch)&&
            !pd::CopyContactDescriptor(&selected,&selected,got,play.pair,partner,scratch),"stale binding, nested selection, physical player protected");
    invalid=got;invalid.contactFrames->secondary.position[2]+=50;
    Require(!pd::CopyContactDescriptor(&selected,&selected,invalid,play.pair,attacker,scratch)&&
            std::memcmp(&before,&scratch,sizeof(before))==0,"both slots verified before either is changed");
    auto localParent=selected;Put(reinterpret_cast<std::uintptr_t>(&localParent)+0xa0+0x10,4.f);
    Require(!pd::CopyContactDescriptor(&localParent,&localParent,got,play.pair,attacker,scratch),"parented receiver frame declined");
    Require(!pd::StartContact(play,&selected,[]{return false;},stock)&&copies==1,"changed route cannot enter construction");
}
inline void Run(){
    for(const auto& sample:samples)for(bool host:{false,true})for(bool modern:{false,true})Exchange(sample,host,modern);
    Exchange(samples[0],false,true,true);
    auto tilted=samples[0];
    tilted.frames.primary.rotation={.5f,.5f,-.5f,.5f};tilted.frames.secondary.rotation={-.5f,.5f,.5f,.5f};
    Exchange(tilted,false,true);Exchange(tilted,true,true);
    std::puts("PASS r133 four recorded infected contact frame pairs through owner selection and observer construction, both roles");
}
}
