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
    const auto bytes=g::Encode(link,m,m.age);link.host=false;
    g::Message received{};
    Check(g::Decode(bytes,link,received)&&received.id==m.id&&received.draws==m.draws,"host save wire roundtrip");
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
        if(!host){
            const auto witness=g::saveWitness,waiting=g::waitingPhase;g::saveWitness={};
            m.id.grab.victimHost=true;
            Check(!old.Bound(false)&&old.Resolved()==c,"helper moved before first signed phase");
            auto other=old;++other.actor[0].handle.generation;
            g::waitingPhase={m.id,old};
            g::BindSavePhase(m,other,c);
            Check(!g::saveWitness.id.press,"different helper life refused");
            g::BindSavePhase(m,g::waitingPhase.cast,c);
            Check(g::saveWitness.id==m.id&&g::saveWitness.cast==c,"same helper follows current handle");
            Check(!g::waitingPhase.id.press,"binding once retires the waiting phase");
            g::saveWitness={};
            g::HelperChoice input;
            Check(input.Reserve(m.id.grab,m.id.press,tick,true,false),"reserve guest rescue");
            auto start=m;start.step=g::Step::Started;
            g::BindHelperStart(start,input,old,tick);
            Check(!g::saveWitness.id.press,"a press alone cannot speak");
            Check(input.Reply(m.id,start.step),"signed start accepted");
            g::BindHelperStart(start,input,other,tick);
            g::BindHelperStart(start,input,old,tick+g::PressLife+1);
            g::BindHelperStart(start,input,old,tick-1);
            Check(!g::saveWitness.id.press,"changed life, expired or not yet received");
            g::BindHelperStart(start,input,old,tick);
            Check(g::saveWitness.id==m.id&&g::saveWitness.cast==c,"bind on start even without phase");
            g::OwnerChoice decision;
            unsigned wins{};
            const auto press=[&](g::Attempt id,bool cancel,bool accepted){
                const bool fresh=id.press>(std::max)(decision.last.press,decision.rejectedWhileBusy);
                const auto step=decision.Decide(id,id.grab,true,cancel,[&]{return accepted;});
                wins+=g::WonRescue(fresh,id,decision,step);
            };
            press(m.id,false,true);press(m.id,false,true);
            auto extra=m.id;++extra.press;press(extra,false,true);
            Check(wins==1&&decision.Release(),"only one winning start before release");
            press(extra,false,true);++extra.press;press(extra,true,true);
            ++extra.press;press(extra,false,false);
            Check(wins==1,"no helper line on joined, cancelled or refused presses");
            ++extra.press;press(extra,false,true);
            Check(wins==2,"later winner gets a new line independently of credit");
            std::puts("PASS r684 winning start speaks once before phase or completion, refused and repeated presses stay silent");
            g::waitingPhase=waiting;
            g::saveWitness=witness;m.id.grab.victimHost=false;
            std::puts("PASS r675 moved helper binds for speech before the first phase, changed life refused");
        }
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
// play1 PC1 pressed on the same standing hold before and after the host's
// victim body changed. Supply the controller facts missing at that boundary.
inline Id deadBody{};
inline bool __fastcall IsDead(Id body){return body==deadBody;}
inline void OwnerMoves(const g::Cast& prior,const g::Cast& current){
    namespace roots=standalone::victim_roots;
    namespace health=standalone::coop_revive_health;
    namespace succ=g::successors;
    roots::Owner row{};row.move.name=standalone::r97_melee::StandingStruggle;row.move.episode=54;
    row.action={400,row.move.name,{45,2,1},35269};row.pair.attacker=prior.actor[2];row.pair.defender=prior.actor[1];
    row.pair.attackerBody=prior.body[2];row.pair.defenderBody=prior.body[1];
    auto pair=row.pair;pair.defenderBody=current.body[1];pair.attackerBody=current.body[2];
    Check(roots::SameStandingHold(row,pair,row.action,row.action),"both controllers still on the original standing hold");
    auto other=row.action;++other.generation;
    Check(!roots::SameStandingHold(row,pair,other,other)&&!roots::SameStandingHold(row,pair,row.action,other),
          "same name cannot bridge separate hold lifetimes");
    ++pair.defender.handle.generation;
    Check(!roots::SameStandingHold(row,pair,row.action,row.action),"same slot cannot bridge player lives");
    auto m=Sample(0);m.id.grab.victimHost=true;
    g::NativeSync owner{scope,tick+350,m.id,prior,m.family};
    const auto stock=health::stockDead;health::stockDead=&IsDead;deadBody=prior.body[1];
    unsigned mask{};const bool stale=succ::LivingPlayers(prior);
    const auto gate=succ::SavedSelection(owner,mask);
    deadBody=current.body[1];const auto dead=succ::SavedSelection(owner,mask);
    ++owner.cast.actor[2].handle.generation;const auto lost=succ::SavedSelection(owner,mask);
    health::stockDead=stock;deadBody=0;
    Check(!stale&&!gate&&mask==7&&dead&&std::string_view(dead)=="victim dead"&&lost,"saved selection resolves all three lives and checks current health");
    auto trace=std::make_unique<succ::Records>();
    const auto serial=trace->Stock(scope,400,35269,owner.Entry());
    trace->Edit(serial,[&](auto& intro){intro.grab=2;intro.press=3;intro.rows[0].selectionMoves=mask;});
    trace->Competing(scope,2,4,35269,1,tick,1);trace->Competing(scope,2,3,35269,423,tick,5);
    trace->Competing(scope,2,3,35269,99,tick+1,2);
    const auto json=trace->Json();
    Check(json.find("\"otherMove\":423")!=std::string::npos&&json.find("\"otherRoles\":5")!=std::string::npos&&
          json.find("\"selectionMovedMask\":7")!=std::string::npos,"first competing action belongs to exact press");
    std::puts("PASS r688 play1 presses 2 and 3 with supplied shared hold and health, replacement and dead victim refused, first competing action retained");
}
inline g::Cast HelperSeat(g::Cast c){
    std::swap(c.body[0],c.body[1]);std::swap(c.actor[0],c.actor[1]);return c;
}
inline void WalkingContact(const g::Cast& c){
    auto m=Sample(0);m.id.grab.victimHost=true;m.id.press=3;m.id.grab.token=2;
    m.draws[0].clip=m.id.grab.Stock(m.family).intro;
    auto start=m;start.step=g::Step::Started;
    g::Pose body{},enemy{};
    body.position={-405.829f,14.702f,-159.127f,1};body.rotation={0,.820687f,0,.571378f};
    enemy.position={-404.746f,14.702f,-159.544f,1};enemy.rotation={0,.927723f,0,.373269f};
    auto echo=body;echo.position[0]=-405.804f;echo.position[2]=-158.7863f;
    g::LocalContactStart contact{m.id,echo,false,c,tick+1400};
    Check(!standalone::pair_alignment::SamePlayerPose(body,echo,.15f*.15f,.98f)&&
          contact.Opening(start,m,c,body,enemy),"play1 walking helper left the echo but remained in stock contact");
    auto distant=body;distant.position[0]-=2;
    Check(!contact.Opening(start,m,c,distant,enemy),"no walking refit outside stock reach");
    enemy.rotation={0,0,0,1};Check(!contact.Opening(start,m,c,body,enemy),"no walking refit on the wrong side");
    std::puts("PASS r688 play1 press 3 at frame 26816 left echo by 34 cm, current contact passes, range and side still enforced");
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
    g::HeldObserver initial{};initial.scope=scope;initial.assisted=true;initial.cast=c;initial.grab=Sample(0).id.grab;
    initial.hold={action,move,{45,2,1},35269};initial.enemyGeneration=35269;
    Check(g::HoldGenerations(initial.hold.generation,initial.enemyGeneration)==token,"recorded hold token");
    bool retry{};auto wrong=c;std::swap(wrong.actor[1],wrong.actor[2]);
    Check(!g::GrabRoles(c,g::Action{1},false,&retry)&&retry,"unreadable list waits");
    retry=false;
    Check(!g::GrabRoles(wrong,initial.hold,false,&retry)&&!retry&&g::GrabRoles(c,initial.hold),"readable mismatch is final");
    std::puts("PASS r684 unreadable hold participants defer speech, changed participants refuse");
    const std::array<f::Body*,3> moved{&helper,&v,&e};
    auto bodies=std::make_unique<std::array<std::array<Id,0x5300/8>,7>>();unsigned relocation{};
    const auto relocate=[&](unsigned i){
        auto& b=*moved[i];auto& dest=bodies->at(relocation++);
        std::memcpy(dest.data(),b.data.data(),b.data.size());
        c.body[i]=b.canonical[1]=b.seatAlias[1]=b.targetAlias[1]=reinterpret_cast<Id>(dest.data());
        Check(c.Bound(true),"same handles after relocation");
    };
    relocate(0);relocate(2);
    auto phase=Sample(0);phase.id.grab.victimHost=true;phase.sequence=51;
    const g::HostHold held{101,27510};
    g::Message offeredHold{{phase.id.grab,0},g::Step::Offer,{},53,tick};
    offeredHold.hostDecision=true;offeredHold.hostHold=g::RescuePress{held};
    auto late=phase;late.age=1;
    for(unsigned i=0;i<8;++i){
        late.sequence=phase.sequence+i;late.received=tick+150+33*i;
        Check(g::HelperPhaseCurrent(late,offeredHold,held,late.received+30),"current hold on a slow link");
    }
    Check(g::HelperPhaseCurrent(late,offeredHold,held,late.received+179)&&
          !g::HelperPhaseCurrent(late,offeredHold,held,late.received+180)&&
          !g::HelperPhaseCurrent(phase,offeredHold,{102,27510},tick)&&
          !g::HelperPhaseCurrent(phase,offeredHold,{101,27511},tick),"sender and guest age, same hold and generation");
    Check(g::OtherGrip(pg::Layouts[1].move,phase.id.grab.variant)&&!g::OtherGrip(move,phase.id.grab.variant),"wall grip before offer");
    g::Presentation prior{};prior.id=phase.id;prior.lastPacket=phase.sequence;
    Check(!g::NewHelperPhase(prior,phase),"182 ms repeat skipped");
    auto nextPhase=phase;++nextPhase.sequence;nextPhase.received=tick+47;
    Check(g::NewHelperPhase(prior,nextPhase)&&g::HelperPhaseCurrent(nextPhase,offeredHold,held,tick+48),"next phase at 151 ms");
    std::puts("PASS r688 repeated phase at 182 ms skipped before age check, next phase at 151 ms eligible");
    ++offeredHold.id.grab.token;offeredHold.id.grab.variant=g::Variant::Wall;
    Check(!g::HelperPhaseCurrent(phase,offeredHold,held,tick+1),"old open phase after new wall offer");
    std::puts("PASS r688 eight late first reads admitted on the same hold, phase 51 refused after new offer 53");
    auto reserved=HelperSeat(initial.cast),live=HelperSeat(c);
    g::Presentation show{};g::LocalContactStart contact{phase.id,{},false,reserved,tick+1400};
    std::atomic<g::RescueReceipt> receipt{};
    auto recycled=live;++recycled.actor[2].handle.generation;
    Check(!g::FollowHelper(show,contact,reserved,recycled,phase,scope,tick,receipt)&&
          !g::FollowHelper(show,contact,reserved,live,phase,scope,tick+g::OfferLife+1,receipt),"old phase and recycled slot refused");
    Check(g::FollowHelper(show,contact,reserved,live,phase,scope,tick,receipt)&&reserved==live&&contact.cast==live,
          "press 1 follows original actors before first phase");
    WalkingContact(live);phase.sequence=504;
    show.id=phase.id;show.cast=live;show.family=phase.family;show.lastPacket=phase.sequence;show.clips[0]=phase.draws[0].clip;
    const auto origin=std::make_shared<const g::NativeSync>(g::NativeSync{scope,tick+30000,phase.id,live,phase.family});
    receipt.store(origin);
    namespace by=standalone::bystander;
    const auto priorMotion=standalone::enemies::requestHostMotion.load();
    for(bool hostMotion:{false,true})for(unsigned i:{2u,0u}){
        standalone::enemies::requestHostMotion=hostMotion;
        relocate(i);
        live=HelperSeat(c);
        Check(!g::FollowHelper(show,contact,reserved,live,phase,scope+1,tick,receipt),"scope change cannot inherit a save");
        by::Lease lease{};lease.scope=scope;lease.action=g::LeaseAction(phase.id);lease.stage.target=phase.id.grab.target;
        lease.copy=reserved.body[1];lease.infected=reserved.body[2];lease.playerHandle=reserved.actor[1].handle;lease.infectedHandle=reserved.actor[2].handle;
        lease.writer=by::Writer::Authored;lease.wire=phase.sequence;lease.root.position[0]=2.f;
        Check(!by::drawing.load(),"no prior drawing");show.lease=true;show.drift.valid=true;
        by::PublishLease(lease);
        Check(g::FollowHelper(show,contact,reserved,live,phase,scope,tick+16,receipt)&&show.cast==live&&
            show.lease&&!show.drift.valid&&show.lastPacket==phase.sequence&&show.clips[0]==phase.draws[0].clip&&
            receipt.load()->cast==live&&receipt.load()->through==origin->through&&g::RescueOrigin(receipt.load())==origin,
            "same phase keeps unchanged placement, clip, sequence, original receipt and deadline");
        const auto kept=by::drawing.load();
        Check(kept&&kept->roles==(i?1u:2u)&&kept->wire==504&&kept->root.position[0]==2.f&&
              by::leasedCopy.load()==(i?live.body[1]:0)&&by::leasedEnemy.load()==(i?0:live.body[2]),"only unchanged copy stays placed");
        by::Unpublish();
    }
    standalone::enemies::requestHostMotion=priorMotion;
    std::puts("PASS r688 play1 presses 1 and 6 follow before and during playback, recycled life, scope and stale phase refused");
    std::puts("PASS r688 local and default host motion retain only the unchanged copy between phases 504 and 505");
    auto p=initial;auto physical=initial.hold,enemy=physical;
    unsigned calls{},failures{},reads{};bool clear=true,missing=false,route=true,swap=false;
    rv::Channel* patient=&rv::channel;
    bool unreadable{};g::HoldLifetime span{};Id liveToken{};g::Message cached{};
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
        if(p.Released(m))return "release only";
        return g::SettleSave(p,m,room,now?now:m.received,resolve,read,abort,[&]{return route;},[]{},
            m.step==g::Step::Started?m:cached,span,liveToken,*patient);
    };
    const auto reset=[&]{p=initial;calls=failures=reads=0;physical=enemy=initial.hold;clear=route=true;missing=swap=unreadable=false;cached={};span={};liveToken=0;lastRead={};};
    const auto reason=[](const char* why,std::string_view expected){if(!why||why!=expected)throw std::runtime_error("wanted "+std::string(expected)+", got "+(why?why:"accepted"));};
    missing=true;reason(apply(Sample(0)),"scene grabber unresolved");
    Check(p.hold==initial.hold&&!calls,"failed refresh preserves original hold");missing=false;
    // START 50 and the first helper PHASE 51 arrived on the same receive tick.
    auto start=Sample(0);start.received=63805515;start.age=16;start.sequence=50;
    start.step=g::Step::Started;start.draws={};
    auto intro=start;intro.sequence=51;intro.step=g::Step::Phase;
    intro.draws[0].clip=intro.id.grab.Stock(intro.family).intro;intro.draws[0].phase=0;
    cached=start;p.assisted=true;
    Check(!apply(intro,63805531)&&p.freed&&calls==1&&p.cast==c&&hit-63805531==2687,"first play1 handoff on START");
    for(unsigned i:{0,1,2,3})Check(apply(Sample(i))!=nullptr,"no duplicate exit");
    Check(calls==1,"no repeat after phase and release");
    std::puts("PASS r655 play1 received 50 and 51 at 63805515, freed on script tick 63805531, 2687 ms before hit 455");
    relocate(1);OwnerMoves(initial.cast,c);Score(c,initial.cast);
    reset();Check(!apply(start)&&calls==1,"START alone on current victims");
    for(unsigned first:{0,1,2}){
        reset();Check(!apply(Sample(first)),"first surviving saved phase settles");
        for(unsigned i:{3,2,1,0})Check(apply(Sample(i),63806198)!=nullptr,"duplicate or late");
        Check(calls==1&&p.cast==c,"lost START after victim move");
    }
    reset();auto m=Sample(3);reason(apply(m),"release only");Check(!calls&&p.retired==1,"sampled release retired");
    reset();m.placement=false;m.draws={};reason(apply(m),"release only");reset();
    reason(apply(intro),"authority has no saved-player sample");
    m=Sample(0);m.hostDecision=false;reason(apply(m),"wrong rescue authority");
    m=Sample(0);m.id.grab.victimHost=true;reason(apply(m),"wrong rescue authority");
    m=Sample(0);++m.id.grab.token;reason(apply(m),"no matching physical grab witness");
    reason(apply(Sample(0),tick+151),"saved-player sample expired");
    reason(apply(Sample(0),tick,scope+1),"rescue scope changed");
    Check(!calls&&!p.deadline,"no cancellation, stale role, solo or different seat can abort");
    Check(!apply(Sample(0),tick+150),"phase age inclusive");
    std::puts("PASS r655 release alone, duplicate, dropped and late packets, helper-only cancellation and both seat directions");

    for(const unsigned age:{350u,351u,391u,1500u,1501u}){
        reset();cached=start;cached.age=age;
        const auto result=apply(intro);
        Check((result==nullptr)==(age<=1500)&&calls==unsigned(age<=1500),"separate reply and placement ages");
    }
    reset();p.assisted=false;intro.age=350;
    Check(!apply(intro)&&calls==1,"unassisted helper phase needs no START");
    reset();p.assisted=false;intro.age=351;reason(apply(intro),"signed victim start expired");intro.age=16;
    reset();cached=start;cached.age=1501;Check(!apply(Sample(0)),"expired placement cannot erase a fresh saved role");
    std::puts("PASS r655 B8 reply through 350 ms, matching placement through 1500 ms and unassisted phase without START");
    for(bool repeatOffer:{false,true})for(bool next:{false,true}){
        reset();p={};liveToken=token;
        const auto& grab=start.id.grab;
        const auto old=span.Bind(grab,c.actor,physical,101,false);
        g::WitnessHold(p,scope,grab,c,physical,enemy,true,span);
        span.End();
        const auto resumed=span.Bind(grab,c.actor,physical,next?102:101,false);
        if(repeatOffer)g::WitnessHold(p,scope,grab,c,physical,enemy,true,span);
        Check(resumed!=old,"changed local number");
        if(next){reason(apply(start),"physical hold ended");Check(!calls,"no old press on a different episode");}
        else Check(!apply(start)&&calls==1&&p.loop==resumed.token,"same physical actions after local reset");
    }
    std::puts("PASS r655 B9 original actions after local reset, with and without another offer, reject another episode");
    for(auto reading:{std::optional<g::Action>{},std::optional<g::Action>{g::Action{}}}){
        reset();p={};g::WitnessHold(p,scope,start.id.grab,c,physical,reading,true,span);
        ++enemy.generation;reason(apply(start),"grabber hold generation changed");
        Check(!calls&&!p.deadline,"partial witness cannot abort changed grabber");
        --enemy.generation;Check(!apply(start,start.received+16)&&calls==1,"complete after expired offer");
    }
    std::puts("PASS r655 B10/B11 partial offer survives missed or empty grabber action and requires both matching controllers");

    reset();failures=1;reason(apply(Sample(0)),"stock abort refused");
    Check(!apply(Sample(1))&&calls==2,"second try succeeds");
    reset();clear=false;
    for(unsigned i=0;i<3;++i)reason(apply(Sample(0),tick+16*i),"stock hold still running");
    reason(apply(Sample(1)),"stock abort retry limit");
    reason(apply(Sample(3)),"release only");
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
            auto end=Sample(3);end.received=tick+16;
            reason(apply(end),"release only");
            Check(!p.pending&&!p.tries&&!p.sent,"failed A retired on release");
        }
        m=Sample(1);m.received=tick+(release?32:121);++m.id.press;
        Check(!apply(m)&&calls==2&&p.tries==1,"new signed B on same struggle");
        reason(apply(Sample(0)),"physical victim attempt retired");
    }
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
            reason(apply(start),"victim down or hit in progress");
            reason(apply(Sample(0)),"victim down or hit in progress");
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
    // Offer 8 can replace 7 on the wire without replacing the physical struggle.
    std::array<Id,600> firstWall{},rebuiltWall{},grabberWall{};
    const auto wall=[&](auto& data,unsigned generation,unsigned step){
        const auto addr=reinterpret_cast<Id>(data.data());
        f::Store(addr+0x1108,c.actor[2].handle);f::Store(addr+0x1118,c.actor[1].handle);
        return g::Action{addr,0x76883cbce76ce9dbULL,{45,step,1},generation};
    };
    for(bool next:{false,true}){
        reset();p={};physical=wall(firstWall,7,2);enemy=wall(grabberWall,9,2);
        auto offer=start;offer.id.grab.variant=g::Variant::Wall;
        auto& old=offer.id.grab;old.token=g::HoldGenerations(7,9);
        span.Bind(old,c.actor,physical,101,false);span.pair=old.token;
        span.End();physical=wall(rebuiltWall,8,3);auto current=old;
        current.token=liveToken=g::HoldGenerations(8,9);
        span.Bind(current,c.actor,physical,next?102:101,false);
        span.previousPair=std::exchange(span.pair,liveToken);
        g::WitnessHold(p,scope,old,c,physical,enemy,true,span);
        if(next){Check(!p.grab&&!calls,"old delayed offer belongs to a different episode");}
        else Check(!apply(offer)&&calls==1&&p.hold.generation==8,"first usable offer after a missed scan and rebuild");
    }
    std::puts("PASS r655 first delayed offer after a definition gap and rebuild, only on the original episode");
    for(bool next:{false,true})for(bool lost:{false,true})for(bool phaseFirst:{false,true}){
        reset();p={};physical=wall(firstWall,7,2);enemy=wall(grabberWall,9,2);
        auto accepted=start;accepted.id.grab.variant=g::Variant::Wall;
        auto& grab=accepted.id.grab;grab.token=g::HoldGenerations(7,9);
        liveToken=grab.token;const auto loop=span.Bind(grab,c.actor,physical,101,false);
        g::WitnessHold(p,scope,grab,c,physical,enemy,true,span);
        if(!lost){unreadable=true;reason(apply(accepted),"victim controller unreadable");unreadable=false;}
        if(next)span.End();
        physical=wall(rebuiltWall,8,3);
        auto offered=grab;liveToken=offered.token=g::HoldGenerations(8,9);
        const auto fresh=span.Bind(offered,c.actor,physical,next?102:101,false,!next);
        Check((fresh==loop)==!next,"recorded hold lifetime");
        if(next)reason(apply(accepted),"physical hold ended");
        g::WitnessHold(p,scope,offered,c,physical,enemy,true,span);
        m=accepted;
        if(phaseFirst){
            m.step=g::Step::Phase;m.draws[1].clip=grab.Stock(m.family).clips[1];
            m.draws[1].phase=.06f;m.received=tick;m.age=0;
        }
        if(next){
            reason(apply(m),"no matching physical grab witness");Check(!calls,"no old abort on second grab");
            m.id.grab=offered;++m.id.press;
        }
        if(const auto why=apply(m))throw std::runtime_error(why);
        Check(calls==1&&p.hold.generation==8&&p.enemyGeneration==9,"current generation on verified exit");
        const g::SaveBinding saved{m.id,p.cast,p.loop};
        g::Live scan{offered,c};
        Check(saved.SameHold(scan,span),"saved press survives the earlier 8/9 scan");
        auto another=span;++another.grab.token;
        Check(!saved.SameHold(scan,another),"a second grab cannot keep the witness");
        ++scan.cast.actor[1].handle.generation;
        Check(!saved.SameHold(scan,span),"a new victim life cannot keep the witness");
    }
    std::puts("PASS r675 accepted 7/9 save survives 8/9 only for the same hold and lives");
    std::puts("PASS r655 B5 continuous wall 7/9 to 8/9, lost START and unreadable START, true second hold and new press");
    reset();unreadable=true;reason(apply(start),"victim controller unreadable");unreadable=false;
    Check(!apply(Sample(0))&&calls==1,"fresh phase after failed START reading");
    for(const unsigned path:{11u,90u,211u})for(const unsigned extraDelay:{0u,70u,200u}){
        reset();m=Sample(3);m.received=tick+path+extraDelay;
        reason(apply(m),"release only");Check(!calls,"no redated release may abort");
    }
    reset();Check(!apply(start,start.received+334),"350 ms START age independent of ping");
    reset();reason(apply(start,start.received+335),"signed victim start expired");
    reset();Check(!apply(start,start.received+11)&&p.freed,"late echo cannot gate START");
    for(unsigned i:{0,1,2,3})Check(apply(Sample(i))!=nullptr&&calls==1,"no repeated exit");
    std::puts("PASS r655 B4 play1 releases after 11/90/211 ms plus 0/70/200 ms never free, B6 late echo cannot gate START");
    reset();
    const auto during=[&](Id attacker,auto& visit){
        feedback::HitFrame frame{};frame.runnerPair.attacker.id=attacker;
        using Call=std::remove_reference_t<decltype(visit)>;
        feedback::activeHit.Within(&frame,[](void* ptr){(*static_cast<Call*>(ptr))();},&visit);
    };
    auto inside=[&]{reason(apply(start),"victim down or hit in progress");};
    auto outer=[&]{inside();during(runner+1,inside);inside();};
    during(runner,outer);during(runner+2,inside);
    Check(!p.deadline&&!calls&&!apply(start,start.received+16)&&calls==1,"all attackers clear before rescue");
    std::puts("PASS r655 nested hits and a third infected block START through the last callback, next usable tick exits");

    for(auto* b:moved)b->canonical[1]=b->seatAlias[1]=b->targetAlias[1]=b->address;
    set(helper,helperGen,helper.id);set(e,enemyGen,enemyId);
    f::Store(f::mem::game+0x41227c0,helper.Seat());
}
inline void Run(){
    f::NativeBoundary(&Boundary);
}
}
