#pragma once
#include "revive_transport.hpp"
#include "../src/grapple_rescue_native.hpp"
namespace rescue_settlement_tests {
namespace g=standalone::grapple_rescue;
namespace f=r21_enemy_evaluation_fixture;
namespace rv=standalone::coop_revive;
namespace pg=standalone::partner_grab_prompt;
namespace score=standalone::scoreboard;
namespace feedback=standalone::player_feedback;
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
    m.sampleUs=(466973453ULL+std::array<unsigned,4>{0,62,93,140}[index])*1000;
    const auto bytes=g::Encode(link,m,m.age);link.host=false;
    g::Message received{};
    Check(g::Decode(bytes,link,received)&&received.id==m.id&&received.draws==m.draws&&received.sampleUs==m.sampleUs,"host save wire roundtrip");
    received.received=m.received;return received;
}
// Controller samples and stock exit are supplied by this fixture. Use real
// room negotiation, floor / down decisions, callbacks, health reads and score.
inline Id __fastcall Empty(Id){return 0;}
inline void Score(const g::Cast& cast,const g::Cast& stale){
    const auto saved=g::pendingSave;const auto callbacks=pg::saveCallbacks;
    const auto count=pg::saveCount;const auto misses=pg::missedSaveEdges.load();
    const score::Room room{15,24,5,1};
    score::ledger.Begin(room,score::Seat::Host,13,1,33);
    alignas(8) std::array<Id,12> hp{};const auto ptr=reinterpret_cast<Id>(hp.data());
    f::Store(ptr,f::mem::game+standalone::guest_combat::HealthVtable);f::Store(ptr+0x4c,100);
    const auto beforeFrame=standalone::ordinary_transition::frameClock.exchange([]()->Id{return 11;});
    std::array<Id,512> table{};
    const Id getter=reinterpret_cast<Id>(&Empty);
    table[standalone::melee_getter::Slot/8]=getter;
    const auto previousGetter=standalone::melee_getter::testGetter.exchange(getter);
    for(bool host:{false,true}){
        auto c=cast,old=stale;auto m=Sample(0);m.id.grab.victimHost=host;
        if(!host){std::swap(c.body[0],c.body[1]);std::swap(c.actor[0],c.actor[1]);
            std::swap(old.body[0],old.body[1]);std::swap(old.actor[0],old.actor[1]);}
        Check(c.Bound(host),"score fixture seat");
        const auto handle=c.actor[1].handle;
        const Id body=c.body[1];Id previous{};f::mem::Read(body+0x610,previous);f::Store(body+0x610,ptr);
        pg::saveCount=2;pg::missedSaveEdges=0;
        pg::saveCallbacks[0]={10,11,11,m.id.grab.Stock(m.family).entry,0,c.actor[0].id,c.actor[2].id,55,true};
        auto& end=pg::saveCallbacks[1];end=pg::saveCallbacks[0];end.setter=false;end.removed=c.actor[0].id;
        g::pendingSave={room,m.id,old,{0,11,0,true},m.family,10,tick+4000,host};
        Id oldTable{};f::mem::Read(body,oldTable);f::Store(body,reinterpret_cast<Id>(table.data()));
        f::Store(handle.slot+8,Id{});g::ObserveSavedPartner(tick);
        Check(g::pendingSave.id==m.id,"failed score refresh retained");
        f::Store(handle.slot+8,body);
        f::Store(ptr+0x40,0);g::ObserveSavedPartner(tick);
        Check(g::pendingSave.id==m.id,"zero health never earns credit");
        f::Store(ptr+0x40,host?1:40);end.ended=0;g::ObserveSavedPartner(tick);
        Check(g::pendingSave.id==m.id,"missing helper removal never earns credit");
        end.ended=11;g::ObserveSavedPartner(tick);g::ObserveSavedPartner(tick);
        Check(!g::pendingSave.id.press&&score::ledger.View().board.grabs[host?1:0]==1,
            "L11 replacement with no struggle end still scores once");
        f::Store(body+0x610,previous);f::Store(body,oldTable);
    }
    standalone::melee_getter::testGetter.store(previousGetter);standalone::ordinary_transition::frameClock.store(beforeFrame);
    score::ledger.Forget();g::pendingSave=saved;pg::saveCallbacks=callbacks;pg::saveCount=count;pg::missedSaveEdges=misses;
    std::puts("PASS r655 B3 both helper seats, moved victim, missed lookup, L11 replacement without end, positive HP and removal");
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
    rv::Channel* patient=&rv::channel;
    bool unreadable{},timely=true;
    std::function<void()> lastRead;
    const auto apply=[&](g::Message m,Id now=0,Id room=scope){
        const auto resolve=[&](const char** why){if(missing)*why="scene grabber unresolved";return missing?g::Cast{}:c;};
        const auto read=[&](const g::Actor& who,Id body)->std::optional<g::Action>{
            Check(who.Matches(body),"read refreshed body");
            if(unreadable)return {};
            ++reads;
            if(swap&&reads==3)++physical.generation;
            if(lastRead&&reads==4)lastRead();
            return who==c.actor[1]?physical:enemy;
        };
        const auto abort=[&](const g::Actor& who,Id body,g::Action a){
            Check(who==c.actor[2]&&body==c.body[2]&&a==enemy,"exact current attacker");
            if(++calls<=failures)return false;
            if(clear)physical=enemy={};
            return true;
        };
        return g::SettleSave(p,m,room,now?now:m.received,resolve,read,abort,[&]{return route;},[&]{return timely;},*patient);
    };
    const auto reset=[&]{p=initial;calls=failures=reads=0;physical=enemy=initial.hold;clear=route=true;missing=swap=unreadable=false;timely=true;lastRead={};};
    const auto reason=[](const char* why,std::string_view expected){if(!why||why!=expected)throw std::runtime_error("wanted "+std::string(expected)+", got "+(why?why:"accepted"));};
    missing=true;reason(apply(Sample(0)),"scene grabber unresolved");
    Check(p.hold==initial.hold&&!calls,"failed refresh preserves original hold");missing=false;
    Check(!apply(Sample(0),tick+16)&&calls==1&&!physical.instance&&!enemy.instance&&tick+16<hit,"free before hit 455");
    for(unsigned i:{0,1,2,3})reason(apply(Sample(i)),"physical victim attempt retired");
    Check(calls==1,"no repeat after phase and release");
    std::puts("PASS r655 play1 68 70 71 73 moved helper and runner, failed refresh, free by 63806047 before hit 455");
    relocate(1);Score(c,initial.cast);
    for(unsigned first:{0,1,2,3}){
        reset();Check(!apply(Sample(first)),"first surviving sample settles");
        for(unsigned i:{3,2,1,0})Check(apply(Sample(i),63806198)!=nullptr,"duplicate or late");
        Check(calls==1&&p.cast==c,"release first or lost phases after victim move");
    }
    reset();auto m=Sample(3);m.placement=false;m.draws={};reason(apply(m),"release lacks timed saved role");reset();
    m=Sample(0);m.step=g::Step::Started;reason(apply(m),"no signed rescue phase");
    m=Sample(3);m.draws[1]={};reason(apply(m),"authority has no saved-player sample");reset();
    m=Sample(0);m.hostDecision=false;reason(apply(m),"wrong rescue authority");
    m=Sample(0);m.id.grab.victimHost=true;reason(apply(m),"wrong rescue authority");
    m=Sample(0);++m.id.grab.token;reason(apply(m),"no matching physical grab witness");
    reason(apply(Sample(3),63806322),"saved-player sample expired");
    reason(apply(Sample(0),tick,scope+1),"rescue scope changed");
    Check(!calls&&!p.deadline,"no host cancellation, stale role, solo or different seat can abort");
    std::puts("PASS r655 release first, duplicate, dropped and late packets, helper-only cancellation and both seat directions");
    reset();failures=1;reason(apply(Sample(0)),"stock abort refused");
    Check(!apply(Sample(1))&&calls==2,"second try succeeds");
    reset();clear=false;
    for(unsigned i=0;i<3;++i)reason(apply(Sample(0),tick+16*i),"stock hold still running");
    reason(apply(Sample(1)),"stock abort retry limit");
    reason(apply(Sample(3)),"physical victim attempt retired");
    Check(p.retired==1&&!p.freed&&calls==3,"expired attempt without physical readback");
    reset();clear=false;reason(apply(Sample(0)),"stock hold still running");
    physical=enemy={};Check(!apply(Sample(0),tick+16)&&calls==1,"delayed exit without another abort");
    reset();++physical.generation;reason(apply(Sample(0)),"victim hold generation changed");
    physical=initial.hold;++enemy.generation;reason(apply(Sample(0)),"grabber hold generation changed");
    enemy=initial.hold;++physical.lineage.id;reason(apply(Sample(0)),"victim hold lineage changed");
    physical=initial.hold;route=false;reason(apply(Sample(0)),"rescue route changed");route=true;
    ++c.actor[0].id;reason(apply(Sample(0)),"helper changed");--c.actor[0].id;
    ++c.actor[2].handle.generation;reason(apply(Sample(0)),"grabber changed");--c.actor[2].handle.generation;
    f::Store(action+0x1118,c.actor[0].handle);reason(apply(Sample(0)),"victim hold participants changed");
    f::Store(action+0x1118,c.actor[1].handle);reads=0;swap=true;
    reason(apply(Sample(0)),"victim changed before abort");Check(!calls,"no new hold aborted");
    std::puts("PASS r655 bounded retry, exit readback, route, attempt, participant and same-infected new hold refusals");
    reset();unreadable=true;reason(apply(Sample(0)),"victim controller unreadable");
    Check(!p.deadline,"bad reading consumed no deadline");unreadable=false;
    m=Sample(1);m.received=tick+130;
    Check(!apply(m)&&p.deadline==tick+250,"first usable reading after 130 ms receives all 120 ms");
    for(bool release:{false,true}){
        reset();failures=1;reason(apply(Sample(0)),"stock abort refused");
        if(release){
            auto end=Sample(3);end.received=tick+16;end.sampleUs=0;
            reason(apply(end),"release lacks timed saved role");
            Check(!p.pending&&!p.tries&&!p.sent,"failed A retired on release");
        }
        m=Sample(1);m.received=tick+(release?32:121);++m.id.press;
        Check(!apply(m)&&calls==2&&p.tries==1,"new signed B on same struggle");
        reason(apply(Sample(0)),"physical victim attempt retired");
    }
    reset();lastRead=[&]{timely=false;};
    reason(apply(Sample(0)),"saved-player sample expired before abort");Check(!calls&&!p.deadline,"no abort on late final read");
    reset();failures=1;reason(apply(Sample(0)),"stock abort refused");m=Sample(1);++m.id.press;
    Check(!apply(m)&&p.retired==2&&calls==2,"new accepted B survives lost release A");
    std::puts("PASS r655 B2 unreadable 130 ms, failed A retired at deadline or end, lost end and signed B on same hold");
    nr_enemy::Signer signer(encounter_join::Digest{});
    const auto sign=[&](auto bytes){return signer.Mac(bytes);};
    namespace bite=standalone::deadly_bite;
    const auto oldBite=bite::enabled;bite::enabled=true;
    for(bool host:{false,true})for(unsigned order=0;order<4;++order){
        reset();r249_revive_transport_tests::Pair<decltype(sign)> pair(sign);pair.Ready();
        auto& seat=host?pair.host:pair.guest;patient=&seat.channel;
        const auto now=seat.Time(pair.at),binding=seat.See(pair.at).binding;
        int hp=12;unsigned writes=0;
        const auto lethal=[&]{
            Check(patient->CoverNativeDeath(now,binding,[&]{hp=1;++writes;return true;}),"r645 protected lethal");
            if(order!=3){
                standalone::grab_replay::Cast cast{};cast.move={move,spawner,runner,runner,{},2};
                cast.playerSlot=c.actor[1].handle.slot;cast.playerGeneration=c.actor[1].handle.generation;
                cast.enemySlot=c.actor[2].handle.slot;cast.enemyGeneration=c.actor[2].handle.generation;
                cast.struggle=true;cast.lineage=initial.hold.lineage;cast.patientAction=cast.holderAction=action;
                cast.patientBody=c.body[1];cast.holderBody=c.body[2];cast.patientGeneration=cast.holderGeneration=35269;
                standalone::injuries::Row row{};row.scope=scope;row.player=c.actor[1].id;row.at=now;
                row.damage={"physical hit",1150,runner,runner,spawner,2,0,1000};
                Check(patient->Bite().Begin(cast,row,host),"injury permit supplied after down");
            }
        };
        if(order==0)lethal();
        if(order==1)lastRead=lethal;
        if(order==2){
            feedback::HitFrame h{};
            const auto hitInFlight=[&]{reason(apply(Sample(0)),"victim down or hit in progress");};
            feedback::activeHit.Within(&h,[](void* p0){(*static_cast<const decltype(hitInFlight)*>(p0))();},
                const_cast<void*>(static_cast<const void*>(&hitInFlight)));
            lethal();
        }
        if(order==3){
            Check(!apply(Sample(0))&&!physical.instance&&!enemy.instance&&hp==12&&!seat.See(pair.at).localDown,
                  "save first leaves a freed standing owner");
            lethal();
        }else{
            for(unsigned delay:{15,31}){
                m=Sample(3);m.received=tick+delay;
                Check(apply(m)&&!p.freed&&!calls&&physical.instance&&enemy.instance,"no late abort, even with both controllers");
            }
        }
        Check(patient->Bite().Active()==(order!=3),"down keeps bite, freed victim has no struggle");
        const auto down=seat.See(pair.at);
        Check(hp==1&&writes==1&&down.localDown&&!down.terminal&&down.bleedRemainingMs==rv::InitialBleedMs,
              "floor and bleed belong to one committed down");
        Check(!g::VictimStanding(*patient)&&!patient->Down(now,binding),"late rescue cannot cancel injury");
    }
    patient=&rv::channel;bite::enabled=oldBite;
    std::puts("PASS r655 B1 both local injury owners, hit 1150 +15/+31, final-read down, in-flight hit and save-first ordinary down");
    constexpr Id source=466973453;
    constexpr unsigned times[]{0,31,62,93,125,140};
    constexpr float progress[]{0,.016772086f,.027219545f,.043847445f,.054670781f,.060115788f};
    unsigned trials{},expired{},releaseWins{},latest{};
    standalone::placement_clock::Samples boundary;
    standalone::tw_movement::Locator at{};
    for(auto i:{1u,2u}){
        boundary.Packet(i,(source+i)*1000,100.+i,&at);boundary.Packet(i,(source+i)*1000,100.+i,nullptr);
    }
    Check(boundary.Fresh(source*1000,160.,90.)&&!boundary.Fresh(source*1000,161.,90.)&&
        !boundary.Fresh(source*1000,160.,0.),"150 ms inclusive, 151 expired, unmeasured clock refused");
    for(unsigned transit:{11u,90u}){
        standalone::placement_clock::Samples clock;
        const auto publish=[&](unsigned i){
            auto msg=Sample(i==5?3:0);msg.sequence=68+i;msg.draws[1].phase=progress[i];msg.age=i==5?16:0;
            msg.sampleUs=(source+times[i])*1000;
            msg.received=tick-11+times[i]+msg.age+transit;
            return msg;
        };
        const auto feed=[&](Id elapsed){
            standalone::tw_movement::Locator loc{};
            for(unsigned n:{1,2,3}){
                const auto us=(source+elapsed-16*n)*1000;
                const double arrival=double(tick-11+elapsed-16*n+transit)+(n==3?10.:0.);
                clock.Packet(n,us,arrival,&loc);clock.Packet(n,us,arrival,nullptr);
            }
        };
        for(unsigned spike:{0u,70u,200u})for(unsigned delayed=0;delayed<6;++delayed)for(unsigned lost=0;lost<=6;++lost){
            reset();std::array<g::Message,6> frames{};
            for(unsigned i=0;i<6;++i){frames[i]=publish(i);if(i==delayed)frames[i].received+=spike;}
            std::sort(frames.begin(),frames.end(),[](const auto& a,const auto& b){return a.received<b.received;});
            Id seen{};
            for(const auto& msg:frames){
                if(msg.sequence==68+lost||msg.sequence<=seen)continue;
                seen=msg.sequence;feed(msg.received-(tick-11)-transit);
                timely=clock.Fresh(msg.sampleUs,double(msg.received),transit);
                if(!timely)++expired;
                if(!apply(msg)){
                    Check(msg.received<hit&&timely,"fresh by hit 455");
                    latest=(std::max)(latest,unsigned(msg.received-tick));
                    break;
                }
            }
            Check(p.freed&&calls==1,"delay and loss must leave an exit");++trials;
        }
        for(unsigned spike:{0u,70u,200u}){
            reset();m=publish(5);m.received+=spike;feed(156+spike);
            timely=clock.Fresh(m.sampleUs,double(m.received),transit);
            if(!timely)++expired;
            const bool ok=16+transit+spike<=150;
            Check((!apply(m))==ok&&calls==unsigned(ok),"release alone includes transit and spike");releaseWins+=ok;
        }
        reset();m=publish(5);feed(156);
        Check(clock.Fresh(m.sampleUs,double(m.received),transit)&&!apply(m)&&calls==1,
            "68 delayed 200, 69-72 lost, 73 first");
        reason(apply(publish(0),tick+transit+200),"physical victim attempt retired");
        reset();m=Sample(3);m.age=0;m.received=tick+180+transit;m.sampleUs=0;
        reason(apply(m),"release lacks timed saved role");
        Check(!calls&&!p.freed,"legacy last pose redated after hitch");
        reset();m=Sample(0);m.sampleUs=0;Check(!apply(m),"legacy phase remains proof");
    }
    Check(expired==3&&releaseWins==3&&trials==252&&latest==141,"all delay controls");
    std::cout<<"PASS r655 B4 play1 68-73 at 11/90 ms, 70/200 ms spikes, single drops, "<<trials<<" exits latest +"<<latest
             <<" ms, "<<expired<<" stale packets, 3/6 timed releases alone, r623 and r645 stale end refused\n";
    for(auto* b:moved)b->canonical[1]=b->seatAlias[1]=b->targetAlias[1]=b->address;
    set(helper,helperGen,helper.id);set(e,enemyGen,enemyId);
    f::Store(f::mem::game+0x41227c0,helper.Seat());
}
inline void Run(){
    f::NativeBoundary(&Boundary);
    nr_enemy::Signer signer{encounter_join::Digest{}};
    const auto sign=[&](g::Bytes bytes){return signer.Mac(bytes);};
    const auto verify=[&](g::Bytes bytes,g::Bytes tag){
        const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());
    };
    nr_enemy::Link host{41,82,2,5,tick,true,true,true},guest=host;guest.host=false;
    for(bool ref:{false,true}){
        g::Channel sender,receiver;auto msg=Sample(3);
        if(ref)msg.reference=msg.draws[1].world;
        sender.Publish(scope,tick,msg.id,g::Step::Released,msg.draws,true,msg.family,{},msg.reference,{},true,false,msg.sampleUs);
        unsigned sends{};
        for(Id delay:{16u,60u}){
            sender.SendFrames(host,scope,tick+delay,sign,[&](g::Bytes bytes){
                ++sends;
                if(delay==16)return;
                Check(receiver.Receive(bytes,guest,scope,tick+delay+11,verify,true,true,nullptr,true,true,true),"signed retry");
                auto wrong=guest;++wrong.encounter;
                Check(!receiver.Receive(bytes,wrong,scope,tick+delay+11,verify,true,true,nullptr,true,true,true),"another encounter");
                std::vector<std::uint8_t> changed(bytes.begin(),bytes.end());changed[changed.size()-33]^=1;
                Check(!receiver.Receive(changed,guest,scope,tick+delay+11,verify,true,true,nullptr,true,true,true),"changed timestamp refused");
            });
        }
        const auto reply=receiver.Reply(scope);
        Check(sends==2&&reply.id==msg.id&&reply.sampleUs==msg.sampleUs&&reply.age==60&&reply.reference==msg.reference,
            "a lost first end does not change the saved-role clock");
    }
    std::puts("PASS r655 signed release timestamps with and without reference, lost first copy, room and integrity checks");
}
}
