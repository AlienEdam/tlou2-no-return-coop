#pragma once
#include "tests_r90_host_runner.hpp"

namespace host_windup_tests {
namespace vr=standalone::victim_roots;
using vr::Action;
using vr::Id;
using vr::Move;

struct RecordedSwing {Id opening,strike;unsigned receiptMs,delayMs;};
// Elapsed times on the observing LAN host in the regular r98 Assault recording.
constexpr RecordedSwing recorded[]={
    {0x7269f88a73286476ULL,0xb95b3c9ad7f94698ULL,797,31},
    {0x0ccc8fdff17e9f1fULL,0x48726a7cd24c41cbULL,829,15},
    {0x0677e62a24430d69ULL,0x48ebb3dfdceac2d1ULL,703,31},
    {0xa660caf10af65bc3ULL,0x69544574eecbac3fULL,813,47},
    {0xc81ec7315a56e424ULL,0x5771dde51b8a3c62ULL,859,0},
    {0xa660caf10af65bc3ULL,0x69544574eecbac3fULL,797,31},
};
struct Swing {
    r90_host_runner::Encounter fight;
    Move move;
    vr::PendingHostStrike pending;
    unsigned starts{};
    explicit Swing(const RecordedSwing& row,Id enemy=8419393087952807791ULL,std::uint16_t occurrence=0):fight(enemy,enemy,row.opening,occurrence),
        move(fight.Next(row.strike,row.receiptMs)){
        Check(pending.Observe(fight.mirror,fight.host.scope,fight.pair,move,fight.host.now),"signed guest strike retained");
    }
    template<class Start>
    bool Try(const Action& actor,bool rightPair,Start start){
        return pending.ContinueWindup(fight.mirror,fight.host.scope,fight.pair,move,actor,[&](const Action& before,const Action& live){
            standalone::melee_query::Reading read{};
            read.valid=true;read.move=live.name;read.attacker=fight.pair.attacker.id;
            read.defender=rightPair?fight.pair.defender.id:fight.pair.defender.id+1;
            return vr::CompareWindup(before,live,read,read.attacker,fight.pair.defender.id)==vr::WindupRead::Following;
        },[&](const Action& live){++starts;return start(live);});
    }
    vr::Submission Accept(Action live)const{
        ++live.instance;live.name=move.name;++live.lineage.step;
        return {live,false};
    }
    bool Try(const Action& actor,bool rightPair=true){return Try(actor,rightPair,[&](Action a){return Accept(a);});}
};

inline void ShipyardRefusedOpenings(){
    struct ShipyardSwing {Id opening,strike,enemy;unsigned receiptMs;std::uint16_t occurrence;};
    constexpr ShipyardSwing cases[]={
        {0x7269f88a73286476ULL,0xb95b3c9ad7f94698ULL,8419391988441179580ULL,797,1},
        {0x68e865becaa27f24ULL,0x48726a7cd24c41cbULL,8419393087952807791ULL,469,0}
    };
    for(const auto& row:cases){
        r90_host_runner::Encounter f{row.enemy,row.enemy,row.opening,row.occurrence};
        f.local={};f.mirror={};
        f.mirror.Apply(f.host.scope,f.source,f.pair,[]{return vr::Submission{};},[]{return std::optional{Action{}};},
                       [](Action){return vr::EndResult::Refused;},{},f.host.now);
        Check(!f.mirror.action.instance&&f.mirror.signedStage==f.source,"signed opening retained after local refusal");
        const auto strike=f.Next(row.strike,row.receiptMs);
        vr::PendingHostStrike saved;
        Check(!saved.Observe({},f.host.scope,f.pair,strike,f.host.now),"standalone phase cannot supply its own opening");
        auto other=f.pair;++other.enemy.occurrence;
        Check(!saved.Observe(f.mirror,f.host.scope,other,strike,f.host.now),"another runner cannot supply the missing opening");
        Check(saved.Observe(f.mirror,f.host.scope,f.pair,strike,f.host.now)&&
              saved.Pending(f.mirror,f.host.scope,f.pair,f.host.now)==strike,"first strike can arrive after refused opening");
        Check(!saved.Observe(f.mirror,f.host.scope,f.pair,strike,f.host.now+1),"duplicate receipt preserves original deadline");
        auto expired=saved;
        Check(!expired.Pending(f.mirror,f.host.scope,f.pair,f.host.now+501)&&expired.expired,"missed opening cannot extend a late strike");
        auto closed=f.mirror;auto terminal=strike;terminal.ended=true;++terminal.serial;
        closed.Apply(f.host.scope,terminal,f.pair,[]{return vr::Submission{};},[]{return std::optional{Action{}};},
                     [](Action){return vr::EndResult::Refused;},{},f.host.now);
        Check(!closed.ReceivedFirstStrike(f.host.scope,f.pair,strike),"terminal first cannot start the runner again");
        f.local={51,row.opening,{9,0,1},4};
        Check(!f.Fresh(strike)&&!saved.ContinueWindup(f.mirror,f.host.scope,f.pair,strike,f.local,
              [](Action,Action){return true;},[](Action){return vr::Submission{};}),"unplayed windup cannot adopt an unowned active runner");
        f.local={};
        Check(f.Fresh(strike)&&f.freshCalls==1&&f.mirror.signedStage==strike&&f.mirror.originalSwingEnded,
              "signed first strike starts once from idle on matching runner");
        Check(!f.Fresh(strike)&&f.freshCalls==1,"a replay cannot duplicate the recovered start");
        f.End(true);
    }
    std::cout<<"PASS r149 Shipyard two signed first strikes after unplayed windups, original deadline and terminal order\n";
}
inline void ShipyardConcurrentWindup(){
    using W=vr::WindupRead;
    Swing s({0xa660caf10af65bc3ULL,0x69544574eecbac3fULL,797,0});
    auto& f=s.fight;f.mirror.action.generation=7;
    auto live=f.mirror.action;++live.instance;live.generation=8;
    const auto enemy=f.pair.attacker.id,partner=f.pair.defender.id;
    auto cast=f.pair;cast.attacker.handle.slot=100;cast.attacker.handle.generation=12;
    cast.defender.handle.slot=500;cast.defender.handle.generation=25;
    std::array<vr::mem::Handle,4> roles{cast.attacker.handle,cast.defender.handle};
    Check(vr::WindupRolesMatch(cast,roles),"current runner and the displayed partner in their selected slots");
    auto otherActors=roles;++otherActors[1].generation;
    Check(!vr::WindupRolesMatch(cast,otherActors),"earlier generation of the displayed partner rejected");
    otherActors=roles;std::swap(otherActors[0],otherActors[1]);
    Check(!vr::WindupRolesMatch(cast,otherActors),"player attacking the runner is a separate action");
    otherActors=roles;otherActors[2]=cast.defender.handle;
    Check(!vr::WindupRolesMatch(cast,otherActors),"additional live roles cannot borrow the two-actor windup");
    constexpr Id local=91;
    Check(!vr::MayMirrorAttack({live.name,enemy,local,true},{live.name,enemy,local,true},enemy,local,partner),
          "physical host fighting this runner retains its local move");
    bool native=false;
    const auto read=[&](Action prior,Action observed,standalone::melee_query::Reading script,bool roles){
        return vr::ObserverWindup(prior,observed,script,enemy,partner,[&]{return roles;},native);
    };
    const standalone::melee_query::Reading missing{0,0,0,true},partial{live.name,enemy,0,true};
    Check(read(f.mirror.action,live,missing,false)!=W::Following&&!native,"empty read without exact native actors is insufficient");
    Check(read(f.mirror.action,live,{},true)!=W::Following&&!native,"failed script query stays unverified");
    Check(read(f.mirror.action,live,{live.name,enemy,partner+1,true},true)==W::WrongTarget&&!native,"explicit target conflict wins");
    Check(read(f.mirror.action,live,{s.move.name,enemy,partner,true},true)==W::Other&&!native,"different named action stays separate");
    auto changed=live;++changed.lineage.id;
    Check(read(f.mirror.action,changed,missing,true)!=W::Following&&!native,"equal name on a different sequence stays separate");
    changed=live;changed.generation=0;
    Check(read(f.mirror.action,changed,missing,true)!=W::Following&&!native,"unknown instance generation is insufficient");
    auto late=f.mirror.action;late.lineage={};
    Check(read(late,live,missing,true)!=W::Following,"a replacement cannot inherit an unknown sequence");
    changed=f.mirror.action;
    Check(read(late,changed,partial,true)==W::Following&&native,"new sequence on the original allocation and generation");
    ++changed.generation;
    Check(read(late,changed,partial,true)!=W::Following,"reused allocation with new generation stays separate");
    Check(read(f.mirror.action,live,partial,true)==W::Following&&native,"exact native roles complete a partial script reading");
    Check(s.pending.ContinueWindup(f.mirror,f.host.scope,f.pair,s.move,live,[&](Action prior,Action current){
        return read(prior,current,missing,true)==W::Following&&native;
    },[&](Action predecessor){++s.starts;return s.Accept(predecessor);})&&s.starts==1&&f.mirror.signedStage==s.move&&
        vr::Follows(f.mirror.action.lineage,live.lineage)&&!f.mirror.originalSwingEnded,
        "bound runner advances its own sequence while its target has a separate action");
    Check(!s.Try(live)&&s.starts==1,"one continuation across duplicate packets");
    std::cout<<"PASS r149 Shipyard 797 ms downward swing, runner participants and sequence on the observing host\n";
}
inline void StrikeVisibleBeforeIdle(){
    for(bool playedOpening:{false,true}){
        Swing s(recorded[3]);auto& f=s.fight;
        if(!playedOpening)f.mirror.action={};
        Action visible{300,s.move.name,{12,2,5},9};
        auto wrong=f.pair;++wrong.enemy.occurrence;
        auto other=visible;other.name=recorded[0].strike;
        Check(!s.pending.WatchPlayingStrike(f.mirror,f.host.scope,wrong,s.move,visible)&&
              !s.pending.WatchPlayingStrike(f.mirror,f.host.scope,f.pair,s.move,other)&&s.pending.CanReplay(),
              "an observation on another runner or of another strike cannot block playback");
        Check(s.pending.WatchPlayingStrike(f.mirror,f.host.scope,f.pair,s.move,visible)&&!s.pending.CanReplay()&&
              !s.pending.WatchPlayingStrike(f.mirror,f.host.scope,f.pair,s.move,visible),"first sight inhibits extra playback once");
        auto resend=s.move;++resend.serial;
        Check(!s.pending.Observe(f.mirror,f.host.scope,f.pair,resend,f.host.now+100)&&
              s.pending.Pending(f.mirror,f.host.scope,f.pair,f.host.now+172)==resend&&!s.pending.CanReplay()&&
              !s.pending.WatchPlayingStrike(f.mirror,f.host.scope,f.pair,resend,Action{}),
              "a later idle sample and signed refresh cannot start the visible strike a second time");
        if(playedOpening){
            auto current=s.Accept(f.mirror.action).action;
            Check(f.mirror.AgreeWithPlayingSwing(f.host.scope,resend,f.pair,[&](Action){return std::optional{current};})&&
                  f.mirror.action==current&&!s.starts,"positive sequence readback can still confirm that natural strike");
        }
        Swing next(recorded[3]);++next.fight.mirror.episode;
        ++next.fight.mirror.signedStage.episode;++next.move.episode;
        Check(s.pending.Observe(next.fight.mirror,next.fight.host.scope,next.fight.pair,next.move,f.host.now+188)&&
              s.pending.CanReplay(),"the next signed attack on the same runner starts with fresh evidence");
    }
    std::cout<<"PASS r149 already visible runner strike stays single after idle, with and without a played opening\n";
}
inline void ShipyardDeferredSearch(){
    constexpr Id runner=8419391988441179580ULL;
    const RecordedSwing shipyard{0xb3d2439ff4f499d2ULL,0x48ebb3dfdceac2d1ULL,391,47};
    const auto unavailable=[](Action){return vr::Submission{.retryable=true,.unavailableBeforeSearch=true};};
    auto checkAt=[](Swing& s,unsigned later){
        auto& f=s.fight;
        return s.pending.Pending(f.mirror,f.host.scope,f.pair,f.host.now+later)==s.move;
    };
    Swing s(shipyard,runner,1);
    auto& f=s.fight;
    Check(checkAt(s,0)&&s.Try(f.local,true,unavailable)&&!s.pending.triedWindup&&s.pending.deferredWindupAt==f.host.now,
          "unavailable before the search keeps the same Shipyard windup available");
    Check(!s.pending.Observe(f.mirror,f.host.scope,f.pair,s.move,f.host.now)&&
          !checkAt(s,0)&&!s.Try(f.local),"a duplicate on the same tick cannot re-enter");
    Check(checkAt(s,16)&&!s.Try(f.local,false)&&s.Try(f.local)&&s.starts==2&&
          f.mirror.signedStage==s.move&&!f.mirror.originalSwingEnded,"one later check revalidates the target and continues the original windup");
    Check(!checkAt(s,32)&&!f.Fresh(s.move),"a continued strike cannot start again from idle");

    Swing stillBusy(shipyard,runner,1);
    Check(checkAt(stillBusy,0)&&stillBusy.Try(stillBusy.fight.local,true,unavailable)&&checkAt(stillBusy,16)&&
          stillBusy.Try(stillBusy.fight.local,true,unavailable)&&checkAt(stillBusy,32)&&
          !stillBusy.Try(stillBusy.fight.local),"only one additional pre-search check");
    stillBusy.fight.local={};
    Check(stillBusy.fight.Fresh(stillBusy.move),"ordinary idle recovery still works after two unavailable checks");

    Swing visible(shipyard,runner,1);
    auto& v=visible.fight;
    Check(checkAt(visible,0)&&visible.Try(v.local,true,unavailable)&&checkAt(visible,16)&&
          visible.pending.WatchPlayingStrike(v.mirror,v.host.scope,v.pair,visible.move,visible.Accept(v.local).action)&&
          !visible.Try(v.local)&&visible.starts==1,"an intervening native strike cancels the deferred search");
    Swing expired(shipyard,runner,1);
    Check(checkAt(expired,0)&&expired.Try(expired.fight.local,true,unavailable)&&!checkAt(expired,501)&&
          !expired.Try(expired.fight.local),"deferral keeps the original half-second deadline");
    Swing replaced(shipyard,runner,1);
    Check(checkAt(replaced,0)&&replaced.Try(replaced.fight.local,true,[&](Action){
        replaced.pending={};return unavailable({});
    })&&!replaced.pending.deferredWindupAt,"a search that yielded across a replacement cannot reopen it");
    Swing declined(shipyard,runner,1);
    Check(checkAt(declined,0)&&declined.Try(declined.fight.local,true,[](Action){return vr::Submission{};})&&
          checkAt(declined,16)&&!declined.Try(declined.fight.local)&&declined.starts==1,
          "a completed native search is final even when it returned no action");
    std::cout<<"PASS r151 Shipyard same-windup retry before stock search, single native start, later tick and signed lifetime\n";
}
inline void Run(){
    ShipyardDeferredSearch();
    ShipyardRefusedOpenings();
    ShipyardConcurrentWindup();
    StrikeVisibleBeforeIdle();
    for(const auto& row:recorded){
        Swing s(row);
        auto& f=s.fight;
        const auto first=s.pending.Pending(f.mirror,f.host.scope,f.pair,f.host.now);
        Check(first==s.move,"use the original signed phase");
        // The native action at receipt was not recorded in r98. Exercise both possible states.
        if(row.delayMs){
            Check(!s.Try({},true)&&!s.Try(f.local,false)&&!s.starts,"unreadable or other player's windup leaves the strike pending");
            Check(s.pending.Pending(f.mirror,f.host.scope,f.pair,f.host.now+row.delayMs)==first,"saved strike due on the later frame");
        }
        auto live=f.local;
        if(row.delayMs==15)++live.instance; // same runner action reallocated with the verified lineage and target
        Check(s.Try(live)&&s.starts==1&&f.mirror.stage==1&&f.mirror.signedStage==s.move&&
              vr::Follows(f.mirror.action.lineage,live.lineage)&&!f.mirror.originalSwingEnded,"continue that windup to the signed strike");
        Check(!s.Try(live)&&!f.Fresh(s.move)&&s.starts==1,"a refresh cannot start or debit the move again");
        Swing idle(row);
        Check(!idle.Try({})&&!idle.starts,"a genuinely idle runner bypasses the live branch");
        idle.fight.StartIdle(idle.move);
    }
    Swing other(recorded[1]);auto foreign=other.fight.local;++foreign.lineage.id;
    Check(!other.Try(foreign)&&!other.starts,"a new enemy action with the same name is separate");
    auto wrong=other.fight.pair;++wrong.peer;
    Check(!other.pending.Pending(other.fight.mirror,other.fight.host.scope,wrong,other.fight.host.now),"another player invalidates the pending strike");
    Swing older(recorded[1]);auto& old=older.fight;
    Check(!older.pending.Pending(old.mirror,old.host.scope,old.pair,old.host.now+501),"late action expired");
    Check(!older.pending.Observe(old.mirror,old.host.scope,old.pair,older.move,old.host.now+505)&&
          !older.Try(old.local)&&!older.starts,"duplicate receipt cannot renew the expired windup");
    Swing noEntry(recorded[3]);
    Check(noEntry.Try(noEntry.fight.local,true,[](Action){return vr::Submission{{},true};})&&
          !noEntry.Try(noEntry.fight.local)&&noEntry.starts==1,"only one verified live search when stock was unavailable");
    noEntry.fight.local={};
    Check(noEntry.fight.Fresh(noEntry.move),"unentered search permits the original idle recovery");
    Swing ambiguous(recorded[3]);auto& a=ambiguous.fight;
    Check(ambiguous.Try(a.local,true,[&](Action live){auto result=ambiguous.Accept(live);++result.action.lineage.id;return result;})&&
          !a.mirror.stage,"an unrelated stock result cannot acknowledge the phase");
    a.local={};
    Check(!a.Fresh(ambiguous.move)&&ambiguous.starts==1,"an entered unconfirmed stock action cannot run twice");
    Swing ended(recorded[0]);auto& e=ended.fight;
    Check(ended.Try(e.local,true,[&](Action live){e.mirror.closed=true;return ended.Accept(live);})&&
          !e.mirror.stage&&e.mirror.closed,"ending the episode during stock selection discards its late result");
    auto readback=[&](std::optional<Action> current){return std::string_view(vr::StrikeReceiptState(ended.move,e.local,current));};
    auto replaced=e.local;++replaced.instance;
    Check(readback({})=="local action unreadable"&&readback(Action{})=="runner idle"&&readback(e.local)=="same windup action"&&
          readback(replaced)=="another instance or step of the windup"&&readback(ended.Accept(e.local).action)=="strike name visible"&&
          readback(foreign)=="different native move","receipt distinguishes readable idle, changed, live and unrelated actions");
    std::cout<<"PASS r101 host continues the signed runner strike from a live windup across six recorded timings and identity controls\n";
}
}
