#pragma once
#include "../src/guest_intake.hpp"
#include "../src/melee_query.hpp"

namespace guest_capture_fixture {
namespace gc=standalone::guest_combat;
inline standalone::hits::Scope scope;inline native::Handle seat;inline std::uintptr_t component{};inline unsigned calls{};
inline std::uint8_t __fastcall Nested(void*,void*){
    Check(!gc::CaptureDebit(scope,seat,component,1.f,3000),"another nested native dispatch cannot donate a debit");
    return 11;
}
inline std::uint8_t __fastcall Stock(void* event,void* victim){
    ++calls;
    Check(gc::CapturePrediction(scope,seat,component,200.f,3000),"a matched prediction stays nonlethal on the guest");
    Check(!gc::CaptureDebit({41,42,3,5},seat,component,99.f,3000)&&!gc::CaptureDebit(scope,seat,component+16,99.f,3000)&&
          !gc::CaptureDebit(scope,seat,component,50.f,3000,881),"a foreign encounter, component and host replay fall through");
    Check(gc::WithEffective(nullptr,&Nested,event,victim)==11,"a nested original returns its native answer");
    Check(gc::CaptureDebit(scope,seat,component,12.f,3000)&&gc::CaptureDebit(scope,seat,component,8.f,3000)&&
          gc::CaptureSet(scope,seat,component,52,3000)&&gc::CaptureSet(scope,seat,component,49,3000),
          "two direct debits, a duplicate absolute set and a distinct absolute set are consumed");
    SetLastError(782);return 31;
}
inline std::uint8_t __fastcall ChildWrite(void*,void*){
    Check(gc::CaptureDebit(scope,seat,component,7.f,3000),"the child event reports its actual native debit");
    return 19;
}
inline std::uint8_t __fastcall EarlyPracticeWrite(void*,void*){
    auto& p=*gc::effectiveContact.Get();
    Check(gc::CapturePracticeFinisher(*p.copies,*p.channel,p.scope,seat,0x140000000ULL,component,15000.f,71.f,
            gc::FinisherReturn,gc::FinisherMode,3000,0,true),"the native direct hit still has measured source and defender before the next melee poll");
    Check(gc::CaptureSet(p.scope,seat,component,1,3000),"an absolute setter after the practice debit cannot charge it twice");
    return 13;
}
inline std::uint8_t __fastcall ParentDispatch(void* event,void* victim){
    auto& parent=*gc::effectiveContact.Get();
    Check(gc::RunContact(*parent.copies,*parent.channel,scope,seat,0x140000000ULL,reinterpret_cast<std::uintptr_t>(event),
        reinterpret_cast<std::uintptr_t>(victim),3000,&ChildWrite)==19,"a matching nested hit preserves stock return");
    Check(gc::CaptureSet(scope,seat,component,65,3000),"the parent sees the child's shadow health on absolute set");
    return 23;
}
inline std::uint8_t __fastcall Dry(void*,void*){
    ++calls;return 17;
}
inline std::uint8_t __fastcall OversizedDebit(void*,void*){
    ++calls;Check(gc::CaptureDebit(scope,seat,component,20000.f,3000),"a confirmed oversized debit stays protected");
    return 33;
}
inline std::uint8_t __fastcall OverflowWithSet(void*,void*){
    ++calls;
    Check(gc::CaptureDebit(scope,seat,component,20000.f,3000)&&gc::CaptureSet(scope,seat,component,68,3000),
        "an unbounded raw debit stays suppressed and its independently measured bounded absolute delta is accepted");
    return 9;
}
enum class RosterChange {Death,Unpaired,Rebound,Missing,LostOffer,CacheAhead,Expired};
inline gc::ProtectedCopies* copies{};
inline nr_enemy::View roster{};
inline RosterChange change{};
inline std::uint8_t __fastcall ChangeDuringContact(void*,void*){
    auto row=roster;
    bool fresh=true;
    switch(change){
    case RosterChange::Death:row.peerAlive=false;break;
    case RosterChange::Unpaired:row.paired=false;break;
    case RosterChange::Rebound:case RosterChange::CacheAhead:++row.peerId;break;
    case RosterChange::Missing:row={};break;
    case RosterChange::LostOffer:fresh=false;break;
    case RosterChange::Expired:break;
    }
    if(row.key)copies->Observe(scope,row);
    const auto live=gc::effectiveContact.Get()->ObserveRoster(scope,change==RosterChange::CacheAhead?roster:row,fresh);
    const auto now=change==RosterChange::Expired?3000+standalone::hits::LifeMs:3000;
    Check(gc::CapturePrediction(live,seat,component,80,now)&&gc::CaptureDebit(live,seat,component,6,now)&&
          gc::CaptureSet(live,seat,component,38,now)&&gc::CaptureSet(live,seat,component,72,now)&&gc::CaptureSet(live,seat,component,100,now),
          "the same native replica retains prediction, debit and absolute-set ownership after host state changes");
    Check(!gc::effectiveContact.Get()->reportable&&
          !gc::CaptureDebit(live,seat,component,6,now,roster.key.id)&&
          !gc::CaptureSet(live,seat,component+8,25,now),
          "authorized host replay and a different native component keep their stock behavior");
    copies->Observe(scope,roster);
    const auto restored=gc::effectiveContact.Get()->ObserveRoster(scope,roster,true);
    Check(gc::CaptureDebit(restored,seat,component,5,now)&&!gc::effectiveContact.Get()->reportable,
          "restoring the peer row cannot reauthorize a native event already in progress");
    row=roster;row.friendly=true;
    Check(!gc::CaptureDebit(gc::effectiveContact.Get()->ObserveRoster(scope,row,true),seat,component,5,now),
          "a positively released local hostile receives stock handling");
    return 48;
}
}
static void GuestCaptureUnits(){
    namespace gc=standalone::guest_combat;
    namespace h=standalone::hits;
    constexpr std::uintptr_t image=0x140000000ULL;
    constexpr std::uint64_t now=3000,playerId=551,npcId=881;
    constexpr h::Scope scope{41,42,3,4};
    NavigationActor player(0,51),target(2,62),stranger(3,68),projectile(4,54);
    native::Write(player.Address()+0xc0,playerId);native::Write(target.Address()+0xc0,npcId);
    native::Write(stranger.Address()+0xc0,std::uint64_t{99});native::Write(projectile.Address()+0xc0,std::uint64_t{9876});
    alignas(16) std::array<std::uint8_t,0x58> healthBytes{};
    alignas(16) std::array<std::uint8_t,0x140> eventBytes{};
    const auto hp=reinterpret_cast<std::uintptr_t>(healthBytes.data());
    const auto ev=reinterpret_cast<std::uintptr_t>(eventBytes.data());
    native::Write(target.Address()+0x610,hp);native::Write(hp,image+gc::HealthVtable);
    native::Write(hp+0x40,72);native::Write(hp+0x4c,100);
    const auto local=gc::Identify(player.Address());const auto victim=gc::Identify(target.Address());
    float value{};std::uintptr_t storage{};
    native::Write(hp+0x40,0);
    Check(gc::ReadHealth(image,victim,target.Address(),hp,storage,value)&&storage==hp&&value==0,
        "a native zero with a current valid health component is measurable");
    Check(!gc::ReadHealth(image,victim,target.Address(),hp+16,storage,value)&&!storage,
        "a replaced component cannot be used as a terminal readback");
    native::Write(hp+0x40,72);
    gc::ProtectedCopies copies;copies.Select(scope);nr_enemy::View view;
    view.key={scope.run,scope.encounter,1,731,npcId,5};view.paired=view.peerAlive=view.alive=true;view.peerId=91001;
    copies.Remember(scope,view,victim);
    h::Channel channel;ej::Digest secret{};secret[1]=77;channel.Pair(secret);channel.Link(scope,false,now);
    {
        h::Channel localHits;localHits.Pair(secret);localHits.Link(scope,false,now);
        gc::EffectiveContact probe;
        const auto copy=copies.FindCopy(scope,victim);
        probe.Begin(copies,localHits,scope,local,player.handle,copy,image,target.Address(),now,false);
        auto* previous=gc::effectiveContact.Get();gc::effectiveContact.Set(&probe);
        probe.floor=1.f;Check(gc::CaptureSet(scope,player.handle,hp,0,now),"practice keeps its health floor");
        probe.floor=0.f;probe.reportable=false;Check(gc::CaptureSet(scope,player.handle,hp,0,now),"a lost binding cannot originate a terminal write");
        probe.reportable=true;probe.shadow=72.f;
        Check(!gc::CaptureSet(scope,player.handle,hp,0,now),"the exact guest contact may pass the real zero write to the game");
        gc::effectiveContact.Set(previous);
    }
    auto contact=[&](std::uintptr_t type,native::Handle source,float amount,std::uint64_t t=3000){
        native::Write(ev,image+type);native::Write(ev+8,source);native::Write(ev+0x18,std::uint32_t{1});
        native::Write(ev+0x40,amount);
        return gc::CaptureEvent(copies,channel,scope,player.handle,image,ev,target.Address(),t);
    };
    auto finish=[&](float amount,std::uintptr_t caller,std::uint32_t mode,std::uint64_t t=3000){
        return gc::CaptureFinisher(copies,channel,scope,player.handle,image,hp,amount,caller,mode,t);
    };
    constexpr auto move=gc::Sid("fist-kick-face-kill-sync");
    auto observe=[&](std::uint64_t name,std::uint64_t attacker,std::uint64_t defender,std::uint64_t t=3000){
        return gc::ObserveAction(copies,scope,player.handle,view,name,attacker,defender,t);
    };
    {
        constexpr auto ground=gc::Sid("operation-ground-and-pound-finisher-sync");
        h::Channel practice,authority;practice.Pair(secret);authority.Pair(secret);
        practice.Link(scope,false,now);authority.Link(scope,true,now);
        std::array<std::uintptr_t,2> aliasEntry{0,player.Address()};
        const native::Handle seated{reinterpret_cast<std::uintptr_t>(aliasEntry.data()),player.handle.generation};
        Check(gc::ObserveAction(copies,scope,seated,view,ground,playerId,npcId,now),"an alternate live seat handle owns the same player");
        for(unsigned i=0;i<2;++i)
            Check(gc::CapturePracticeFinisher(copies,practice,scope,seated,image,hp,18000.f,71.f,
                gc::FinisherReturn,gc::FinisherMode,now+i,0,true),"each real practice finishing debit is consumed separately");
        native::Write(hp+0x40,1);
        Check(gc::CapturePracticeFinisher(copies,practice,scope,seated,image,hp,18000.f,0.f,gc::FinisherReturn,gc::FinisherMode,now+2,0,true)&&
            !gc::CapturePracticeFinisher(copies,practice,scope,seated,image,hp,18000.f,1.f,gc::FinisherReturn,gc::FinisherMode,now+2,npcId,true)&&
            practice.queued==2,"the health floor generates no new damage and host replay cannot echo");
        native::Write(hp+0x40,72);
        Check(gc::CapturePracticeFinisher(copies,practice,scope,stranger.handle,image,hp,18000.f,71.f,gc::FinisherReturn,gc::FinisherMode,now+2,0,true)&&
            gc::CapturePracticeFinisher(copies,practice,scope,seated,image,hp,18000.f,71.f,gc::FinisherReturn,gc::FinisherMode,now+2,0,false)&&
            practice.queued==2,"a foreign attacker or lost pairing cannot report a practice hit");
        unsigned applied{};
        practice.Flush(now+2,[&](auto bytes){authority.Receive(bytes,now+2);authority.Receive(bytes,now+2);});
        authority.Drain(now+2,[&](const h::Event& e,h::Progress&){
            Check(e.cause==h::Cause::Melee&&e.move==ground&&e.amount==71&&e.target==h::Target{731,5,npcId,91001},
                  "P1 receives the named paired action, correct runner, measured nonlethal amount");
            ++applied;return h::Result::Applied;
        });
        Check(applied==2&&authority.applied==2,"two distinct strikes survive duplicate network packets");
        copies.ForgetFight();
        namespace fx=guest_capture_fixture;
        fx::scope=scope;fx::seat=player.handle;fx::component=hp;
        native::Write(ev,image+gc::HitEvent2);native::Write(ev+8,player.handle);native::Write(ev+0x40,15000.f);
        Check(gc::RunContact(copies,practice,scope,player.handle,image,ev,target.Address(),now,&fx::EarlyPracticeWrite,true)==13&&
            practice.queued==3,"a direct first practice strike survives the 32 ms action sampling interval");
        practice.Flush(now+3,[&](auto bytes){authority.Receive(bytes,now+3);});
        authority.Drain(now+3,[&](const h::Event& e,h::Progress&){
            Check(e.cause==h::Cause::StockMelee&&!e.move&&e.amount==71,"an early native debit is a real contact without an invented melee action");
            return h::Result::Applied;
        });
        Check(authority.applied==3,"the early native strike reaches the host once");
    }
    Check(contact(gc::HitEvent,player.handle,9.f)&&contact(gc::HitEvent2,player.handle,18.f)&&channel.queued==2,
        "both retail dispatch schemas admit a true P2 bullet and a true P2 melee hit");
    const auto types=gc::unknownSchema.load(),invalid=gc::invalidAmount.load(),unowned=gc::unattributed.load();
    Check(contact(0x2,player.handle,9.f)&&contact(gc::HitEvent,player.handle,NAN)&&contact(gc::HitEvent,stranger.handle,2.f)&&
        gc::unknownSchema==types+1&&gc::invalidAmount==invalid+1&&gc::unattributed==unowned+1&&channel.queued==2,
        "unsupported schema, unreadable damage and an unowned attacker have separate observations");
    Check(!finish(72,0,gc::FinisherMode)&&!finish(72,gc::FinisherReturn,1)&&finish(72,gc::FinisherReturn,gc::FinisherMode)&&
        channel.queued==2,"the right native component alone cannot author a P2 kill");
    Check(!observe(move,npcId,playerId)&&copies.CurrentFight(scope,player.handle,now,true)&&
        !copies.CurrentFight(scope,player.handle,now)&&finish(72,gc::FinisherReturn,gc::FinisherMode)&&channel.queued==2,
        "an NPC attacking P2 owns a visual pair and cannot author a guest kill");
    Check(!observe(move,playerId,55555)&&contact(gc::HitEvent2,player.handle,20000.f)&&channel.queued==2,
        "another defender and a numeric finisher marker cannot kill this enemy");
    Check(observe(move,playerId,npcId)&&finish(71,gc::FinisherReturn,gc::FinisherMode)&&channel.queued==2,
        "a partial native debit cannot become a terminal request");
    Check(gc::CaptureFinisher(copies,channel,scope,player.handle,image,hp,72,gc::FinisherReturn,gc::FinisherMode,now,npcId)==false,
        "applying the host death to its exact victim passes through native health");
    Check(gc::CaptureFinisher(copies,channel,scope,player.handle,image,hp,72,gc::FinisherReturn,gc::FinisherMode,now,0,false)&&
        channel.queued==2,"a retained local finisher stays protected after its host pairing expires");
    Check(contact(gc::HitEvent2,player.handle,15000.f)&&finish(72,gc::FinisherReturn,gc::FinisherMode)&&channel.queued==3,
        "a real paired finishing marker and its below-dispatch debit generate only one request");
    std::uint64_t nativeVictim{};
    Check(gc::CaptureFinisher(copies,channel,scope,player.handle,image,hp,72,gc::FinisherReturn,gc::FinisherMode,now,0,true,&nativeVictim)&&
          nativeVictim==npcId&&channel.queued==3,"the verified native debit can finish this same guest body after its marker was sent");
    Check(gc::CaptureFinisher(copies,channel,scope,player.handle,image,hp,72,gc::FinisherReturn,gc::FinisherMode,now,0,true,&nativeVictim)&&
          !nativeVictim&&channel.queued==3,"repeating the same finishing debit cannot kill or submit the same move twice");
    unsigned normal{},terminal{};
    h::Channel host;host.Pair(secret);host.Link(scope,true,now);
    channel.Flush(now,[&](h::Bytes packet){host.Receive(packet,now);});
    host.Drain(now,[&](const h::Event& e,h::Progress&){
        Check(e.target==h::Target{731,5,npcId,91001},
            "each signed contact names both native NPCs from the same paired spawn");
        if(e.cause==h::Cause::Finisher){Check(e.amount==0,"the finisher carries no arbitrary damage");++terminal;}else ++normal;
        return h::Result::Applied;
    });
    Check(terminal==1&&normal==2,"ordinary and terminal causes remain distinct on the signed socket payload");
    auto late=now+gc::ActionFreshMs+1;
    Check(!copies.CurrentFight(scope,player.handle,late)&&finish(72,gc::FinisherReturn,gc::FinisherMode,late)&&channel.queued==3,
        "a late finisher cannot reuse an old offensive pair");
    Check(copies.RememberProjectile(scope,local,projectile.Address(),now)&&contact(gc::HitEvent,projectile.handle,11.f)&&channel.queued==4,
        "a hit from the exact projectile returned by the verified local throw can damage the paired enemy");
    native::Write(projectile.Address()+0x94,projectile.handle.generation+1);
    auto reused=projectile.handle;++reused.generation;
    Check(contact(gc::HitEvent,reused,11.f)&&channel.queued==4,"a recycled projectile cannot inherit throw ownership");
    copies.ForgetFight();
    namespace fixture=guest_capture_fixture;
    fixture::scope=scope;fixture::seat=player.handle;fixture::component=hp;fixture::calls=0;
    native::Write(ev,image+0x552);native::Write(ev+8,player.handle);
    const auto budget=channel.queued.load();
    Check(gc::RunContact(copies,channel,scope,player.handle,image,ev,target.Address(),now,&fixture::Stock)==31&&GetLastError()==782&&
        fixture::calls==1&&channel.queued==budget+3&&!gc::effectiveContact.Get(),
        "an unrecognized true P2 dispatch runs stock once, retains return/error, and records three distinct real health writes");
    Check(!gc::CaptureDebit(scope,player.handle,hp,50.f,now),"a health callback after the native dispatch is ordinary stock");
    native::Write(ev,image+gc::HitEvent);native::Write(ev+0x40,20001.f);
    Check(gc::RunContact(copies,channel,scope,player.handle,image,ev,target.Address(),now,&fixture::Dry)==17&&
        fixture::calls==2&&channel.queued==budget+3,"an oversized non-finisher without a native debit creates no request");
    Check(gc::RunContact(copies,channel,scope,player.handle,image,ev,target.Address(),now,&fixture::OverflowWithSet)==9&&
        fixture::calls==3&&channel.queued==budget+4,"only the confirmed 72 to 68 difference of an oversized stock form is reported");
    native::Write(ev+0x40,12.f);
    Check(gc::RunContact(copies,channel,scope,player.handle,image,ev,target.Address(),now,&fixture::Stock)==31&&
        fixture::calls==4&&channel.queued==budget+7,"the stock hit reaction runs once and submits only its three distinct native debits");
    Check(gc::RunContact(copies,channel,scope,player.handle,image,ev,target.Address(),now,&fixture::Dry)==17&&
        fixture::calls==5&&channel.queued==budget+8,"a measured contact without a native debit uses its signed source amount once");
    Check(gc::RunContact(copies,channel,scope,player.handle,image,ev,target.Address(),now,&fixture::OversizedDebit)==33&&
        fixture::calls==6&&channel.queued==budget+8,"a rejected native write cannot become a second fallback damage claim");
    Check(gc::RunContact(copies,channel,scope,player.handle,image,ev,target.Address(),now,&fixture::ParentDispatch)==23&&
        channel.queued==budget+9,"a nested hit is credited once across the parent debit, absolute set and nominal contact");
    Check(observe(move,playerId,npcId)&&gc::RunContact(copies,channel,scope,player.handle,image,ev,target.Address(),now,&fixture::Dry)==17&&
        channel.queued==budget+9,"visible melee with no native debit cannot create a signed hit or impact");
    copies.ForgetFight();
    native::Write(hp+0x40,1);
    Check(gc::RunContact(copies,channel,scope,player.handle,image,ev,target.Address(),now,&fixture::Dry,true)==17&&
        channel.queued==budget+9,"a stock hit while practice HP is one cannot invent damage");
    native::Write(hp+0x40,72);
    auto afterStock=channel.queued.load();
    native::Write(ev,image+0x552);fixture::copies=&copies;fixture::roster=view;
    for(const auto change:{fixture::RosterChange::Death,fixture::RosterChange::Unpaired,fixture::RosterChange::Rebound,
            fixture::RosterChange::Missing,fixture::RosterChange::LostOffer,fixture::RosterChange::CacheAhead,fixture::RosterChange::Expired}){
        fixture::change=change;
        Check(gc::RunContact(copies,channel,scope,player.handle,image,ev,target.Address(),now,&fixture::ChangeDuringContact)==48&&
            channel.queued==afterStock,"a host row changing during the stock call leaves physical guest HP and signed request count unchanged");
    }
    fixture::copies=nullptr;
    alignas(16) std::array<std::uint8_t,0x58> replacement{};
    const auto newer=reinterpret_cast<std::uintptr_t>(replacement.data());
    native::Write(target.Address()+0x610,newer);
    Check(!finish(72,gc::FinisherReturn,gc::FinisherMode)&&gc::CaptureFinisher(copies,channel,scope,player.handle,image,newer,
        72,gc::FinisherReturn,gc::FinisherMode,now)&&channel.queued==afterStock,
        "a replaced health component loses the old lease and protects the new component while its fields initialize");
    native::Write(target.Address()+0x610,hp);copies.RefreshComponent(scope,view,victim);
    view.peerAlive=false;copies.Observe(scope,view);
    Check(contact(gc::HitEvent,player.handle,9.f)&&channel.queued==afterStock,"a host-dead target remains protected and cannot receive new hits");
    view.peerAlive=true;view.friendly=true;copies.Observe(scope,view);
    Check(!contact(gc::HitEvent,player.handle,9.f),"a now-friendly actor is no longer a hostile copy");
    view.friendly=false;copies.Remember(scope,view,victim);
    Check(observe(move,playerId,npcId),"a fresh active pair can be observed");
    native::Write(target.Address()+0x94,target.handle.generation+1);
    Check(!finish(72,gc::FinisherReturn,gc::FinisherMode)&&!copies.CurrentFight(scope,player.handle,now,true)&&channel.queued==afterStock,
        "a recycled native victim cannot receive or display the previous pair");
    copies.Select({41,42,3,5});
    Check(!copies.CurrentFight(scope,player.handle,now,true)&&!copies.Find(scope,victim),"encounter teardown clears the melee receipt");
}
