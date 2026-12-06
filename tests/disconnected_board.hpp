#pragma once
#include "../src/disconnected_failed_board.hpp"
#include "../src/guest_failed_scores.hpp"
#include "../src/encounter_outcome.hpp"
#include <cstdio>
#include <stdexcept>

namespace r265_disconnected_board_tests {
inline void RequireBoard(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
inline native_join::Flow JoinedGuest(){
    using namespace native_join;
    Flow flow;
    flow.Join(true,true,10);const auto original=flow.Attempt();
    flow.Available(original,true,true);flow.CharacterConfirmed(12);flow.Connected(original,13);
    flow.Rules(original,true,true,14);flow.StartRun();flow.Observe(Scene::Hub,true,true);
    return flow;
}
inline void Run(){
    namespace fb=standalone::failed_board;
    namespace score=fb::guest_scores;
    namespace eo=standalone::encounter_outcome;
    using native_join::Scene;
    const auto activeGuest=JoinedGuest();
    auto guest=activeGuest;const auto ticket=guest.Attempt();
    RequireBoard(!fb::DisconnectedGuestAttempt(guest,false,false,false),"paired guest could leave through offline fallback");
    guest.Tick(15000,true);
    const auto ended=fb::DisconnectedGuestAttempt(guest,false,false,false);
    RequireBoard(ended==ticket&&ticket==1,"recorded r263 joined guest disconnect lost its previous attempt");
    RequireBoard(!fb::DisconnectedGuestAttempt(guest,true,false,false)&&!fb::DisconnectedGuestAttempt(guest,false,true,false)&&
                 !fb::DisconnectedGuestAttempt(guest,false,false,true),"a live session, fresh peer or modal allowed offline exit");
    auto notified=activeGuest;notified.RemoteLeave();
    RequireBoard(fb::DisconnectedGuestAttempt(notified,false,false,false)==ticket,"authenticated remote leave lost local ownership");
    auto voluntary=activeGuest;voluntary.Leave();
    RequireBoard(!fb::DisconnectedGuestAttempt(voluntary,false,false,false),"voluntary leave became a peer failure");
    native_join::Flow host;host.AcceptHost(true,true,12);host.Observe(Scene::Hub,true,true);host.RemoteLeave();
    RequireBoard(!fb::DisconnectedGuestAttempt(host,false,false,false),"host was admitted to guest-only exit");
    native_join::Flow half;half.Join(true,true,1);half.Fail(half.Attempt(),native_join::Failure::Disconnected);
    RequireBoard(!fb::DisconnectedGuestAttempt(half,false,false,false),"never-joined attempt acquired failed-run ownership");
    eo::Journal journal;eo::Sample event{};event.liveSequence=1;
    journal.Begin(ticket,1,29,event);const auto episode=journal.Active();
    journal.Note(episode,eo::Event::RunFailed,event);
    RequireBoard(!journal.FailedScoreTicket(episode,ended,false),"an unshown encounter result admitted an exit");
    journal.Note(episode,eo::Event::Statistics,event);journal.Suspend();
    RequireBoard(journal.FailedScoreTicket(episode,ended,false)&&!journal.FailedScoreTicket(episode,ended+1,true),
                 "local failed results did not outlive exactly their own disconnected session");
    journal.Begin(ended+1,2,30,event);
    RequireBoard(!journal.FailedScoreTicket(episode,ended,true),"a replacement encounter could reuse the guest exit");
    eo::Journal finished;finished.Begin(ticket,1,30,event);const auto done=finished.Active();
    finished.Note(done,eo::Event::RunFailed,event);finished.Note(done,eo::Event::PostFlow,event);
    RequireBoard(!finished.FailedScoreTicket(done,ticket,true),"a finished result accepted an offline exit");
    fb::GuestBack back;fb::ExitForeground board{{20,3,21,5},101,102};
    RequireBoard(!fb::UnobstructedGuestBoard(false,true,0,false,0,5000),"a focused Info child on the default score page lost its Back");
    RequireBoard(!fb::UnobstructedGuestBoard(true,false,0,false,0,5000)&&!fb::UnobstructedGuestBoard(false,false,1,false,0,5000)&&
                 !fb::UnobstructedGuestBoard(false,false,0,true,0,5000)&&fb::UnobstructedGuestBoard(false,false,0,false,0,5000),
                 "tutorial, pending transition or foreign focus was mistaken for an unobstructed board");
    score::SignalJournal info;info.Record(episode,score::Notice::InfoStart,3000);info.Record(episode,score::Notice::InfoDone,5000);
    RequireBoard(!fb::UnobstructedGuestBoard(false,false,0,false,info.Read(episode).infoChangedAt,5000)&&
                 fb::UnobstructedGuestBoard(false,false,0,false,info.Read(episode).infoChangedAt,5750),
                 "the press that just closed stock Info was reused to quit the run");
    back.Sample(episode,ticket,100,board);
    RequireBoard(!back.Press(episode,ticket,900,false)&&!back.Press(episode,ticket,1601,true),"held Back before opening escaped early");
    RequireBoard(!back.Press(episode,ticket,1610,false)&&back.Press(episode,ticket,1620,true),
                 "an actual mapped Back edge on a stable offline board was lost");
    back.Submitted(1620);
    RequireBoard(!back.Press(episode,ticket,1621,true)&&!back.Press(episode,ticket,6000,true),"held input was submitted twice");
    back.Press(episode,ticket,6010,false);++board.widget.topGeneration;
    back.Sample(episode,ticket,6020,board);
    RequireBoard(!back.Press(episode,ticket,8000,true),"replacement result widget inherited a held key");
    back.Press(episode,ticket,8010,false);back.Sample(0,0,8011,{});
    RequireBoard(!back.Press(episode,ticket,8012,true),"foreign modal kept the previous Back lease");
    auto make=[&](bool page,bool post,bool info,bool observedDone,bool rowFinished){
        score::Content c{};c.page=21;c.pageSlot=31;c.pageGeneration=3;
        score::Signals signals{};signals.animationStarted=true;signals.animationDone=observedDone;
        score::ObserveAnimation(c,page,post,info,signals,rowFinished);return c;
    };
    for(bool acceptedNext:{false,true}){
        RequireBoard(score::Choose(make(true,true,false,false,false),acceptedNext)==score::Repair::None,"live animation was skipped");
        RequireBoard(score::Choose(make(true,true,true,false,true),acceptedNext)==score::Repair::None,"active Info was closed");
        RequireBoard(score::Choose(make(true,true,false,false,true),acceptedNext)==score::Repair::RestorePageAnimation,
                     "finished stock row did not release the page's stale latch");
        RequireBoard(score::Choose(make(false,true,false,false,true),acceptedNext)==score::Repair::RestoreAnimation,
                     "finished stock row did not release the post script's stale latch");
    }
    score::Content c=make(true,true,false,false,true);score::Watch watcher;watcher.NewAttempt(episode);
    c.completedRow=83;c.completedRowGeneration=17;
    RequireBoard(watcher.Step(100,c,0)==score::Repair::None,"acknowledgement ran without a stable score row");
    ++c.completedRowGeneration;
    RequireBoard(watcher.Step(1500,c,0)==score::Repair::None&&watcher.Step(2700,c,0)==score::Repair::RestorePageAnimation,
                 "completed score row incarnation was not independently revalidated");
    std::puts("PASS r265 disconnected guest can back out of its own failed board and completed scores restore genuine Next");
}
}
