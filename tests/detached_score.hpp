#pragma once
#include "failed_results_return.hpp"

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

inline void Run(){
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
