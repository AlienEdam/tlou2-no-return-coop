#pragma once
#include "contextual_dodge_motion.hpp"

namespace finisher_clock_tests {
using namespace contextual_dodge_motion_tests;
namespace pd=standalone::player_dodge;
namespace guard=standalone::r20_off_guard;
constexpr std::array<Id,4> stages{0x4ba5d76b82936261,0x2c0a2ff8720949a9,0x41a9f013d67e521c,0x06d9d406d8847314};

struct Fight {
    Fixture f;
    nr_enemy::Link link;
    nr_enemy::View row{};
    pd::Pair pair{};
    std::array<std::uintptr_t,0xe98/8> table{};
    std::array<decltype(f.action),4> actions{};
    Id start=10000,scope{};
    static std::uintptr_t __fastcall Get(std::uintptr_t player){
        std::uintptr_t out{};mem::Read(player+0x218,out);return out;
    }
    Fight(bool host,Id version):link(r42_root_tests::Link(host,10000)),scope(version){
        link.at=start;
        // This test actor has the physical seat on this machine.
        Put(mem::game+0x41227b0,f.replica.handle);Put(mem::game+0x41227c0,f.physical.handle);
        const auto mob=Address(f.enemy),type=f.image.base+guard::InfectedTable,slot=type+guard::OffGuardSlot;
        Require(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"infected class slot");
        Put(slot,f.image.base+guard::OffGuardRva);Put(mob,type);
        table[0xe90/8]=reinterpret_cast<std::uintptr_t>(&Get);Put(f.actor,Address(table));
        standalone::melee_getter::testGetter=reinterpret_cast<std::uintptr_t>(&Get);
        const Id local=host?28667:54788;
        Put(mob+0xc0,local);
        row.key={link.run,link.encounter,3,127,local,0};
        row.paired=row.alive=row.peerAlive=true;row.peerId=host?54788:28667;
        pair={row.key,row.peerId,f.proof.player,{f.enemyHandle,local},f.actor,mob};
        pd::ClearOwner();
    }
    ~Fight(){pd::ClearOwner();standalone::melee_getter::testGetter=0;}
    pd::Action Stage(unsigned index,Id at,melee::Messages& tx){
        const Lineage lineage{1337,index,9};
        f.SetAction(stages[index],lineage);
        actions[index]=f.action;
        auto live=f.proof.action;live.instance=Address(actions[index]);
        Put(live.instance+0x1108,pair.attacker.handle);Put(live.instance+0x1118,pair.defender.handle);
        Put(f.actor+0x218,live.instance);link.at=at;
        pd::ObserveCommittedOwner(link,scope,at,pair,row,live,lineage,tx);
        Require(pd::owner.move.episode&&pd::owner.move.phase.index==index&&pd::owner.move.name==stages[index],"game selection reached owner stream");
        return live;
    }
    void SetCurrent(std::uintptr_t value){Put(f.actor+0x218,value);}
};

struct Exchange {
    melee::Messages rx{melee::Stream::PlayerDodges};
    std::vector<melee::Move> received;
    static auto Sign(join_flow::Span bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);}
    static bool Verify(join_flow::Span bytes,join_flow::Span tag){
        const auto expected=Sign(bytes);return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());
    }
    void Transfer(melee::Messages& tx,const nr_enemy::Link& owner,Id scope,Id now){
        auto copy=owner;copy.host=!copy.host;
        auto sendMove=[&](auto wire){
            Require(rx.Receive(wire,copy,scope,now,Verify)&&rx.Receive(wire,copy,scope,now,Verify),"duplicate authenticated input");
            return true;
        };
        auto sendAck=[&](auto ack){return tx.Receive(ack,owner,scope,now,Verify);};
        tx.Send(owner,scope,now,Sign,sendMove);
        rx.Send(copy,scope,now,Sign,sendAck);
        melee::Move event;
        if(rx.Take(scope,now,event))received.push_back(event);
        Require(!rx.Take(scope,now,event),"duplicate finisher stage");
    }
};

// r121 supplied these four stages, two local start times and both roster deaths.
// The action schedule after death is controlled because r121 omitted its controller.
template<class Poll,class Transfer>
std::array<Id,2> Scenario(bool host,Id scope,melee::Messages& tx,Poll poll,Transfer transfer,
                          bool transient=true,bool earlyRelease=false){
    Fight fight(host,scope);
    const Id offsets[]={0,0,host?94ull:63ull,host?562ull:531ull};
    pd::Action final{};
    for(unsigned i=0;i<stages.size();++i){
        // Two distinct stages can be selected on the same native tick.
        final=fight.Stage(i,fight.start+offsets[i],tx);
        transfer(fight.link,scope,fight.start+offsets[i]);
    }
    const Id phase=offsets[3],death=phase+219,release=earlyRelease?death:phase+1000;
    fight.row.alive=false;fight.row.killed=true;
    Id dispatched{};
    auto sample=[&](Id elapsed,std::uintptr_t action){
        fight.SetCurrent(action);fight.link.at=fight.start+elapsed;
        if(pd::observing){
            poll(fight,fight.start+elapsed,tx);
            if(!pd::observing)dispatched=elapsed;
        }
        transfer(fight.link,scope,fight.start+elapsed);
    };
    if(!earlyRelease){
        sample(death,final.instance);
        if(transient){sample(death+16,0);sample(death+95,final.instance);}
        // The native character may leave its old world address while keeping its handle.
        auto relocated=fight.f.replica.object;
        const auto player=Address(relocated);
        fight.f.replica.slot[1]=player;
        Put(player+0x218,final.instance);
        fight.link.at=fight.start+phase+906;
        if(pd::observing)poll(fight,fight.link.at,tx);
        transfer(fight.link,scope,fight.link.at);
        fight.f.replica.slot[1]=fight.f.actor;
    }
    sample(release,0);sample(release+99,0);sample(release+100,0);sample(release+140,0);
    return {release,dispatched};
}

inline void Run(){
    static Id scope=543200;
    for(bool host:{false,true})for(bool early:{false,true}){
        Exchange wire;
        auto& tx=melee::playerDodges;
        const auto times=Scenario(host,++scope,tx,[](Fight& f,Id now,melee::Messages&){
            Require(pd::owner.finisherClock.tracked,"normal committed infected final enrolled the native owner clock");
            pd::PollOwner(nullptr,f.link,f.scope,now);
        },[&](const auto& link,Id version,Id now){wire.Transfer(tx,link,version,now);},true,early);
        Require(wire.received.size()==5&&wire.received.back().ended&&wire.received.back().playedMs==times[0]&&
                times[1]==times[0]+100,"one signed END refers to the first missing action frame, including genuine short plays");
    }
    using State=pd::FinisherController;
    pd::FinisherClock clock{true};
    Require(!clock.ReleaseAt(State::MissingActor,100,300)&&!clock.ReleaseAt(State::MissingActor,100,549)&&
            !clock.ReleaseAt(State::MissingActor,100,550)&&!clock.ReleaseAt(State::MissingActor,100,649)&&
            clock.ReleaseAt(State::MissingActor,100,650)==550,"250 ms rebind window followed by 100 ms release confirmation");
    clock={true};
    Require(!clock.ReleaseAt(State::MissingActor,100,300)&&!clock.ReleaseAt(State::Playing,100,548)&&
            !clock.ReleaseAt(State::LeftAction,100,600)&&!clock.ReleaseAt(State::Playing,100,699)&&
            !clock.ReleaseAt(State::Playing,100,15099)&&clock.ReleaseAt(State::Playing,100,15100)==15100,"recovered native action cancels a pending end and respects the 15 second tracking limit");
    Fight f(true,++scope);melee::Messages tx(melee::Stream::PlayerDodges);
    for(unsigned i=0;i<4;++i)f.Stage(i,f.start+i*20,tx);
    auto seen=pd::owner;
    const auto original=seen.last;
    Require(pd::ReadFinisherController(seen)==State::Playing,"retained physical action runs");
    f.f.enemySlot[1]=0;
    Require(pd::ReadFinisherController(seen)==State::Playing,"retired victim cannot end the physical animation");
    f.SetCurrent(Address(f.f.childAction));Put(Address(f.f.childAction)+0x94,17u);Put(Address(f.f.childAction)+0xd18,seen.root.lineage.id);
    Require(pd::ReadFinisherController(seen)==State::Playing,"same native chain on a later allocation");
    Put(Address(f.f.childAction)+0xd18,Id{99});
    Require(pd::ReadFinisherController(seen)==State::LeftAction,"unrelated native chain");
    f.SetCurrent(original.instance);Put(original.instance+0x94,original.generation+1);
    Require(pd::ReadFinisherController(seen)==State::LeftAction,"reused final action address");
    Put(mem::game+0x41227b0,f.f.physical.handle);
    Require(pd::ReadFinisherController(seen)==State::MissingActor,"different physical seat cannot extend the episode");
    std::cout<<"PASS r137 infected finisher owner action, two death orders, relocation and confirmed END on both roles\n";
}
}
