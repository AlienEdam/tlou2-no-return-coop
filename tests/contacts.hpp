#pragma once
#include "../src/guest_intake.hpp"

static void R17ContactUnits(){
    namespace gc=standalone::guest_combat;
    namespace h=standalone::hits;
    constexpr std::uintptr_t image=0x140000000ULL;
    constexpr h::Scope scope{87001,87002,4,3};
    constexpr h::Target ids{49331,2,3002,8004};
    constexpr auto fist=nr_runner::Sid("fist-light-attack-1");
    constexpr auto blade=nr_runner::Sid("switchblade-light-attack-1");
    constexpr auto knee=nr_runner::Sid("fist-grab-back-head-knee-kill-sync");
    static_assert(knee==0x5d06745c0010aaa6ULL);
    h::Digest key{};key[3]=119;
    h::Event event{scope,7,ids,12.f,h::Cause::Opening,fist},decoded{};
    h::Kind kind{};unsigned age{};
    auto wire=h::Encode(key,h::Kind::Request,event,29);
    Check(h::Decode(key,wire,kind,decoded,age)&&decoded==event&&kind==h::Kind::Request&&age==29,"signed stock fist opening round trips");
    wire[76]^=1;
    Check(!h::Decode(key,wire,kind,decoded,age),"an opening with a changed move fails authentication");
    auto accepts=[&](h::Cause cause,float amount,std::uint64_t move){
        auto candidate=event;candidate.cause=cause;candidate.amount=amount;candidate.move=move;
        return h::Decode(key,h::Encode(key,h::Kind::Request,candidate,0),kind,decoded,age);
    };
    Check(accepts(h::Cause::Opening,12,blade)&&!accepts(h::Cause::Opening,13,blade)&&!accepts(h::Cause::Opening,12,knee)&&
        !accepts(h::Cause::Opening,12,0)&&accepts(h::Cause::StockMelee,11,0)&&!accepts(h::Cause::StockMelee,11,knee)&&
        !accepts(static_cast<h::Cause>(99),12,0),"only bounded and correctly classified stock strikes pass the receiver");

    NavigationActor player(0,79),target(2,83),outsider(4,91);
    native::Write(player.Address()+0xc0,std::uint64_t{9902});native::Write(target.Address()+0xc0,ids.guestId);
    native::Write(outsider.Address()+0xc0,std::uint64_t{7713});
    alignas(16) std::array<std::uint8_t,0x58> bytes{};
    const auto hp=reinterpret_cast<std::uintptr_t>(bytes.data());
    native::Write(target.Address()+0x610,hp);native::Write(hp,image+gc::HealthVtable);
    native::Write(hp+0x40,70);native::Write(hp+0x4c,100);
    const auto source=gc::Identify(player.Address()),victim=gc::Identify(target.Address());
    nr_enemy::View view{};view.key={scope.run,scope.encounter,3,ids.spawner,ids.guestId,ids.occurrence};
    view.paired=view.alive=view.peerAlive=true;view.peerId=ids.hostId;
    gc::ProtectedCopies copies;copies.Select(scope);copies.Remember(scope,view,victim);
    const auto copy=copies.FindCopy(scope,victim);
    Check(copy.Target()==ids&&copy.component==hp&&source.id==9902,"fixture resolves the real actor and HP component");
    h::Channel guest,host;guest.Pair(key);host.Pair(key);
    auto link=[&](std::uint64_t t){guest.Link(scope,false,t);host.Link(scope,true,t);};
    auto receive=[&](std::uint64_t t,h::Cause expected,float damage,std::uint64_t move){
        unsigned seen{};
        guest.Flush(t,[&](auto packet){host.Receive(packet,t);host.Receive(packet,t);});
        host.Drain(t,[&](const h::Event& hit,h::Progress&){
            Check(hit.target==ids&&hit.cause==expected&&hit.amount==damage&&hit.move==move,"P1 accepted the exact signed contact for this runner");
            ++seen;return h::Result::Applied;
        });
        host.Flush(t,[&](auto reply){guest.Receive(reply,t);});
        Check(seen==1,"a native strike and its retransmissions reach host damage once");
    };
    link(1000);
    Check(copies.QueueContact(scope,copy,13,1007,guest,0,source,true)&&
        !copies.QueueContact(scope,copy,12,1011,guest,fist,source,false,1000)&&guest.queued==1,
        "a measured native hit wins over the hand sweep for the same swing");
    receive(1013,h::Cause::StockMelee,13,0);
    link(2010);nr_runner::claims.NewSwing(source.id,source.handle.generation,2000);
    Check(copies.QueueContact(scope,copy,12,2010,guest,blade,source,false,2000)&&
        copies.QueueContact(scope,copy,18,2013,guest,blade,source,true)&&guest.queued==2,"a later native callback cannot charge a swept blade twice");
    receive(2014,h::Cause::Opening,12,blade);
    link(3010);nr_runner::claims.NewSwing(source.id,source.handle.generation,3000);
    Check(copies.QueueContact(scope,copy,12,3010,guest,fist,source,false,3000),"a third distinct swing registers");
    receive(3013,h::Cause::Opening,12,fist);
    auto fight=[&](std::uint64_t name,std::uint64_t time){
        Check(gc::ObserveAction(copies,scope,player.handle,view,name,source.id,victim.id,time),"P2 is the actual stock attacker");
        return copies.CurrentFight(scope,player.handle,time);
    };
    auto detached=[&](std::uint64_t time){return gc::CapturePracticeFinisher(copies,guest,scope,player.handle,image,hp,18000,69,gc::FinisherReturn,gc::FinisherMode,time,0,true);};
    link(4000);
    Check(detached(4000)&&guest.queued==3,"an early detached health write needs evidence of who struck the runner");
    auto paired=fight(knee,4040);
    Check(copies.ResolveFinish(scope,paired,image,4040,guest)&&guest.queued==4,"the 40 ms lead seen in the real encounter resolves for P2's stock knee finisher");
    Check(detached(4041)&&guest.queued==4,"the dedicated callback cannot charge a resolved terminal phase again");
    receive(4043,h::Cause::Melee,69,knee);
    copies.ForgetFight();link(5000);
    Check(detached(5000),"the next native finisher starts an independent episode");
    paired=fight(knee,5040);
    Check(detached(5041),"an immediate stock callback resolves the newly observed finish");
    copies.ResolveFinish(scope,paired,image,5042,guest);
    Check(guest.queued==5,"a still-pending callback cannot charge the newly observed finisher again");
    receive(5044,h::Cause::Melee,69,knee);
    copies.ForgetFight();link(6000);detached(6000);
    Check(!copies.ResolveFinish(scope,fight(knee,6121),image,6121,guest),"an unowned finisher outside the 120 ms evidence window expires");
    copies.ForgetFight();link(7000);
    Check(gc::CapturePracticeFinisher(copies,guest,scope,outsider.handle,image,hp,18000,69,gc::FinisherReturn,gc::FinisherMode,7000,0,true)&&
        !copies.ResolveFinish(scope,fight(knee,7040),image,7040,guest),"another player cannot donate a detached finisher");
    copies.ForgetFight();link(8000);detached(8000);
    Check(!copies.ResolveFinish(scope,fight(fist,8040),image,8040,guest)&&guest.queued==5,"a normal jab cannot certify an unowned lethal callback");
    copies.ForgetFight();link(9000);detached(9000);
    paired=fight(knee,9040);copies.Select({87001,87002,4,4});
    Check(!copies.ResolveFinish(scope,paired,image,9040,guest)&&guest.queued==5,"an encounter change cancels an unfinished authority claim");
    constexpr auto haymaker=nr_runner::Sid("fist-right-haymaker-kill-sync");
    constexpr auto stomp=nr_runner::Sid("fist-inf-right-hammer-fist-stomp-sync");
    constexpr auto failed=nr_runner::Sid("abby-fists-shambler-back-kick-finisher-fail-sync");
    static_assert(haymaker==0x99d38b85ddd14d84ULL&&stomp==0x84d44b34b17c778cULL);
    Check(gc::TerminalMove(knee)&&gc::TerminalMove(haymaker)&&!gc::TerminalMove(stomp)&&
        !gc::TerminalMove(fist)&&!gc::TerminalMove(failed),"a successful registered finisher is distinct from a failed or ordinary move");
    copies.Select(scope);copies.Remember(scope,view,victim);link(10000);
    detached(10000);paired=fight(haymaker,10040);
    Check(copies.ResolveFinish(scope,paired,image,10040,guest)&&detached(10041)&&guest.queued==6,
        "the captured P2 haymaker and its detached callback produce one practice debit");
    receive(10043,h::Cause::Melee,69,haymaker);
    copies.ForgetFight();link(11000);paired=fight(stomp,11000);
    Check(copies.QueuePractice(scope,copy,source,13,11001,guest,true)&&guest.queued==7,
        "the directly witnessed P2 hammer stomp retains its actual stock move and measured damage");
    receive(11002,h::Cause::Melee,13,stomp);
    copies.ForgetFight();link(12000);paired=fight(haymaker,12000);
    Check(gc::CaptureFinisher(copies,guest,scope,player.handle,image,hp,70,gc::FinisherReturn,gc::FinisherMode,12001)&&
        gc::CaptureFinisher(copies,guest,scope,player.handle,image,hp,70,gc::FinisherReturn,gc::FinisherMode,12002)&&guest.queued==8,
        "a measured lethal health callback from the haymaker produces one terminal request in ordinary encounters");
    receive(12003,h::Cause::Finisher,0,haymaker);
    copies.ForgetFight();link(13000);
    gc::EffectiveContact stock;
    stock.Begin(copies,guest,scope,source,player.handle,copy,image,target.Address(),13000,false);
    auto* previous=gc::effectiveContact.Get();
    gc::effectiveContact.Set(&stock);
    const bool measured=gc::CaptureFinisher(copies,guest,scope,player.handle,image,hp,70,gc::FinisherReturn,gc::FinisherMode,13000);
    gc::effectiveContact.Set(previous);
    paired=fight(stomp,13038);
    Check(measured&&stock.attempted&&copies.ResolveFinish(scope,paired,image,13038,guest)&&guest.queued==9,
        "a measured terminal write inside P2's own stock dispatch matches the later hammer stomp");
    receive(13041,h::Cause::Finisher,0,stomp);
    copies.ForgetFight();link(14000);
    Check(gc::CaptureFinisher(copies,guest,scope,player.handle,image,hp,70,gc::FinisherReturn,gc::FinisherMode,14000)&&
        !copies.ResolveFinish(scope,fight(stomp,14038),image,14038,guest)&&guest.queued==9,
        "the same stomp without owner evidence cannot claim a detached terminal write");

}
