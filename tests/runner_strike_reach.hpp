#pragma once
#include "runner_windup_selection.hpp"
#include <memory>

namespace runner_strike_reach_tests {
namespace vr=standalone::victim_roots;
namespace arc=standalone::infected_archetype;
using vr::Action;
using vr::Id;
using Position=std::array<float,3>;
constexpr unsigned Slot=19;
constexpr Id StalkerSpawner=arc::Sid("npc-infected-stalker-1");

struct Trial {
    r88_swing_tests::Endpoint guest{false,11,8000},host{true,17,90000};
    vr::Pair pair{};
    vr::Move opening{};
    vr::HostRoot mirror{};
    Action parent{},live{},remote{};
    vr::Lineage child{19,3,8};
    Id strike{};
    vr::SwingPositions measured{},journal{};
    unsigned cancels{},ends{},stockStarts{},hostStarts{},hostCancels{},notes{};
    bool queue=true,controllerReadable=true;
    vr::Owner saved=vr::sources[Slot];
    vr::RefusedStrike savedRefusal=vr::refusedStrikes[Slot];

    Trial(Id windup,Id next,const Position& enemy,const Position& victim,Id spawner=standalone::runner_swing::Spawner):strike(next){
        for(const auto& adv:host.Send())guest.Receive(adv);
        auto m=r88_swing_tests::OpeningMove();
        m.name=windup;m.spawner=spawner;
        opening=r88_swing_tests::Deliver(guest,host,m,false);
        pair.enemy={6,4,2,m.spawner,m.guestId,0};pair.peer=m.hostId;
        pair.attacker.id=m.guestId;pair.defender.id=89;
        pair.attackerBody=1000;pair.defenderBody=2000;
        parent={1001,windup,{19,2,8},7};live=parent;
        vr::sources[Slot]={guest.scope,guest.now,opening,pair,parent,guest.Link(),guest.now};
        vr::refusedStrikes[Slot]={};
        measured.begin=guest.now;measured.end=guest.now;measured.enemy=enemy;measured.player=victim;
        Apply(opening);
        guest.now+=450;host.now+=450;
    }
    ~Trial(){vr::sources[Slot]=saved;vr::refusedStrikes[Slot]=savedRefusal;}
    vr::EndResult Apply(const vr::Move& m){
        return mirror.Apply(host.scope,m,pair,[&]{
            ++hostStarts;remote=m.phase.index?Action{3002,m.name,child,9}:Action{3001,m.name,{19,2,8},8};
            return vr::Submission{remote,false,host.now};
        },[&]{return std::optional{remote};},[&](Action action){
            Check(action==remote,"signed END releases the host's exact action");
            ++hostCancels;remote={};return vr::EndResult::Ended;
        },{},host.now);
    }
    bool End(vr::Owner& owner){
        ++ends;
        return vr::FinishOwner(owner,guest.now,"physical victim beyond first-strike reach",0,[&](const vr::Move& m){
            return queue?guest.wire.Publish(guest.scope,guest.now,m):Id{};
        },true);
    }
    bool Decide(vr::Route route=vr::Route::LocalGuest){
        return vr::CheckGuestStrikeReach(route,Slot,guest.scope,pair,strike,child,
            [&](Action& a){a=live;return controllerReadable;},[&](const vr::Move& root){
                return vr::MeasureSwingBodies(root,pair,guest.Link(),0,[&]{return measured.begin!=0;},
                    [&](auto actor,Position& at){at=actor==pair.attackerBody?measured.enemy:measured.player;return true;},
                    [&]{return guest.now;});
            },
            [&](const Action& action){Check(action==live,"native cancel selects only this windup generation");++cancels;live={};return true;},
            [&](vr::Owner& owner){return End(owner);},[&](const vr::Move& m,const char*,const vr::SwingPositions& positions){
                Check(m.episode==opening.episode,"journal identifies the signed opening");
                ++notes;journal=positions;
            });
    }
    void Complete(bool refused,bool hostAlreadyIdle=false){
        Check(notes==1&&journal.strikeReach.has_value(),"journal each decision at selection");
        if(!refused){
            vr::Move phase{};
            Action accepted{1002,strike,child,9};
            const auto result=vr::CommitForVictim(false,[&]{++stockStarts;return accepted.instance;},[]{},[&](auto){
                Check(vr::AdvanceOwner(opening,parent,child,accepted,phase),"ordinary stock continuation belongs to opening");
            });
            Check(result&&phase.phase.index==1,"allow invokes the stock strike constructor");
            const auto next=r88_swing_tests::Deliver(guest,host,phase,false);
            Apply(next);
            Check(!cancels&&!ends&&hostStarts==2&&!hostCancels&&remote.name==strike,"host plays the signed first strike");
            return;
        }
        Check(!stockStarts&&ends==1&&cancels==1,"refusal ends the native windup before a new strike starts");
        if(!queue){
            Check(vr::sources[Slot].move.ended,"terminal decision survives a full outgoing queue");
            queue=true;Check(End(vr::sources[Slot]),"retry the same signed end");
        }
        const auto packets=guest.Send(false);
        Check(packets.size()==1,"only one terminal stage on wire");
        for(auto& packet:packets){host.Receive(packet);host.Receive(packet);}
        const auto terminal=host.TakeOne();
        Check(terminal.episode==opening.episode&&!terminal.phase.index&&terminal.name==opening.name&&
            terminal.ended&&terminal.playedMs==(standalone::r97_melee::TimedRunnerSwing(opening)?450u:0u),
              "host receives the stock timing for the signed windup end");
        if(hostAlreadyIdle)remote={};
        const auto endResult=hostAlreadyIdle?vr::EndResult::AlreadyEnded:vr::EndResult::Ended;
        Check(Apply(terminal)==endResult&&mirror.closed&&hostStarts==1&&hostCancels==(hostAlreadyIdle?0u:1u),
              "host releases the matching windup without constructing a strike");
        Check(Decide()&&cancels==1&&notes==2,"repeated refused child cannot reopen the guest or abort twice");
        auto late=opening;late.name=strike;late.phase={opening.name,opening.name,1};
        Apply(late);
        Check(hostStarts==1&&!remote.instance,"terminal host episode rejects a late strike");
    }
};

inline void Register(){
    if(arc::Runner(standalone::runner_swing::Spawner)&&arc::Stalker(StalkerSpawner))return;
    arc::registry.Begin(114);
    arc::registry.Observe(114,StalkerSpawner,arc::Sid("infected-stalker"));
    arc::registry.Observe(114,standalone::runner_swing::Spawner,arc::Sid("infected-runner"));
}
inline void Run(){
    Register();
    const auto family=vr::RunnerSwings.front();
    for(const auto& swing:vr::RunnerSwings){
        Trial boundary{swing.idle,swing.strike,{0,0,0},{0,3.f,0}};
        boundary.Complete(boundary.Decide());Check(boundary.stockStarts==1,"inclusive three-dimensional boundary");
        Trial distant{swing.running,swing.strike,{0,0,0},{2,2,2}};
        const bool refused=distant.Decide();Check(refused,"diagonal distance exceeds reach");distant.Complete(refused);
    }
    for(const auto& sweep:standalone::stalker_swings::Sweeps){
        Trial boundary{sweep.approach,sweep.strike,{0,0,0},{0,0,3},StalkerSpawner};
        boundary.Complete(boundary.Decide());
        Trial outside{sweep.idle,sweep.strike,{0,0,0},{0,0,3.5f},StalkerSpawner};
        outside.queue=false;
        const bool refused=outside.Decide();
        Check(refused&&outside.journal.strikeReach->limit==3.f,"stock stalker first sweep exceeds its authored reach");
        outside.Complete(refused,sweep.strike==standalone::stalker_swings::LeftUp.strike);
        Trial combo{sweep.idle,sweep.combo,{0,0,0},{0,0,4},StalkerSpawner};
        auto& control=vr::sources[Slot];
        control.move.name=sweep.tell;
        control.move.phase={sweep.idle,sweep.strike,2};
        control.action.name=sweep.tell;
        Check(standalone::r97_melee::StalkerStage(control.move)&&!combo.Decide()&&!combo.notes,
              "a stalker follow-up does not inherit first-sweep reach");
        Trial wrongKind{family.idle,sweep.strike,{0,0,0},{0,0,4}};
        Check(!wrongKind.Decide()&&!wrongKind.notes,"a stock sweep must belong to the bound infected kind");
    }
    vr::SwingPositions bodies{};bodies.begin=1;bodies.player={0,0,3.2f};
    using standalone::runner_swing::NamedMetres;
    Check(vr::OutsideStrikeReach(vr::MeasureStrikeReach(bodies,NamedMetres("move-2.5m-strike")))&&
          vr::OutsideStrikeReach(vr::MeasureStrikeReach(bodies,NamedMetres("move-4m-strike"))),"stock reach cannot exceed three metres");
    for(float metres:{2.99f,3.f,3.01f}){
        bodies.player={0,0,metres};
        for(float limit:{2.5f,3.f,4.f})
            Check(vr::OutsideStrikeReach(vr::MeasureStrikeReach(bodies,limit))==(metres>(std::min)(3.f,limit)),
                  "r796 stock distance and three metre ceiling");
    }
    bodies.player={0,0,3.2f};
    auto fallback=vr::MeasureStrikeReach(bodies,NamedMetres("move-combo"));
    Check(fallback.limit==3.f&&std::string_view(fallback.source)=="3 m fallback"&&vr::OutsideStrikeReach(fallback),
          "an unlabelled move uses the proven fallback");
    {
        Trial t{family.idle,family.strike,{0,0,0},{0,0,4}};
        t.queue=false;const bool refused=t.Decide();Check(refused,"distant queued windup");t.Complete(refused);
    }
    {
        Trial t{family.idle,family.strike,{0,0,0},{4,0,0}};
        for(auto route:{vr::Route::LocalHost,vr::Route::HostOffer,vr::Route::RemoteGuest,vr::Route::Stock})
            Check(!t.Decide(route)&&!t.notes,"only the physical guest decides");
        t.live.generation++;Check(!t.Decide()&&!t.cancels,"a reused allocation cannot be cancelled");
        Check(t.journal.strikeReach->distance==4.0 &&
              std::string_view(t.journal.strikeReach->predecessor)=="live windup mismatch" && !t.ends,
              "bound bodies can be measured with a reused controller and no signed end");
        t.live=t.parent;t.child.context++;Check(!t.Decide(),"a different selected sequence stays independent");
        Check(t.journal.strikeReach->distance==4.0 &&
              std::string_view(t.journal.strikeReach->predecessor)=="selected sequence mismatch" && !t.ends,
              "a distant measurement on another sequence cannot cancel the stock strike");
        t.measured.begin=0;
        Check(!t.Decide()&&!t.journal.strikeReach->distance&&!t.ends,"unknown lineage and unavailable bodies stay unmeasured");
        t.child.context--;t.measured.begin=0;Check(!t.Decide()&&!t.journal.strikeReach->distance,"unreadable roots leave stock in control");
        t.measured.begin=1;t.measured.player[0]=std::numeric_limits<float>::quiet_NaN();
        Check(!t.Decide()&&!t.journal.strikeReach->distance,"a nonfinite root cannot veto");
    }
    {
        Trial t{family.idle,family.strike,{0,0,0},{4,0,0}};
        t.live={};Check(t.Decide()&&!t.cancels&&t.ends==1,"detached but signed predecessor refuses child without a native abort");
    }
    {
        Trial t{family.idle,family.strike,{0,0,0},{4,0,0}};
        vr::sources[Slot].action.lineage={};Check(t.Decide(),"late-assigned native lineage");
        const auto source=t.journal.strikeReach->source;
        Check(std::string_view(source)=="stock move","the journal identifies the authored move range");
        auto log=std::make_unique<vr::History>();
        log->Note(t.opening,"guest-strike-reach",t.guest.Link(),0,"outside reach, first strike refused",t.strike,t.journal);
        const auto json=log->Json(vr::HistoryKind::Ordinary);
        Check(json.find("\"source\":\"stock move\"")!=std::string::npos&&json.find("\"distanceMetres\":4.")!=std::string::npos&&
              json.find("\"signedEndQueued\":true")!=std::string::npos,"ordinary history retains the measured decision and signed outcome");
        ++t.opening.episode;t.live=t.parent;++t.live.generation;
        vr::sources[Slot]={t.guest.scope,t.guest.now,t.opening,t.pair,t.live,t.guest.Link(),t.guest.now};
        t.measured.player={1,0,0};
        Check(!t.Decide()&&t.cancels==1,"a new signed opening on the same runner gets its own reach check");
        t.strike=vr::RunnerSwings[1].strike;
        Check(!t.Decide()&&t.cancels==1,"a different child cannot inherit the refusal");
    }
    {
        Trial t{family.idle,family.strike,{0,0,0},{4,0,0}};
        unsigned checks{};
        auto sample=vr::MeasureSwingBodies(t.opening,t.pair,t.guest.Link(),0,[&]{return ++checks==1;},
            [&](auto actor,Position& at){at=actor==t.pair.attackerBody?t.measured.enemy:t.measured.player;return true;},
            [&]{return t.guest.now;});
        Check(checks==2&&!vr::MeasureStrikeReach(sample,3.f).distance,"rebinding during a read discards both positions");
    }
    std::cout<<"PASS measures bound strike participants independently of cancellation authority\n";
    std::cout<<"PASS physical guest checks first-strike reach and signs the exact windup end for the host\n";
}
inline void Replay(bool controllerReadable=true){
    Register();
    std::string revision;Id episode{},opening{},strike{};Position runner{},victim{};unsigned count{};
    while(std::cin>>revision>>episode>>opening>>strike>>runner[0]>>runner[1]>>runner[2]>>victim[0]>>victim[1]>>victim[2]){
        const bool stalker=standalone::stalker_swings::FirstStrike(opening)==strike && strike;
        Check(stalker||(strike&&vr::RunnerStrikeFor(opening)==strike),"archive rows link the same stock opening and first strike");
        Trial t{opening,strike,runner,victim,stalker?StalkerSpawner:standalone::runner_swing::Spawner};
        t.controllerReadable=controllerReadable;
        const bool refused=t.Decide();
        const double distance=t.journal.strikeReach->distance.value();
        if(!controllerReadable){
            Check(!refused&&!t.ends&&!t.cancels&&std::string_view(t.journal.strikeReach->predecessor)=="current action unreadable",
                  "a preselection measurement alone cannot end the signed windup");
            // The earlier archive poll saw a new instance playing the same step.
            Trial replaced{opening,strike,runner,victim,stalker?StalkerSpawner:standalone::runner_swing::Spawner};
            ++replaced.live.instance;
            const bool stopped=replaced.Decide();
            Check(!stopped&&!replaced.ends&&!replaced.cancels&&replaced.journal.strikeReach->distance==distance&&
                  std::string_view(replaced.journal.strikeReach->predecessor)=="live windup mismatch",
                  "a replacement at the same step can be measured without cancelling it");
            replaced.Complete(stopped);
        }
        Check(std::string_view(t.journal.strikeReach->source)=="stock move"&&t.journal.strikeReach->limit==3.f,
              "the archived child resolves its own authored size");
        t.Complete(refused);++count;
        std::cout<<revision<<' '<<episode<<' '<<distance<<' '<<(refused?"windup-end":"strike")<<'\n';
    }
    Check(std::cin.eof()&&count,"read complete archived transitions");
}
}
