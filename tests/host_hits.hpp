#pragma once
#include "../src/host_hits.hpp"
#include "../src/host_hit_reach.hpp"
#include "../src/host_hit_writes.hpp"
#include "../src/guest_combat.hpp"

namespace host_hit_fixture {
namespace h=standalone::hits;
const h::Scope scope{101,202,3,1};
const h::Target target{77,2,987,111};
struct Game {
    h::Observation observed{h::Health::Alive,{7,9,0x10000,0x20000},2,80.f};
    bool armed=true,terminalReady=true;
    unsigned writes{},confirms{},lastAmount{};
    h::Observation Inspect(const h::Event&,const h::Progress&)const{return observed;}
    bool Issue(const h::Event&,const h::Observation&,unsigned amount){
        if(!armed)return false;
        ++writes;++observed.ownDebits;lastAmount=amount;return true;
    }
    bool Confirm(const h::Event&,const h::Observation&){++confirms;return terminalReady;}
};
inline void Decisions(){
    using R=h::Result;using H=h::Health;
    h::HostResolver resolver;h::Event hit{scope,1,target,40.f};h::Progress progress;Game game;
    game.observed.state=H::Wait;Check(resolver.Step(hit,progress,game)==R::Retry&&!game.writes,"unavailable native target waits without a debit");
    game.observed.state=H::Alive;game.armed=false;
    Check(resolver.Step(hit,progress,game)==R::Retry&&!game.writes&&!progress.issued,"missing partner locator cannot burn an authenticated hit");
    game.armed=true;Check(resolver.Step(hit,progress,game)==R::Retry&&progress.issued&&game.writes==1,"once the native call is entered only observation remains");
    game.observed.state=H::Wait;Check(resolver.Step(hit,progress,game)==R::Retry&&game.writes==1,"readiness gap after a write does not replay damage");
    game.observed.state=H::Alive;game.observed.health=40;
    Check(resolver.Step(hit,progress,game)==R::Applied&&game.writes==1&&!game.confirms,"delayed host debit confirms once");
    {
        Game meleeGame;h::HostResolver meleeResolver;h::Progress contact;
        h::Event melee{scope,1,target,20,h::Cause::Melee,0xd9a4c5b9afc1b420ULL};
        Check(meleeResolver.Step(melee,contact,meleeGame)==R::Retry&&contact.issued,"melee presentation waits for actual HP readback");
        meleeGame.observed.health=60.f;
        Check(meleeResolver.Step(melee,contact,meleeGame)==R::Applied&&meleeGame.writes==1,"an observed partner hit confirms exactly once");
        melee.move=0;Check(!h::Valid(melee),"a melee cue must have a captured action");
        melee.cause=h::Cause::Contact;melee.move=87;Check(!h::Valid(melee),"generic damage cannot carry a melee cue");
    }
    h::Progress finishProof;const h::Event finisher{scope,2,target,0,h::Cause::Finisher};
    Check(resolver.Step(finisher,finishProof,game)==R::Retry&&game.writes==2&&!game.lastAmount,"typed finisher carries no invented damage");
    game.observed.health=0;
    Check(resolver.Step(finisher,finishProof,game)==R::Retry&&!game.confirms,"a live downed target at zero HP never confirms death");
    game.observed.state=H::Wait;
    Check(resolver.Step(finisher,finishProof,game)==R::Retry&&!game.confirms,"an unreadable health query cannot create a kill");
    game.observed.state=H::Killed;game.terminalReady=false;
    Check(resolver.Step(finisher,finishProof,game)==R::Retry&&game.writes==2,"delayed roster publication never repeats the finisher");
    game.terminalReady=true;Check(resolver.Step(finisher,finishProof,game)==R::Applied&&game.writes==2,"terminal receipt waits for host confirmation");
    h::Progress alreadyDead;Check(resolver.Step(hit,alreadyDead,game)==R::Refused&&game.writes==2,"an earlier host kill cannot be claimed as a fresh guest hit");
    h::Progress recycled;game=Game{};game.armed=false;resolver.Step(hit,recycled,game);
    ++game.observed.victim.generation;game.armed=true;
    Check(resolver.Step(hit,recycled,game)==R::Refused&&!game.writes,"a recycled target cannot inherit a preparatory retry");
    h::Progress contested;game=Game{};resolver.Step(hit,contested,game);++game.observed.otherDebits;game.observed.state=H::Killed;
    Check(resolver.Step(hit,contested,game)==R::Refused&&game.confirms==1&&game.writes==1,"concurrent P1 damage can confirm world death without claiming a P2 kill");
    h::Progress missingMark;game=Game{};resolver.Step(hit,missingMark,game);game.observed.ownDebits=0;game.observed.health=30;
    Check(resolver.Step(hit,missingMark,game)==R::Refused,"an unrelated late health drop without the native guest debit cannot be acknowledged");
    h::Progress frac;game=Game{};hit.amount=.625f;
    Check(resolver.Step(hit,frac,game)==R::Applied&&!game.writes,"a validated fractional debit is tallied without a native write");
    frac={};++hit.serial;Check(resolver.Step(hit,frac,game)==R::Retry&&game.lastAmount==1,"fractional damage accumulates for this specific native generation");
    Check(!h::Valid({scope,3,target,100,h::Cause::Finisher})&&!h::Valid({scope,3,{77,2,0,111},12}),"finisher amounts and missing physical IDs are rejected");
}
inline void WireTiming(){
    using R=h::Result;
    h::Channel host,guest;ej::Digest secret{};secret[5]=8;host.Pair(secret);guest.Pair(secret);
    const auto signKey=ej::Hmac(secret,join_flow::Text("Standalone-r23-guest-enemy-hit"));
    const h::Event first{scope,1,target,22};
    auto other=first;other.serial=2;other.target.occurrence=3;other.target.guestId=1234;other.target.hostId=4321;
    host.Link(scope,true,10);guest.Link(scope,false,10);
    host.Receive(h::Encode(signKey,h::Kind::Request,first,2990),10);
    host.Receive(h::Encode(signKey,h::Kind::Request,other,0),10);
    unsigned waited{},worked{};
    auto run=[&](const h::Event& e,h::Progress&){if(e.serial==1){++waited;return R::Retry;}++worked;return R::Applied;};
    host.Drain(10,run);host.Drain(20,run);
    Check(waited==1&&worked==1,"one unready target cannot block another and an old hit cannot regain TTL on a younger receiver clock");
    std::vector<h::Datagram> acks;
    const auto save=[&](h::Bytes bytes){h::Datagram w{};std::copy(bytes.begin(),bytes.end(),w.begin());acks.push_back(w);};
    host.Flush(20,save);Check(host.expired==1&&acks.size()==1,"original signed age survives a retry and receiver expiry");
    auto changed=other;changed.target.hostId++;
    host.Receive(h::Encode(signKey,h::Kind::Request,changed,0),22);host.Drain(22,run);host.Flush(22,save);
    h::Kind kind{};h::Event decoded{};unsigned age{};
    Check(h::Decode(signKey,acks.back(),kind,decoded,age)&&kind==h::Kind::Refused&&decoded==changed&&worked==1,
          "reusing an applied serial with another native victim cannot obtain its success receipt");
    host.Receive(h::Encode(signKey,h::Kind::Request,other,0),23);host.Flush(23,save);
    Check(h::Decode(signKey,acks.back(),kind,decoded,age)&&kind==h::Kind::Applied&&decoded==other,
          "the rightful request can still recover its lost success acknowledgement");
    auto lower=first;lower.serial=7;auto later=first;later.serial=8;
    host.Receive(h::Encode(signKey,h::Kind::Request,later,0),100);
    unsigned calls{},reads{},lowerCalls{};
    const auto delayed=[&](const h::Event& e,h::Progress& p){
        if(e.serial==7){++lowerCalls;return R::Applied;}
        if(p.issued){++reads;return R::Applied;}
        p.issued=true;++calls;return R::Retry;
    };
    host.Drain(100,delayed);host.Link(scope,true,110,false);
    host.Drain(150,delayed);host.Link(scope,true,160);
    host.Receive(h::Encode(signKey,h::Kind::Request,lower,70),160);
    host.Receive(h::Encode(signKey,h::Kind::Request,later,60),160);host.Drain(160,delayed);
    Check(calls==1&&reads==1&&lowerCalls==1,"a network lapse or earlier serial arriving late cannot preempt or reissue a committed write");
}
struct Roster {
    std::uint64_t now=500;ej::EnemyReading reading{true,false,true,1,2,3,50};
    std::uint64_t Tick()const{return now;}bool Paused()const{return false;}bool Faulted()const{return false;}
    ej::EnemyReading ReadEnemy(std::uint64_t)const{return reading;}
    std::uint64_t Faction(std::uint64_t id)const{return id==ej::PlayerSymbol?3:5;}
    ej::PeerDeath PeerDeathState(std::uint64_t)const{return ej::PeerDeath::Ready;}
    bool Die(std::uint64_t){return true;}void SetHealth(std::uint64_t,float){}
    bool MoveTo(std::uint64_t,std::uint64_t)const{return false;}bool WalkTo(std::uint64_t,float,float,float)const{return false;}
    bool LeashTo(std::uint64_t,float,float,float)const{return false;}bool OnScreen(float,float,float)const{return false;}
};
inline void TerminalPoll(){
    ej::EnemyBook book;Roster game;
    book.Configure(ej::Role::Host,true,ej::EnemyFollow::Off);book.HostAuthority(true);book.Link(3,true);book.EnterStandaloneEncounter();
    book.Spawned(77,88,111,game.now);
    auto poll=[&]{game.now+=ej::EnemyPollMs+1;book.AfterStandaloneFrame(game,ej::VmCallSite,1);return book.TrialView(77,0);};
    auto view=poll();Check(view.alive&&!view.killed,"host found the living native spawn before any death");
    game.reading.health=0;view=poll();Check(view.alive&&!view.killed,"an alive zero-HP NPC remains a nonterminal roster entry");
    game.reading.alive=false;view=poll();Check(!view.alive&&!view.killed,"a transient disappearance does not invent a native kill");
    game.reading.killed=true;view=poll();Check(view.killed&&!view.alive,"the late npc-killed flag survives an earlier neither-alive-nor-killed poll");
    Check(book.ConfirmHostDeath(view.key,game.now),"confirming the same previously measured native death is idempotent");
    auto stale=view.key;++stale.book;Check(!book.ConfirmHostDeath(stale,game.now),"a previous roster generation cannot publish a death");
}
inline void ReceiptsAndScope(){
    namespace gc=standalone::guest_combat;
    gc::HostReach history;const native::Handle player{0x30000,31},victim{0x20000,12};
    const h::Observation o{h::Health::Alive,{2,victim.generation,victim.slot,0x40000},1,30};
    const h::Event move{scope,5,target,0,h::Cause::Finisher};
    history.recentContacts[1]={scope,target,player,victim,2,1000};
    Check(history.Verified(move,o,player,2800)&&!history.Verified(move,o,player,2801)&&!history.Verified(move,o,player,999),
          "host-observed close reach survives a moving finish for a bounded interval");
    auto wrong=move;wrong.target.guestId++;auto recycled=o;recycled.victim.generation++;
    Check(!history.Verified(wrong,o,player,1050)&&!history.Verified(move,recycled,player,1050)&&
          !history.Verified(move,o,{player.slot,32},1050),"close reach is bound to both physical actors and their generations");
    constexpr std::uintptr_t component=0xa9000;auto& watch=gc::hostWrites[0];watch.component=component;
    const auto others=watch.other.load(),ours=watch.ours.load();
    {gc::ScopedDebit debit(component);gc::ObserveHostDebit(component);
     auto concurrent=std::async(std::launch::async,[&]{gc::ObserveHostDebit(component);});concurrent.get();}
    gc::ObserveHostDebit(component+64);
    Check(watch.other==others+1&&watch.ours==ours+1&&!gc::issuingComponent,"different native threads are distinguished on the exact health component");
    watch.component=0;
    NavigationActor dying(2,24),replacement(2,25);
    native::Write(dying.Address()+0xc0,target.hostId);native::Write(replacement.Address()+0xc0,target.hostId);
    h::Progress pending;pending.victim={2,24,dying.handle.slot,component};pending.issued=true;
    Check(gc::NativeHost::PriorState(pending,target.hostId,true)==h::Health::Killed,"a measured terminal record applies to its current native target");
    dying.slot[1]=0;
    Check(gc::NativeHost::PriorState(pending,target.hostId,true)==h::Health::Killed&&
          gc::NativeHost::PriorState(pending,target.hostId,false)==h::Health::Wait,"removal alone is inconclusive and an already measured kill survives removal");
    dying.slot[1]=replacement.Address();
    Check(gc::NativeHost::PriorState(pending,target.hostId,true)==h::Health::Refused,
          "a confirmed row cannot credit a guest request against a reused native generation with the same ID");
}
}
inline void HostHitUnits(){host_hit_fixture::Decisions();host_hit_fixture::WireTiming();host_hit_fixture::TerminalPoll();host_hit_fixture::ReceiptsAndScope();}
