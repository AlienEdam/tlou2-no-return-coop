#pragma once
#include "../src/stunned_runner_prompt.hpp"
#include "enemy_evaluation.hpp"
#include "clicker_continuation.hpp"
#include "awareness.hpp"

namespace stunned_runner_prompt_tests {
namespace g=standalone::stunned_runner_prompt;
namespace f=r21_enemy_evaluation_fixture;
namespace off=standalone::r20_off_guard;
using g::Id;
extern "C" int NrTestStunnedPrompt(std::uintptr_t,std::uintptr_t,Id,Id,const g::StockCandidate* =nullptr,unsigned=0);
extern "C" void NrTestStunnedPromptStock();
extern "C" void NrTestStunnedPromptSkip();
inline nr_enemy::View row{};
inline bool remap{};
inline unsigned reads{};
inline g::Route __fastcall FixtureCheck(std::uintptr_t controller,std::uintptr_t target,Id grab,Id strike,const g::StockCandidate*,unsigned){
    return g::Guard(controller,target,grab,strike,[](Id id){
        auto current=row;++reads;
        if(id!=row.key.id)return nr_enemy::View{};
        if(remap&&reads==2)++current.peerId;
        SetLastError(913);
        return current;
    })?g::Route::SkipPartner:g::Route::Stock;
}
using Pair=r15_awareness_fixture::EngagementPair;
inline Pair* clickerPair{};
inline bool changeSlot{};
inline g::Route __fastcall ClickerCheck(Id controller,Id target,Id grab,Id strike,const g::StockCandidate* selected,unsigned nativeOrFact){
    const auto link=Pair::Link(false,GetTickCount64());
    const bool add=g::PhysicalClickerChoice(controller,target,grab,strike,selected,nativeOrFact!=0,link,Pair::GuestScope,
        clickerPair->p2.authority,[](Id){return row;},[](unsigned){
            auto view=row;if(changeSlot)++view.peerId;return view;
        });
    return add?g::Route::AddStrike:g::Route::Stock;
}
inline void Clicker(f::State& actors,Id local,Id partner,Id body){
    using standalone::enemy_stun::Stun;
    constexpr Id spawner=8646814886783720135ull;
    const auto initial=row;
    const auto noted=standalone::guest_combat::Identify(body);
    const auto room=standalone::enemy_stun::SubjectOf({},Pair::Link(false,GetTickCount64()));
    auto subject=room;subject.target={spawner,123,noted.id,0};subject.generation=noted.handle.generation;
    auto& transitions=standalone::enemy_stun::journal;
    transitions.Put(subject,"guest-stun-readback",0,0,0,0,0,noted);
    auto other=room;++other.run;
    Check(!g::UnboundPress(other,actors.host.address),"a different run cannot supply an unbound press");
    standalone::tw_player_root_commit::Frame playerBefore{},enemyBefore{},frame{};
    Check(g::mem::Read(actors.host.address+0x100,playerBefore)&&g::mem::Read(body+0x100,enemyBefore),"read fixture frames");
    frame.parent.pose.v[7]=1.f;frame.local.v[7]=1.f;
    f::Store(actors.host.address+0x100,frame);
    frame.local.v[0]=1.14f;f::Store(body+0x100,frame);
    const auto originalReader=standalone::animation::fixtureBoundPose;
    standalone::animation::fixtureBoundPose=[](void* bound,native_join::Body* out)->void*{
        standalone::tw_player_root_commit::Frame input{};
        if(!g::mem::Read(reinterpret_cast<Id>(bound),input))return nullptr;
        *out=input.local;
        if(input.parent.handle==1){out->v[0]+=5.f;out->v[3]=2.f;}
        return input.parent.handle<=1?out:nullptr;
    };
    const auto sample=g::UnboundPress(room,actors.host.address);
    Check(sample&&sample->measured&&sample->player.v[0]==0&&sample->enemy.v[0]==1.14f,"roots measured on the physical press");
    frame.parent.handle=1;f::Store(body+0x100,frame);
    const auto parented=g::UnboundPress(room,actors.host.address);
    Check(parented&&parented->measured&&std::abs(parented->enemy.v[0]-6.14f)<.001f&&parented->enemy.v[3]==1.f,
          "parented press uses the composed world pose and normalized position lane");
    frame.parent.handle=2;f::Store(body+0x100,frame);
    const auto unavailable=g::UnboundPress(room,actors.host.address);
    Check(unavailable&&!unavailable->measured,"failed world read leaves press geometry unavailable");
    standalone::animation::fixtureBoundPose=originalReader;
    f::Store(actors.host.address+0x100,playerBefore);f::Store(body+0x100,enemyBefore);
    Check(sample&&sample->subject==subject,"an empty physical selection retains the independently observed target");
    standalone::clicker_strike_choice::Journal journal;
    journal.Press(room,1,local,GetTickCount64(),2,false,sample);
    Check(journal.Json().find("\"lastGuestStunReadback\"")!=std::string::npos,"readback is attached to the unbound press");
    transitions.Put(subject,"guest-clear-readback");
    Check(!g::UnboundPress(room,actors.host.address),"cleared stun is never attached to a later press");
    auto pair=std::make_unique<Pair>();clickerPair=pair.get();
    const auto actor=standalone::guest_combat::Identify(body);
    // r426 host wounds 27 and 29 both lost their body address within the same handle generation.
    const auto movedBody=actors.other.address;
    const auto savedOther=standalone::guest_combat::Identify(movedBody);
    const auto slot=actor.handle.slot;
    f::Store(movedBody+0x80,slot);f::Store(movedBody+0x94,actor.handle.generation);
    f::Store(movedBody+0xc0,actor.id);f::Store(slot+8,movedBody);
    using standalone::bystander::native::CurrentWoundBody;
    Check(!actor.Matches(body)&&CurrentWoundBody(actor)==movedBody,"observer follows relocation through the same live wound handle");
    f::Store(movedBody+0x94,actor.handle.generation+1);
    Check(!CurrentWoundBody(actor),"a recycled wound generation cannot continue the layer");
    f::Store(movedBody+0x94,actor.handle.generation);f::Store(movedBody+0xc0,savedOther.id);
    Check(!CurrentWoundBody(actor),"another entity on the same handle cannot continue the layer");
    f::Store(slot+8,body);f::Store(movedBody+0x80,savedOther.handle.slot);
    f::Store(movedBody+0x94,savedOther.handle.generation);
    Check(CurrentWoundBody(actor)==body,"restored wound fixture");
    const auto first=standalone::guest_combat::Identify(actors.host.address),second=standalone::guest_combat::Identify(actors.partner.address);
    pair->guest={{spawner,17821509623394298461ull,actor.id,1},25,standalone::r20_awareness::Identity(actor),
        standalone::r20_awareness::Identity(first),standalone::r20_awareness::Identity(second)};
    pair->host.target=pair->guest.target;pair->host.npc.id=pair->host.target.hostId;
    row.key={3,4,25,spawner,actor.id,1};row.peerId=pair->host.npc.id;row.slot=Pair::GuestSlot;
    row.alive=row.peerAlive=row.paired=true;row.health=6;
    const auto oldScope=standalone::enemies::scopeVersion.exchange(Pair::GuestScope);
    const bool oldWorld=standalone::enemies::worldActive.exchange(true);
    const auto saved=g::NrStunnedPromptCheck;g::NrStunnedPromptCheck=&ClickerCheck;
    const Id now=GetTickCount64();
    pair->p1.authority.ObserveHost(Pair::Link(true,Pair::H),Pair::HostScope,Pair::HostSlot,pair->host,Pair::H,false,{},0,Stun::Active);
    pair->Read(now);pair->Round(Pair::H,now);
    // Host and guest can allocate different local IDs for the same occurrence.
    standalone::clicker_strike_search::Press probe{};
    probe.hostId=actor.id;probe.guestId=row.peerId;
    Check(probe.LocalEnemy()==row.peerId,"guest fit trace identifies the guest NPC");
    probe.host=true;Check(probe.LocalEnemy()==actor.id,"host fit trace identifies the host NPC");
    const bool previousTrace=standalone::clicker_strike_search::enabled;
    standalone::clicker_strike_search::enabled=true;
    const g::StockCandidate hostCandidate{actors.npc.Target(),0x10};
    Check(!g::PhysicalClickerChoice(local,body,0,g::StrikeLabel,&hostCandidate,true,Pair::Link(true,now),
        Pair::GuestScope,pair->p1.authority,[](Id){return row;},[](unsigned){return row;}),
        "host observation returns the original stock strike decision");
    const auto hostHistory=standalone::clicker_strike_choice::journal.Json();
    const auto hostSubject=std::string("\"hostId\":")+std::to_string(actor.id)+",\"guestId\":"+std::to_string(row.peerId);
    Check(hostHistory.find(hostSubject)!=std::string::npos,"host presenter retains both seat-local IDs");
    standalone::clicker_strike_search::enabled=previousTrace;
    auto chosen=actors.npc.Target();
    const auto show=[&](Id controller,Id grab,Id strike,std::uint8_t options,unsigned nativeOrFact){
        const g::StockCandidate found{chosen,options};
        return NrTestStunnedPrompt(controller,body,grab,strike,&found,nativeOrFact);
    };
    Check(show(local,0,0,0x10,0)==1,"a bind without the host stun keeps the stock result");
    pair->Round(Pair::H+1,now+1);
    // Retail 0xed0489..0xed04aa: bit 0x10 admits a strike when native stun is active.
    // All other candidate flags and the ordinary physical input are stock-owned.
    Check(show(local,0,0,0x10,0)==3,"the physical stock tail receives the retail strike label from the authenticated host stun");
    Check(show(local,0,0,0x08,0)==1&&show(partner,0,0,0x10,0)==1&&show(local,g::GrabLabel,g::StrikeLabel,0x14,1)==1,
          "missing retail option, partner and existing stock strike keep their labels");
    chosen=actors.partner.Target();
    Check(show(local,0,0,0x10,0)==1,"a queued clicker cannot borrow a different candidate's strike option");
    chosen=actors.npc.Target();++chosen.generation;
    Check(show(local,0,0,0x10,0)==1,"a recycled candidate cannot supply an option to the cached clicker");
    chosen=actors.npc.Target();
    changeSlot=true;Check(show(local,0,0,0x10,0)==1,"a remapped roster cannot authorize the label");changeSlot=false;
    auto stale=actors.npc.Target();++stale.generation;f::Store(local+0x1530,stale);
    Check(show(local,0,0,0x10,0)==1,"recycled controller target keeps stock input");
    f::Store(local+0x1530,actors.npc.Target());
    auto moved=pair->guest;++moved.npc.generation;
    Check(!pair->p2.authority.ReadGuestState(Pair::Link(false,now+2),Pair::GuestScope,moved,now+2)&&
          !pair->p2.authority.ReadGuestState(Pair::Link(false,now+1000),Pair::GuestScope,pair->guest,now+1000),
          "stun proof expires and is bound to the two local generations");
    pair->p1.authority.UpdateHostStun(Pair::Link(true,Pair::H+2),Pair::HostScope,Pair::HostSlot,pair->host,Pair::H+2,Stun::Clear);
    pair->Deliver(pair->Send(true,Pair::H+2),false,now+2);
    Check(show(local,0,0,0x10,0)==1,"the owner's clear removes the extra choice");
    g::NrStunnedPromptCheck=saved;standalone::enemies::worldActive=oldWorld;standalone::enemies::scopeVersion=oldScope;
    row=initial;clickerPair=nullptr;
    std::puts("PASS r325 authenticated clicker stun reaches the physical retail strike label with stale and mismatched controls");
}
inline void Exercise(f::State& actors){
    const auto base=g::mem::game;
    const auto slot=base+off::InfectedTable+off::OffGuardSlot;
    Check(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
          "fixture supplies the stock infected predicate slot");
    f::Store(slot,base+off::OffGuardRva);
    const auto oldCheck=g::NrStunnedPromptCheck;const auto oldStock=g::NrStunnedPromptStock;const auto oldSkip=g::NrStunnedPromptSkip;
    g::NrStunnedPromptCheck=&FixtureCheck;
    g::NrStunnedPromptStock=reinterpret_cast<void*>(&NrTestStunnedPromptStock);
    g::NrStunnedPromptSkip=reinterpret_cast<void*>(&NrTestStunnedPromptSkip);
    alignas(16) std::array<std::uint8_t,0x15c0> remote{},physical{};
    const auto ctrl=reinterpret_cast<std::uintptr_t>(remote.data()),local=reinterpret_cast<std::uintptr_t>(physical.data());
    const auto enemy=actors.npc.address;
    std::uintptr_t npcType{},remoteController{},hostController{};
    Check(g::mem::Read(enemy,npcType)&&g::mem::Read(actors.partner.address+0x3108,remoteController)&&
          g::mem::Read(actors.host.address+0x3108,hostController),"fixture saves both controllers and the original target type");
    const auto type=base+standalone::tw_player_paired::ControllerTable;
    f::Store(ctrl,type);f::Store(local,type);f::Store(enemy,base+off::InfectedTable);
    f::Store(ctrl+0x118,actors.partner.address);f::Store(local+0x118,actors.host.address);
    f::Store(actors.partner.address+0x3108,ctrl);f::Store(actors.host.address+0x3108,local);
    f::Store(ctrl+0x1530,actors.npc.Target());f::Store(local+0x1530,actors.npc.Target());
    const bool practice=native_join::practiceProfile;native_join::practiceProfile=false;
    row={};row.key={2,5,4,standalone::runner_swing::Spawner,actors.npc.id,2};row.peerId=77;
    row.paired=row.alive=row.peerAlive=true;row.health=6;
    const auto ask=[&](std::uintptr_t which,std::uintptr_t target,Id grab,Id strike,bool partner,std::uint16_t pending=0x101){
        f::Store(which+0x15a3,pending);reads=0;
        const auto skipped=g::skipped.load(),dropped=g::discarded.load();
        SetLastError(512);
        const auto result=NrTestStunnedPrompt(which,target,grab,strike);
        const auto error=GetLastError();
        std::uint16_t after{};
        Check(result==(partner?2:1)&&error==512&&g::mem::Read(which+0x15a3,after)&&after==(partner?0:pending),
              "the actual register adapter selects the exact stock or quiet tail and preserves the input owner");
        const unsigned count=partner?(unsigned((pending&255)!=0)+unsigned((pending>>8)!=0)):0;
        Check(g::skipped.load()==skipped+unsigned(partner)&&g::discarded.load()==dropped+count,
              "journal reports only verified partner choices and queued inputs");
    };
    Clicker(actors,local,ctrl,enemy);
    clicker_continuation_tests::Run(actors);
    const auto dual=[&](bool skip){ask(ctrl,enemy,g::GrabLabel,g::StrikeLabel,skip);};
    const auto savedHost=standalone::guest_combat::activeHost.load(),savedGuest=standalone::guest_combat::activeGuest.load();
    for(bool host:{true,false}){
        standalone::guest_combat::activeHost=host;standalone::guest_combat::activeGuest=!host;
        ask(local,enemy,g::GrabLabel,g::StrikeLabel,false);
        dual(true);
        ask(ctrl,enemy,g::GrabLabel,g::StrikeLabel,true,0);
        ask(ctrl,enemy,g::GrabLabel,g::StrikeLabel,true,0x100);
        ask(local,enemy,g::GrabLabel,g::StrikeLabel,false);
    }
    standalone::guest_combat::activeHost=savedHost;standalone::guest_combat::activeGuest=savedGuest;
    ask(ctrl,enemy,g::GrabLabel,0,false);ask(ctrl,enemy,0,g::StrikeLabel,false);
    ask(ctrl,enemy,g::StrikeLabel,g::GrabLabel,false);
    ask(ctrl,actors.host.address,g::GrabLabel,g::StrikeLabel,false);
    auto stale=actors.npc.Target();++stale.generation;f::Store(ctrl+0x1530,stale);dual(false);
    f::Store(ctrl+0x1530,actors.npc.Target());f::Store(enemy,type);dual(false);f::Store(enemy,base+off::InfectedTable);
    f::Store(actors.partner.address+0x3108,local);dual(false);f::Store(actors.partner.address+0x3108,ctrl);
    ++row.key.spawner;dual(false);--row.key.spawner;
    row.friendly=true;dual(false);row.friendly=false;row.alive=false;dual(false);row.alive=true;
    row.paired=false;dual(false);row.paired=true;remap=true;dual(false);remap=false;
    native_join::practiceProfile=true;dual(false);native_join::practiceProfile=practice;
    f::Store(enemy,npcType);f::Store(actors.partner.address+0x3108,remoteController);f::Store(actors.host.address+0x3108,hostController);
    g::NrStunnedPromptCheck=oldCheck;g::NrStunnedPromptStock=oldStock;g::NrStunnedPromptSkip=oldSkip;
}
inline void Run(){
    f::NativeBoundary(&Exercise);
    std::puts("PASS r177 stunned runner grab and strike HUD and input follow the requesting player");
}
}
