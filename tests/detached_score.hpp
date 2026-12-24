#pragma once
#include "failed_results_return.hpp"
#include "post_flow_release.hpp"
#include <future>

namespace detached_score_tests {
using namespace failed_results_tests;
using failed_results_tests::Check;

struct Surface : MenuFixture {
    int pending{};
    bool Pending(Id,int& n){n=pending;return readable;}
};
struct LocalExit {
    Id token{};
    bool ready{true},missing{true},quitOk{true};
    unsigned calls{};
    bool TaskReady()const{return ready;}
    bool Detached(Id intent)const{return intent==token&&missing;}
    bool Quit(){++calls;return quitOk;}
};

inline void RecordedStackLoss() {
    namespace trace = fb::retirement;
    struct Sample { Id ready, removal, lastReady, missing, lastMissing; };
    for (const auto& row : {Sample{862114656,862121359,862121359,862121562,862125625},
                            Sample{258915703,258922390,258922203,258922406,258925859}}) {
        fb::DetachedScoreInput input;
        input.Sample(fb::ScoreSurface::Scores);
        Check(!input.Press(true, false, [] { return false; }), "ready scores claimed input");
        Check(row.ready <= row.lastReady && row.lastReady <= row.removal && row.removal < row.missing,
              "recorded partner observation outside final score interval");
        // Losing the partner alone must never consume the stock Next.
        Check(!input.Press(true, true, [] { return false; }), "partner loss stole stock Next");
        input.Sample(fb::ScoreSurface::Missing);
        Check(!input.Press(true, true, [] { return true; }), "held key escaped a missing stack");
        Check(!input.Press(true, false, [] { return true; }), "release escaped a missing stack");
        Check(row.missing <= row.lastMissing && input.Press(true, true, [] { return true; }),
              "detached stack refused fresh Next");
    }

    alignas(16) std::array<std::byte, 0xa0> body{};
    std::array<Id, 8> slot{};
    slot[1] = reinterpret_cast<Id>(body.data());
    trace::Handle stack{reinterpret_cast<Id>(slot.data()), 9, 0};
    std::memcpy(body.data()+0x80, &stack.slot, sizeof(stack.slot));
    std::memcpy(body.data()+0x94, &stack.generation, sizeof(stack.generation));
    trace::Watch w{};
    w.parents[0] = stack;
    w.parents[1] = {16, 2, 0};
    w.page = {32, 3, 0};
    w.partner = {48, 4, 0};
    Check(w.Match(trace::Identity(slot[1])) == 1 && w.Match(w.parents[1]) == 2 &&
          w.Match(w.page) == -1 && w.Match(w.partner) == -2, "retirement target not identified");
    Check(w.Match({stack.slot, 10, 0}) == 0 && !w.Match({}), "stale generation identified");
    Check(trace::Live(stack) == 1 && trace::Live({stack.slot, 10, 0}) == 0 &&
          trace::Live({}) == -1, "unregistered live, replaced and unreadable stacks confused");
    body[0xc] = std::byte{1};
    Check(trace::Live(stack) == 0, "retired score stack classified live");
    std::puts("PASS r422 recorded host and guest score loss preserves stock input and distinguishes retired stack generations");
}

inline void PartnerHudCleanup() {
    namespace trace = fb::retirement;
    struct Process {
        alignas(16) std::array<std::byte, 0xa0> body{};
        std::array<Id, 8> slot{};
        trace::Handle Bind(unsigned generation) {
            slot[1] = reinterpret_cast<Id>(body.data());
            trace::Handle h{reinterpret_cast<Id>(slot.data()), generation, 0};
            std::memcpy(body.data()+0x80, &h.slot, sizeof(h.slot));
            std::memcpy(body.data()+0x94, &h.generation, sizeof(h.generation));
            return h;
        }
    };
    for (const auto generation : {17182u, 14831u, 149040u, 167525u}) {
        Process local, partner, root, stack, page;
        trace::Watch watch{};
        watch.local = local.Bind(1);
        watch.partner = partner.Bind(generation);
        watch.partnerBody = partner.slot[1];
        watch.parents[1] = root.Bind(2);
        watch.parents[0] = stack.Bind(3);
        watch.page = page.Bind(4);
        partner.body[0xc] = std::byte{1};
        auto keeps = [&] { return trace::PartnerScoreHud(watch, partner.slot[1], watch.local, watch.parents[1]); };
        Check(keeps(), "dying partner discarded live seat scores");
        Check(!trace::PartnerScoreHud(watch,local.slot[1],watch.local,watch.parents[1]) &&
              !trace::PartnerScoreHud(watch,partner.slot[1],watch.local,watch.parents[0]),
              "unrelated player or switched HUD suppressed cleanup");
        page.body[0xc] = std::byte{1};
        Check(!keeps(), "retired score page suppressed cleanup");
        page.body[0xc] = std::byte{};
        watch.token = 2;
        trace::current = watch;
        partner.body[0xc] = std::byte{};
        trace::visibleScoreToken.store(0);
        trace::Snapshot(2,partner.slot[1]);
        Check(!trace::TakeRetirement(partner.slot[1]).token, "completed score flow armed retirement");
        trace::visibleScoreToken.store(2);
        trace::Snapshot(2,partner.slot[1]);
        partner.body[0xc] = std::byte{1};
        Check(!trace::TakeRetirement(local.slot[1]).partnerBody, "local destructor consumed partner witness");
        const auto saved = trace::TakeRetirement(partner.slot[1]);
        Check(saved.partner == watch.partner && !trace::TakeRetirement(partner.slot[1]).partnerBody,
              "partner destruction witness not consumed exactly once");
        partner.Bind(0);
        Check(!keeps() && trace::PartnerScoreHud(saved, partner.slot[1], watch.local, watch.parents[1], true),
              "retail generation clearing lost the witnessed score owner");
        partner.body[0xc] = std::byte{};
        Check(!trace::PartnerScoreHud(saved,partner.slot[1],watch.local,watch.parents[1],true),
              "live body with zero generation accepted");
        partner.body[0xc] = std::byte{1};
        partner.Bind(generation+1);
        Check(!trace::PartnerScoreHud(saved,partner.slot[1],watch.local,watch.parents[1],true),
              "recycled generation matched a retirement witness");
        Check(!keeps(), "reused player body suppressed cleanup");
    }
    trace::current = {};
    trace::visibleScoreToken.store(0);
    std::puts("PASS r437 witnessed partner retirement survives stock generation clearing");
    std::puts("PASS r428 retiring the second playable preserves only the live local score HUD");
}

namespace won_board {
namespace trace=fb::retirement;
namespace re=trace::run_end;
using H=trace::Handle;
using E=eo::Event;
using won_return_tests::Timeline;

struct Process {
    alignas(16) std::array<std::byte,0x5530> data{};
    std::array<Id,8> slot{};
    Id Body()const{return reinterpret_cast<Id>(data.data());}
    H Bind(unsigned generation,unsigned seat=0){
        slot[1]=Body();
        H h{reinterpret_cast<Id>(slot.data()),generation};
        std::memcpy(data.data()+0x80,&h.slot,sizeof(h.slot));
        std::memcpy(data.data()+0x94,&generation,sizeof(generation));
        std::memcpy(data.data()+0x5528,&seat,sizeof(seat));
        return h;
    }
};

enum class Trial { Baseline, Normal, Cleared, Quiet, Expired, Finished, NoKill, NoCleanup,
    WrongBody, ClearedLive, NewBody, Recycled, OtherRoot, DeadRoot, MissingRoot, ReplacedLocal,
    DeadLocal, ReplacedSecond, OtherCaller, OtherStart, NewAttempt, StaleToken, Abandoned,
    Failed, ObjectiveFailed, Completed, MidRun, Menu, SceneExit, Duplicate, Twice, BusyKill,
    BusyDestroy, BusyCleanup, ChangedAtKill, Unreadable, Count };

struct Board {
    static inline Board* live{};
    static inline Id serial{};
    Process oldLocal,local,partner,other,oldHud,newHud,stack;
    Flow flow;
    H hud{},menu{},seat{},copy{};
    Trial trial{};
    unsigned forwarded{},destructors{},trees{},presses{};
    Id token{},ticket{};
    bool hub{};
    static re::View View(){
        return {re::ResultsTicket(live->flow),live->seat,live->copy,re::Root(),live->hub};
    }
    static bool Stack(H& h){h=live->menu;return h.slot!=0;}
    static void __fastcall Cleanup(){
        ++live->forwarded;
        live->hud={};live->menu={};
        SetLastError(117);
    }
    static void __fastcall Kill(Id body){
        Check(body==live->partner.Body(),"unexpected tree");
        ++live->trees;
        live->partner.data[0xc]=std::byte{1};
    }
    template<class F> static void Busy(F operation){
        // A different thread owns the watch while this callback runs.
        std::promise<void> locked,release;
        auto worker=std::async(std::launch::async,[&]{
            std::lock_guard hold(re::guard.mutex);
            locked.set_value();release.get_future().wait();
        });
        locked.get_future().wait();
        operation();
        release.set_value();worker.get();
    }
    static Id __fastcall Destroy(Id body){
        ++live->destructors;
        const bool old=body==live->oldLocal.Body();
        const auto mode=old?Trial::Normal:live->trial;
        const auto caller=trace::mem::game+standalone::retail::destroyHudReturn+(mode==Trial::OtherCaller?1:0);
        auto clean=[&]{trace::DispatchHud(caller,View);};
        if(mode==Trial::BusyCleanup)Busy(clean);
        else if(mode!=Trial::NoCleanup)clean();
        if(mode==Trial::Twice)clean();
        return body;
    }
    void Notice(E event,Id now){
        eo::Sample s{now,6};
        s.player.handle=seat.slot;s.player.generation=seat.generation;
        s.partner.handle=copy.slot;s.partner.generation=copy.generation;
        re::Event(event,eo::journal.Active());
        eo::journal.Note(token,event,s);
    }
    bool StockResults(const Timeline& t){
        // Modeled stock sequence. A missing root leaves the board without a
        // background, a Statistics page or a handler for either physical Next.
        fb::ResultInputs r{};
        r.post=Sid("show-score");
        if(!re::Root().slot)return fb::ResultForeground(r)==Foreground::Scores;
        menu=stack.Bind(85);
        Check(fb::ResultForeground(r)==Foreground::Stranded,"empty background accepted Next");
        Notice(E::Statistics,t.hub+1000);
        r.scoreVisible=true;r.hasRunTab=true;r.waitingAnimation=true;
        Check(fb::ResultForeground(r)==Foreground::Stranded,"Next before the animations");
        r.waitingAnimation=false;r.allowContinue=true;
        fb::DetachedScoreInput detached;
        detached.Sample(fb::ScoreSurface::Scores);
        for(int i=0;i<2;++i){
            Check(fb::ResultForeground(r)==Foreground::Scores&&!fb::lifetime.Active()&&
                !detached.Press(true,true,[]{return true;}),"stock Next unavailable or stolen");
            ++presses;
            if(!r.postRun){r.hasRunTab=false;r.postRun=true;}
            else Notice(E::PostFlow,t.hub+3000);
        }
        flow.Observe(Scene::Menu,false,false);
        re::SceneChanged(Scene::Menu,re::ResultsTicket(flow),0,eo::journal.Active());
        return r.postRun&&!flow.Paired()&&!re::observing.load();
    }
    void Run(const Timeline& t,bool guest,bool setup,Trial mode,unsigned transition=0){
        live=this;trial=mode;
        flow=won_return_tests::Joined(guest,setup);
        ticket=flow.Attempt();
        trace::mem::game=reinterpret_cast<Id>(&hud)-standalone::retail::sharedHudHandle;
        seat=oldLocal.Bind(t.oldLocal);copy=partner.Bind(t.partner,1);hud=oldHud.Bind(75);
        eo::journal.Begin(ticket,6,++serial,{t.score-100,6},guest);
        token=eo::journal.Active();
        if(transition)re::Event(E::Score,token,ticket,6);
        Notice(E::Score,t.score);
        if(mode==Trial::MidRun){Notice(E::Statistics,t.score+50);Notice(E::PostFlow,t.score+100);}
        Check(trace::DestroyPlayer(oldLocal.Body())==oldLocal.Body()&&forwarded==1&&!hud.slot&&GetLastError()==117,
            "unloading the old local player lost stock cleanup");
        if(transition){
            re::SceneChanged(Scene::Menu,ticket,6,token,Scene::Loading);
            Check(re::scored==token,"published loading lost the score");
            if(transition==2)re::scored=0;
        }
        seat=local.Bind(t.local);hud=newHud.Bind(76);hub=true;
        flow.Observe(Scene::Hub,true,mode!=Trial::Quiet);
        Notice(E::Hideout,t.hub);
        if(transition){
            re::FirstHub(t.hub,ticket,6,token,copy,seat);
            re::SceneChanged(Scene::Hub,ticket,6,token);
        }
        const auto key=transition?re::Release(true,false,ticket,6,{token,ticket,6},copy,seat,eo::journal):
            re::FirstRelease(true,false,ticket,6,{token,ticket,6},copy,seat,eo::journal);
        if(transition)Check(re::scored==token&&!re::Release(true,false,ticket,6,{token,ticket,6},copy,seat,eo::journal).token,
            "lost result or second release");
        Check((mode==Trial::MidRun)==!key.token,"wrong scored return admission");
        if(mode!=Trial::Baseline&&key.token)re::Arm({key,partner.Body(),copy,seat},View());
        Check(!menu.slot&&!fb::lifetime.Active(),"fixture already showed a failed score page");
        if(mode==Trial::Expired||mode==Trial::Finished){
            if(mode==Trial::Expired)flow.Tick(t.hub+1,true);else flow.RemoteLeave(false,true);
            eo::journal.Suspend();
            re::SceneChanged(Scene::Hub,re::ResultsTicket(flow),0,0);
        }
        if(mode==Trial::MissingRoot)hud={};
        if(mode==Trial::ChangedAtKill)partner.Bind(t.partner+1,1);
        auto kill=[&]{trace::RetireTree(partner.Body(),View);};
        if(mode==Trial::BusyKill)Busy(kill);
        else if(mode!=Trial::NoKill)kill();
        Check(trees==(mode==Trial::NoKill?0u:1u),"tree removal suppressed or repeated");
        if(mode==Trial::MissingRoot)hud=newHud.Bind(76);
        if(mode==Trial::Cleared||mode==Trial::ClearedLive||mode==Trial::NewBody){
            partner.Bind(0,1);partner.slot[1]=0;copy={};
            if(mode==Trial::ClearedLive)partner.data[0xc]=std::byte{};
            if(mode==Trial::NewBody)partner.slot[1]=other.Body();
        }
        if(mode==Trial::Recycled)partner.Bind(t.partner+1,1);
        if(mode==Trial::OtherRoot)hud=newHud.Bind(77);
        if(mode==Trial::DeadRoot)newHud.data[0xc]=std::byte{1};
        if(mode==Trial::ReplacedLocal)seat=other.Bind(t.local+1);
        if(mode==Trial::DeadLocal)local.data[0xc]=std::byte{1};
        if(mode==Trial::ReplacedSecond)copy=other.Bind(t.partner+1,1);
        if(mode==Trial::Unreadable)partner.slot[1]=1;
        if(mode==Trial::OtherStart)re::SceneChanged(Scene::Hub,ticket,7,token);
        if(mode==Trial::NewAttempt)flow.NewRun();
        if(mode==Trial::StaleToken)eo::journal.Begin(ticket,6,++serial,{t.hub+1,6},guest);
        if(mode==Trial::Abandoned)Notice(E::Abandoned,t.hub+1);
        if(mode==Trial::Failed)Notice(E::RunFailed,t.hub+1);
        if(mode==Trial::ObjectiveFailed)Notice(E::ObjectiveFailed,t.hub+1);
        if(mode==Trial::Completed)Notice(E::PostFlow,t.hub+1);
        if(mode==Trial::Menu){flow.Observe(Scene::Menu,false,false);re::SceneChanged(Scene::Menu,0,0,token);}
        if(mode==Trial::SceneExit)re::SceneChanged(Scene::Loading,ticket,6,token);
        const auto player=mode==Trial::WrongBody?local.Body():partner.Body();
        auto destroy=[&]{trace::DestroyPlayer(player);};
        SetLastError(113);
        if(mode==Trial::BusyDestroy)Busy(destroy);else destroy();
        Check(destructors==2,"destructor suppressed");
        if(mode==Trial::Duplicate){
            Check(forwarded==1,"first exact destructor lost its one use");
            destroy();
        }
        if(mode==Trial::Baseline){
            Check(forwarded==2&&!StockResults(t)&&!presses,"unprotected second teardown did not reproduce stuck board");
        }else if(mode>=Trial::Normal&&mode<=Trial::Finished){
            Check(GetLastError()==113&&forwarded==1&&hud.generation==76&&!menu.slot,
                "verified pre-page partner destruction cleared the returning HUD");
            Check(StockResults(t)&&presses==2,"local Statistics, Run or completion missing");
            trace::DestroyPlayer(local.Body());
            Check(forwarded==2&&!hud.slot,"menu teardown retained HUD");
        }else if(mode==Trial::NoCleanup){
            Check(forwarded==1&&hud.slot,"destructor without cleanup changed the HUD");
            trace::DispatchHud(trace::mem::game+standalone::retail::destroyHudReturn,View);
            Check(forwarded==2,"destructor leaked permission to another caller");
        }else Check(forwarded==2&&!hud.slot,"unverified cleanup did not forward exactly once");
        re::End();eo::journal.Suspend();
    }
};
inline void Run(){
    const auto savedBase=trace::mem::game;
    const auto destroy=trace::originalPlayerDestroy;
    const auto cleanup=trace::originalHudCleanup;
    const auto kill=trace::originalKillTree;
    const auto stack=re::readStack;
    const auto ownership=standalone::animation::retained.exchange({});
    const auto history=standalone::interaction_history::enabled.exchange(true);
    trace::originalPlayerDestroy=Board::Destroy;
    trace::originalHudCleanup=Board::Cleanup;
    trace::originalKillTree=Board::Kill;
    re::readStack=Board::Stack;
    for(bool guest:{false,true})for(bool setup:{false,true})for(unsigned i=0;i<2;++i){
        for(int n=0;n<static_cast<int>(Trial::Count);++n)
            std::make_unique<Board>()->Run(won_return_tests::cases[i],guest,setup,static_cast<Trial>(n));
        standalone::interaction_history::enabled=false;
        std::make_unique<Board>()->Run(won_return_tests::cases[i],guest,setup,Trial::Cleared);
        standalone::interaction_history::enabled=true;
    }
    for(bool guest:{false,true})for(bool setup:{false,true})for(unsigned path:{1u,2u})
        std::make_unique<Board>()->Run(won_return_tests::play[guest?0:1].timeline,guest,setup,Trial::Normal,path);
    std::puts("PASS r810 both play6 lives keep seat zero cleanup and one seat one protection with carried or recovered score");
    std::make_unique<Board>()->Run(won_return_tests::cases[0],true,false,Trial::Normal);
    std::ostringstream report;
    re::Write(report);
    Check(report.str().find("\"decision\":\"preserved\"")!=std::string::npos&&
          report.str().find("\"decision\":\"forwarded\"")!=std::string::npos&&
          report.str().find("\"decision\":\"first Statistics\"")!=std::string::npos&&
          report.str().find("\"decision\":\"post complete\"")!=std::string::npos,"return diagnostics missing");
    Board::live=nullptr;re::readStack=stack;
    trace::originalKillTree=kill;trace::originalHudCleanup=cleanup;trace::originalPlayerDestroy=destroy;
    trace::mem::game=savedBase;
    standalone::animation::retained.store(ownership);
    standalone::interaction_history::enabled=history;
    std::puts("PASS r775 both seats reproduce the unprotected board stall and retain one verified HUD through stock Statistics, Run and menu");
    std::puts("PASS r775 wrong lifetimes, reused slots, lost reads, lock contention and duplicate cleanup forward to stock");
}
}

inline void Run(){
    won_board::Run();
    RecordedStackLoss();
    PartnerHudCleanup();
    constexpr Id background=14588459698629383795ull,scores=11848029217151156755ull,cross=17004011091803891288ull;
    Check(fb::WeaponCross==cross,"weapon cross symbol differs from captured stack child");
    Check(fb::PassiveScoreSibling(cross,background,scores,background,false)&&
          fb::PassiveScoreSibling(cross,scores,scores,background,false),"background weapon HUD blocked score sampling");
    Check(!fb::PassiveScoreSibling(cross,cross,scores,background,false)&&
          !fb::PassiveScoreSibling(cross,scores,scores,background,true)&&
          !fb::PassiveScoreSibling(99,scores,scores,background,false),"foreign input admitted as passive HUD");

    // Guest and host local ticks: first background, score, last score, first
    // missing stack and final missing sample. Each remained in show-score.
    struct Timeline {Id token,bg,score,lastScore,missing,last;};
    for(auto row:{Timeline{2,845123281,845124093,845135062,845135265,845154015},
                  Timeline{1,241922406,241923218,241934187,241934390,241948625}}){
        fb::DetachedScoreInput input;
        fb::GuestMenuReturn service;
        LocalExit local{row.token};
        auto press=[&](Id at,bool down){
            return input.Press(true,down,[&]{return at>=row.missing;})?service.DetachedNext(row.token,at,at+1,local):ReturnAction::Wait;
        };
        input.Sample(fb::ScoreSurface::Missing);
        Check(!input.Watching(),"missing stack before statistics armed Next");
        input.Sample(fb::ScoreSurface::Other);
        Check(press(row.bg,false)==ReturnAction::Wait,"background armed exit");
        input.Sample(fb::ScoreSurface::Scores);
        Check(press(row.score,false)==ReturnAction::Wait&&press(row.lastScore,true)==ReturnAction::Wait,"stole stock Next");
        input.Sample(fb::ScoreSurface::Missing);
        Check(input.Watching()&&press(row.missing,true)==ReturnAction::Wait,"carried press triggered exit");
        input.Sample(fb::ScoreSurface::Missing);
        Check(press(row.last,false)==ReturnAction::Wait,"idle time triggered exit");
        local.missing=false;
        Check(press(row.last+1,true)==ReturnAction::Wait,"restored stack lost ownership");
        local.missing=true;press(row.last+2,false);
        local.quitOk=false;
        Check(press(row.last+3,true)==ReturnAction::CallRefused,"native refusal lost");
        local.quitOk=true;
        Check(press(row.last+4,true)==ReturnAction::Wait,"repeat from held key");
        press(row.last+600000,false);
        Check(press(row.last+600001,true)==ReturnAction::MappedNext&&local.calls==2,"late Next did not leave");
        press(row.last+600002,false);
        Check(press(row.last+600003,true)==ReturnAction::Wait&&local.calls==2,"duplicate menu request");
    }
    fb::DetachedScoreInput betweenSamples;
    betweenSamples.Sample(fb::ScoreSurface::Scores);
    betweenSamples.Press(true,false,[]{return false;});
    Check(betweenSamples.Press(true,true,[]{return true;}),"press during stack loss before next VM sample was missed");
    Surface nav;
    Check(fb::EmptyInputStacks(nav,1,2),"empty input stacks blocked exit");
    nav.pending=1;Check(!fb::EmptyInputStacks(nav,1,2),"pending page dismissed");
    nav.pending=0;nav.Open(8);Check(!fb::EmptyInputStacks(nav,0,2),"active menu dismissed");
    nav.Close();nav.readable=false;Check(!fb::EmptyInputStacks(nav,1,1),"unreadable stack accepted");

    for(bool guest:{false,true}){
        Flow flow;
        if(guest)Join(flow,1);
        else {flow.AcceptHost(true,true,1);flow.Observe(Scene::Hub,true,true);}
        const auto ticket=flow.Attempt();
        Check(fb::FailedAttempt(flow,ticket),"joined seat lost its local Next");
        flow.RemoteLeave();
        Check(fb::FailedAttempt(flow,ticket),"peer departure lost local Next");
        flow.NewRun();Check(!fb::FailedAttempt(flow,ticket),"old failed board claimed a new attempt");
    }
    LocalExit local{2};
    fb::GuestMenuReturn service;
    Check(service.DetachedNext(2,100,301,local)==ReturnAction::Wait&&
          service.DetachedNext(1,300,301,local)==ReturnAction::Wait&&!local.calls,"stale or foreign Next accepted");
    std::puts("PASS r411 both recorded failed score stacks retain a fresh local Next after the HUD disappears");
}
}
