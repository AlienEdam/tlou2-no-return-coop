#pragma once
#include "../src/clicker_reaction_wire.hpp"

namespace r230_tests {
inline void Motion(){
    namespace en=standalone::enemies;
    using Action=standalone::runner_guest_position::Action;
    using Performer=en::ClickerPerformer;
    Check(en::ClickerNavigation(Action::Swing,true,Performer::Free)==Action::Chase&&
          en::ClickerNavigation(Action::Swing,true,Performer::Committed)==Action::Engaged&&
          en::ClickerNavigation(Action::Swing,true,Performer::Unknown)==Action::Unreadable&&
          en::ClickerNavigation(Action::Engaged,true,Performer::Free)==Action::Engaged&&
          en::ClickerNavigation(Action::Swing,false,Performer::Free)==Action::Engaged,"native ownership at a clicker selection");
    using namespace standalone::ordinary_locator;
    const Pose displayed{{-408.451935f,14.7019749f,-156.546799f,1},{0,0,0,1}};
    const Pose wire{{-408.254547f,14.7019749f,-156.578995f,1},{0,0,0,1}};
    const Pose stock{{-412.807831f,14.701972f,-155.9384f,1},{0,0,0,1}};
    constexpr unsigned at=213654375;
    const en::ClickerOpening solo{70,19,at};en::ClickerApproach path;
    Pose output{};
    Check(Metres(displayed,stock)>4.39f&&path.Draw(solo,displayed,wire,stock,9337,at,output)&&Metres(displayed,output)<.001f,
          "r229 frame 9337 starts the solo handoff at the previously evaluated rig");
    auto prior=output;
    for(unsigned i=1;i<=58;++i){
        auto next=stock;next.position[0]+=.003f*i;
        if(!path.Draw(solo,prior,wire,next,9337+i,at+16*i,output))output=next;
        Check(Metres(prior,output)<.20f,"the actual moving native start remains continuous between frames");
        prior=output;
    }
    Check(Metres(output,stock)<.18f&&!path.transfer.armed,"the NPC resumes its native navigation");
    en::ClickerApproach interrupted;
    Check(interrupted.Draw(solo,displayed,wire,stock,9337,at,output)&&
          !interrupted.Draw({},output,wire,stock,9338,at+16,output)&&
          !interrupted.Draw(solo,displayed,wire,stock,9339,at+32,output),"a physical pair or an unverified action releases immediately");
    en::ClickerApproach stale,rebound;auto relocated=wire;relocated.position[0]+=4;
    Check(!stale.Draw(solo,displayed,relocated,stock,9337,at,output)&&
          !rebound.Draw({solo.instance,20,at},displayed,wire,stock,9343,at+96,output),"host relocation and an old reused action cannot arm the transition");
}
inline void Wounds(){
    using namespace standalone;
    using namespace clicker_reaction;
    const hits::Scope scope{23001,23002,1,1};const hits::Target target{63,1,101,201};
    Witness first{416287019957668597ULL,100,125,10240,0,17,2,3,UINT32_MAX,.25f};first.copyNumber=1;
    encounter_join::Digest secret{};secret[0]=230;
    for(bool hostOrigin:{false,true}){
        const Key key{scope,target,1,hostOrigin};
        auto bytes=Encode(secret,key,first);Key decoded{};Witness sample{};
        Check(HostWire(bytes)==hostOrigin&&Decode(secret,bytes,decoded,sample)&&decoded==key,"signed witness identifies its shooter");
        bytes[1]=hostOrigin?'G':'H';Check(!Decode(secret,bytes,decoded,sample),"changing the direction invalidates the proof");
        auto owner=std::make_unique<Ledger>();auto remote=std::make_unique<Ledger>();
        clicker_reaction::Sample selection{99,51,71,first.symbol,100,3,2,true};
        owner->Wound(key,hostOrigin,87,17,99,selection,UINT32_MAX,103);
        unsigned sends{};
        const auto emit=[&](const Key& sent,const Witness& w){Check(sent==key,"wound identity");++sends;remote->Peer(sent,w,140);return true;};
        owner->Evaluate(scope,118,10239,[](const Row&,bool&){return std::optional<float>{0.f};});
        owner->Evaluate(scope,125,10240,[](const Row&,bool&,unsigned& stun){stun=2;return std::optional<float>{.25f};});
        owner->Pending(scope,126,emit,!hostOrigin);Check(sends==0,"another channel cannot drain this shooter");
        owner->Pending(scope,126,emit,hostOrigin);
        remote->Wound(key,!hostOrigin,91,24,105,{},UINT32_MAX,132);
        Check(!remote->CanStart(key,first.symbol,24),"an unsatisfied health receipt cannot start a clip");
        remote->Settled(key);remote->Peer(key,first,142);
        Check(remote->CanStart(key,first.symbol,24)&&!remote->CanStart(key,first.symbol,25),"both seats require the local victim generation");
        unsigned starts{};remote->Present(scope,145,[&](const Row& row){
            Check(row.Receiver()&&row.host!=hostOrigin&&row.peer.firstFrame==10240&&row.peer.nativeStun==2,"observer receives the owner's chosen clip");
            ++starts;auto p=row.playback;p.state=Presentation::Stock;return p;});
        owner->Evaluate(scope,150,10241,[](const Row&,bool&){return std::optional<float>{};});
        owner->Pending(scope,151,emit,hostOrigin);Check(sends==1,"missing read cannot publish an exit");
        owner->Evaluate(scope,190,10244,[](const Row&,bool&){return std::optional<float>{0.f};});
        owner->Pending(scope,191,emit,hostOrigin);remote->Peer(key,first,192);
        remote->Present(scope,193,[&](const Row& row){Check(row.peer.endTick==190&&row.peer.Stage()==3,"zero after evaluation ends the exact wound");
            auto p=row.playback;p.state=Presentation::Ended;return p;});
        Check(starts==1&&sends==2&&!remote->CanStart(key,first.symbol,24),"late starts and duplicate delivery cannot replay an ended wound");
    }
    auto receiver=std::make_unique<Ledger>();
    const Key guest{scope,target,6,false},host{scope,target,6,true},late{scope,target,5,false};
    receiver->Wound(guest,false,91,24,105,{},UINT32_MAX,110);
    receiver->Peer(host,first,125);receiver->Settled(host);receiver->Wound(host,false,91,24,105,{},UINT32_MAX,130);
    receiver->Wound(late,false,91,24,105,{},UINT32_MAX,135);
    Check(receiver->CanStart(host,first.symbol,24)&&!receiver->CanStart(guest,first.symbol,24),"equal opposite serials and a stale earlier wound do not collide");
    auto tx=std::make_unique<hits::Channel>(hits::Origin::Host);auto wrong=std::make_unique<hits::Channel>();
    tx->Pair(secret);tx->Link(scope,true,200,true,false);
    ledger.Wound(host,true,87,17,99,{99,51,71,first.symbol,100,3,2,true},UINT32_MAX,103);
    unsigned sent{};const auto capture=[&](hits::Bytes packet){Check(HostWire(packet)&&!wrong->Receive(packet,201),"host witness goes to the host-wound stream");++sent;};
    tx->Flush(200,capture);Check(sent==0,"legacy peer receives no host witness");
    tx->Link(scope,true,201,true,true);tx->Flush(201,capture);Check(sent==1,"negotiated host witness travels on the normal sender");
}
inline void HostContact(){
    namespace f=r41_wound_tests;
    using namespace standalone;
    auto host=std::make_unique<f::Fixture>(true);
    auto& channel=host->channel;
    const auto now=GetTickCount64();const auto body=host->bodies[0]->Address();
    const auto target=f::Target(0);
    infected_archetype::registry.Begin(230);infected_archetype::registry.Observe(230,target.spawner,encounter_start::Sid("infected-clicker"));
    channel.Link(f::room,true,now,true,true);host->Set(0,150);
    guest_combat::WeaponAttack event{};
    event.Put(0,f::image+guest_combat::HitEvent);event.Put(8,host->player.handle);
    event.Put(0x18,0u);event.Put(0x20,f::pistol);event.Put(0x40,52.f);
    auto lookup=[&](guest_combat::Actor shooter,guest_combat::Actor victim,hits::Time tick){
        r15_host_audio::Action a{};a.link={f::room.hostBoot,f::room.guestBoot,f::room.run,f::room.encounter,tick,true,true,true};
        a.key=host->rows[0].key;a.peer=host->rows[0].peerId;a.player=shooter;a.victim=victim;return a;
    };
    const auto valid=[&](const r15_host_audio::Action& a,hits::Time,bool){
        return a.key==host->rows[0].key&&a.player.Matches(host->player.Address())&&a.victim.Matches(body);
    };
    unsigned originalCalls{};
    auto response=[&](void*,void*){
        auto* sample=clicker_reaction::observing.Get();
        Check(sample&&sample->body==body&&sample->fiber==reinterpret_cast<std::uintptr_t>(GetCurrentFiber()),"physical P1 contact scopes the native selector");
        sample->controller=11;sample->descriptor=22;sample->symbol=416287019957668597ULL;
        sample->onset=now;sample->index=2;sample->candidates=3;sample->committed=true;
        ++originalCalls;host->Set(0,99);return std::uint8_t{73};
    };
    auto nested=[&](void* e,void* v){return r15_host_audio::Track(e,v,now,true,f::image,host->player.handle,lookup,valid,channel,response);};
    auto* e=event.data.data();auto* v=reinterpret_cast<void*>(body);
    Check(r15_host_audio::Track(e,v,now,false,f::image,host->player.handle,lookup,valid,channel,nested)==73&&
          originalCalls==1&&host->Value(0)==99&&channel.queued==1&&!clicker_reaction::observing.Get(),"one original nested P1 hit debits 150 to 99 once");
    const auto finished=GetTickCount64();channel.Link(f::room,true,finished,true,true);
    clicker_reaction::ledger.Evaluate(f::room,finished+1,33,[](const clicker_reaction::Row&,bool&){return std::optional<float>{.2f};});
    const std::string_view label="Standalone-r41-host-enemy-hit";
    const auto secret=ej::Hmac(f::PairKey(),{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
    unsigned wounds{},reactions{};
    channel.Flush(finished+2,[&](hits::Bytes message){
        if(clicker_reaction::HostWire(message)){
            clicker_reaction::Key k{};clicker_reaction::Witness w{};
            Check(clicker_reaction::Decode(secret,message,k,w)&&k==clicker_reaction::Key{f::room,target,1,true}&&w.firstFrame==33,
                  "reaction refers to the measured numbered host wound");++reactions;
        }else{
            hits::Event hit{};hits::Kind kind{};unsigned age{};
            Check(hits::Decode(secret,message,kind,hit,age)&&hit.target==target&&hit.serial==1&&hit.health.before==150&&hit.health.after==99,
                  "unchanged host-wound packet travels with the reaction");++wounds;
        }
    });
    Check(wounds==1&&reactions==1,"one measured wound and its own reaction leave the host");
    clicker_reaction::Sample replay{};replay.body=body;replay.fiber=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());
    event.Put(8,host->replica.handle);clicker_reaction::observing.Set(&replay);
    {
        guest_combat::ScopedDebit debit(host->Hp(0));
        r15_host_audio::Track(e,v,now,true,f::image,host->player.handle,lookup,valid,channel,[&](void*,void*){
            Check(clicker_reaction::observing.Get()==&replay,"P2's signed replay retains its original witness on P1");return std::uint8_t{0};});
    }
    clicker_reaction::observing.Set(nullptr);ArchivedArchetypes();
}
inline void Run(){
    Motion();Wounds();HostContact();
    std::cout<<"PASS r230 clicker solo approach and both directions of measured wound presentation\n";
}
}
