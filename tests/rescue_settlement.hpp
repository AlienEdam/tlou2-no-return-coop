#pragma once
#include "../src/grapple_rescue_native.hpp"
namespace rescue_settlement_tests {
namespace g=standalone::grapple_rescue;
namespace f=r21_enemy_evaluation_fixture;
namespace bite=standalone::deadly_bite;
using g::Id;
constexpr Id tick=63806031,hit=63808218,scope=10;
constexpr Id runner=8419395286976064213ULL,spawner=8410816843716098218ULL;
constexpr Id move=5996787383996192422ULL,token=151479201597893ULL;
inline g::Message Sample(unsigned index){
    constexpr unsigned seq[]{68,70,71,73},age[]{0,0,32,16};
    constexpr Id at[]{tick,63806093,63806140,63806187};
    constexpr float phase[][3]{{0,0,0},{.019796034f,.027219545f,.017655922f},
        {.031889051f,.043847445f,.028441586f},{.043720573f,.060115788f,.038994022f}};
    g::Message m{};m.id={{{spawner,runner,runner,2},token,g::Variant::Open,false},1};
    m.sequence=seq[index];m.received=at[index];m.age=age[index];m.hostDecision=true;
    m.family=g::Family::Fists;m.step=index==3?g::Step::Released:g::Step::Phase;m.placement=true;
    const auto& clips=m.id.grab.Stock(m.family).clips;
    Check(clips==std::array<Id,3>{446043620421317055ULL,12460404504987443853ULL,3917537575198435469ULL},"recorded signed tracks");
    for(unsigned i=0;i<3;++i){
        auto& d=m.draws[i];d.clip=clips[i];d.phase=phase[index][i];
        d.world.position[3]=1;d.world.rotation={0,0,0,1};
    }
    nr_enemy::Link link{18213820459703671896ULL,5403923569675076861ULL,1,1,m.received,true,true,true};
    const auto bytes=g::Encode(link,m,m.age);link.host=false;
    g::Message received{};
    Check(g::Decode(bytes,link,received)&&received.id==m.id&&received.draws==m.draws,"host save wire roundtrip");
    received.received=m.received;return received;
}
inline void Boundary(f::State& state){
    auto& v=state.host;auto& helper=state.partner;auto& e=state.npc;
    const auto set=[](f::Body& body,unsigned generation,Id id){
        body.gen=generation;body.id=id;
        f::Store(body.address+0x94,generation);f::Store(body.address+0xc0,id);
    };
    const auto helperGen=helper.gen,enemyGen=e.gen;const Id enemyId=e.id;
    set(helper,13774,helper.id);set(e,27510,runner);
    f::Store(f::mem::game+0x41227c0,helper.Seat());
    g::Cast c{};c.body={helper.address,v.address,e.address};
    for(unsigned i=0;i<3;++i)c.actor[i]=standalone::guest_combat::Identify(c.body[i]);
    Check(c.Bound(true),"physical fixture has original three actors");
    std::array<Id,600> slots{};const auto action=reinterpret_cast<Id>(slots.data());
    f::Store(action+0x1108,c.actor[2].handle);f::Store(action+0x1118,c.actor[1].handle);
    g::HeldObserver initial{};initial.scope=scope;initial.cast=c;initial.grab=Sample(0).id.grab;
    initial.hold={action,move,{45,2,1},35269};initial.enemyGeneration=35269;
    Check(g::HoldGenerations(initial.hold.generation,initial.enemyGeneration)==token,"recorded hold token");
    const std::array<f::Body*,3> moved{&helper,&v,&e};
    auto bodies=std::make_unique<std::array<std::array<Id,0x5300/8>,3>>();
    const auto relocate=[&](unsigned i){
        auto& b=*moved[i];auto& dest=(*bodies)[i];
        std::memcpy(dest.data(),b.data.data(),b.data.size());
        c.body[i]=b.canonical[1]=b.seatAlias[1]=b.targetAlias[1]=reinterpret_cast<Id>(dest.data());
        Check(c.Bound(true),"same handles after relocation");
    };
    relocate(0);relocate(2);
    // The same runner moved twice more before the first signed save.
    const auto extra=std::make_unique<std::array<std::array<Id,0x5300/8>,2>>();
    for(auto& storage:*extra){
        std::memcpy(storage.data(),e.data.data(),e.data.size());
        c.body[2]=e.canonical[1]=e.seatAlias[1]=e.targetAlias[1]=reinterpret_cast<Id>(storage.data());
        Check(c.Bound(true),"runner moved again with same handle");
    }
    auto p=initial;auto physical=initial.hold,enemy=physical;
    unsigned calls{},failures{},reads{};bool clear=true,missing=false,route=true,swap=false;
    const auto apply=[&](g::Message m,Id now=0,Id room=scope){
        const auto resolve=[&](const char** why){if(missing)*why="scene grabber unresolved";return missing?g::Cast{}:c;};
        const auto read=[&](const g::Actor& who,Id body)->std::optional<g::Action>{
            Check(who.Matches(body),"read refreshed body");
            if(swap&&++reads==3)++physical.generation;
            return who==c.actor[1]?physical:enemy;
        };
        const auto abort=[&](const g::Actor& who,Id body,g::Action a){
            Check(who==c.actor[2]&&body==c.body[2]&&a==enemy,"exact current attacker");
            if(++calls<=failures)return false;
            if(clear)physical=enemy={};
            return true;
        };
        return g::SettleSave(p,m,room,now?now:m.received,resolve,read,abort,[&]{return route;});
    };
    const auto reset=[&]{p=initial;calls=failures=reads=0;physical=enemy=initial.hold;clear=route=true;missing=swap=false;};
    const auto reason=[](const char* why,std::string_view expected){Check(why&&why==expected,"first refusal operand");};
    missing=true;reason(apply(Sample(0)),"scene grabber unresolved");
    Check(p.hold==initial.hold&&!calls,"failed refresh preserves original hold");missing=false;
    Check(!apply(Sample(0),tick+16)&&calls==1&&!physical.instance&&!enemy.instance&&tick+16<hit,"free before hit 455");
    for(unsigned i:{0,1,2,3})reason(apply(Sample(i)),"physical victim attempt retired");
    Check(calls==1,"no repeat after phase and release");
    std::puts("PASS r655 play1 68 70 71 73 moved helper and runner, failed refresh, free by 63806047 before hit 455");
    relocate(1);
    for(unsigned first:{0,1,2,3}){
        reset();Check(!apply(Sample(first)),"first surviving sample settles");
        for(unsigned i:{3,2,1,0})Check(apply(Sample(i),63806198)!=nullptr,"duplicate or late");
        Check(calls==1&&p.cast==c,"release first or lost phases after victim move");
    }
    reset();auto m=Sample(3);m.placement=false;m.draws={};reason(apply(m),"bare rescue release");
    m=Sample(0);m.step=g::Step::Started;reason(apply(m),"no signed rescue phase");
    m=Sample(3);m.draws[1]={};reason(apply(m),"authority has no saved-player sample");
    m=Sample(0);m.hostDecision=false;reason(apply(m),"wrong rescue authority");
    m=Sample(0);m.id.grab.victimHost=true;reason(apply(m),"wrong rescue authority");
    m=Sample(0);++m.id.grab.token;reason(apply(m),"no matching physical grab witness");
    reason(apply(Sample(3),63806322),"saved-player sample expired");
    reason(apply(Sample(0),tick,scope+1),"rescue scope changed");
    Check(!calls&&!p.deadline,"no host cancellation, stale role, solo or different seat can abort");
    std::puts("PASS r655 release first, duplicate, dropped and late packets, helper-only cancellation and both seat directions");
    reset();failures=1;reason(apply(Sample(0)),"stock abort refused");
    m=Sample(0);++m.id.press;reason(apply(m),"rescue attempt changed");
    Check(!apply(Sample(1))&&calls==2,"second try succeeds");
    reset();clear=false;
    for(unsigned i=0;i<3;++i)reason(apply(Sample(0),tick+16*i),"stock hold still running");
    reason(apply(Sample(1)),"stock abort retry limit");
    reason(apply(Sample(3)),"stock abort deadline");
    Check(!p.retired&&calls==3,"no credit without physical readback");
    reset();clear=false;reason(apply(Sample(0)),"stock hold still running");
    physical=enemy={};Check(!apply(Sample(0),tick+16)&&calls==1,"delayed exit without another abort");
    reset();++physical.generation;reason(apply(Sample(0)),"victim hold generation changed");
    physical=initial.hold;++enemy.generation;reason(apply(Sample(0)),"grabber hold generation changed");
    enemy=initial.hold;++physical.lineage.id;reason(apply(Sample(0)),"victim hold lineage changed");
    physical=initial.hold;route=false;reason(apply(Sample(0)),"rescue route changed");route=true;
    ++c.actor[0].id;reason(apply(Sample(0)),"helper changed");--c.actor[0].id;
    ++c.actor[2].handle.generation;reason(apply(Sample(0)),"grabber changed");--c.actor[2].handle.generation;
    f::Store(action+0x1118,c.actor[0].handle);reason(apply(Sample(0)),"victim hold participants changed");
    f::Store(action+0x1118,c.actor[1].handle);swap=true;
    reason(apply(Sample(0)),"victim changed before abort");Check(!calls,"no new hold aborted");
    std::puts("PASS r655 bounded retry, exit readback, route, attempt, participant and same-infected new hold refusals");
    reset();const auto old=bite::enabled;bite::enabled=true;bite::Gate gate;
    standalone::grab_replay::Cast cast{};cast.move={move,spawner,runner,runner,{},2};
    cast.playerSlot=c.actor[1].handle.slot;cast.playerGeneration=c.actor[1].handle.generation;
    cast.enemySlot=c.actor[2].handle.slot;cast.enemyGeneration=c.actor[2].handle.generation;
    cast.struggle=true;cast.lineage=initial.hold.lineage;cast.patientAction=cast.holderAction=action;
    cast.patientBody=c.body[1];cast.holderBody=c.body[2];cast.patientGeneration=cast.holderGeneration=35269;
    standalone::injuries::Row r{};r.scope=scope;r.player=c.actor[1].id;r.at=tick;
    r.damage={"physical hit",455,runner,runner,spawner,2,0,1000};
    Check(gate.Begin(cast,r,false),"synthetic permit");
    const auto oldTicket=gate.Read();++cast.holderGeneration;Check(gate.Begin(cast,r,false),"replacement permit");
    Check(!gate.Withdraw(oldTicket,tick)&&gate.Active(),"compare exchange cannot retire replacement");
    Check(!apply(Sample(0)),"confirmed physical exit");g::CloseSavedBite(p,scope,tick,&gate);
    Check(gate.Active(),"new grab permit remains");
    --cast.holderGeneration;Check(gate.Begin(cast,r,false),"exact permit");
    g::CloseSavedBite(p,scope+1,tick,&gate);Check(gate.Active(),"another room remains");
    g::CloseSavedBite(p,scope,tick,&gate);Check(!gate.Active(),"only matching permit closed");
    bite::enabled=old;
    for(auto* b:moved)b->canonical[1]=b->seatAlias[1]=b->targetAlias[1]=b->address;
    set(helper,helperGen,helper.id);set(e,enemyGen,enemyId);
    f::Store(f::mem::game+0x41227c0,helper.Seat());
    std::puts("PASS r655 exact bite withdrawal, scope isolation and concurrent replacement");
}
inline void Run(){
    f::NativeBoundary(&Boundary);
    const auto savedScope=g::runtimeScope;const auto savedLive=g::started;const auto credit=g::pendingSave;
    g::runtimeScope=scope;g::started={};g::pendingSave={};
    const auto id=Sample(0).id;
    g::started.grab=id.grab;g::started.witnessWire=2;g::started.episode=8;
    g::pendingSave.id=id;g::pendingSave.witnessWire=2;g::pendingSave.episode=8;
    standalone::bystander::Frame frame{};frame.sequence=3;frame.released=true;
    frame.move.victim=0;frame.move.target=id.grab.target;frame.move.action=8;
    frame.move.ticket.generation[0]=35269;frame.move.ticket.generation[1]=35270;
    g::GuestGrabEnd(scope,frame);Check(!g::started.guestExit&&!g::pendingSave.guestExit,"wrong runner grab cannot score");
    frame.move.ticket.generation[1]=35269;g::GuestGrabEnd(scope+1,frame);
    Check(!g::started.guestExit&&!g::pendingSave.guestExit,"wrong room cannot score");
    g::GuestGrabEnd(scope,frame);Check(g::started.guestExit&&g::pendingSave.guestExit,"guest end before or after owner release");
    g::runtimeScope=savedScope;g::started=savedLive;g::pendingSave=credit;
    std::puts("PASS r655 host credit requires signed guest hold end before or after owner release");
}
}
