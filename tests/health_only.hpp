#pragma once
#include "../src/guest_combat.hpp"

namespace r30_health_fixture {
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
enum class StockResult {Full,Dry,Clamped,Retired,Nested};

// Feed the production contact dispatcher a guest-owned native event and its actual HP writes.
struct Source {
    static constexpr std::uintptr_t image=0x140000000ULL;
    NavigationActor victim{2,57};
    alignas(16) std::array<std::uint8_t,0x88> storage{};
    h::Scope scope{};native::Handle player{};
    h::Time now{};StockResult result{};
    gc::ProtectedCopies* owners{};h::Channel* stream{};
    static inline thread_local Source* active{};
    std::uintptr_t Hp()const{return reinterpret_cast<std::uintptr_t>(storage.data());}
    static std::uint8_t __fastcall Stock(void* event,void* target){
        auto& s=*active;
        Check(reinterpret_cast<std::uintptr_t>(target)==s.victim.Address(),"the stock hit retains its physical target");
        if(s.result==StockResult::Dry)return 73;
        if(s.result==StockResult::Nested){
            s.result=StockResult::Full;
            return gc::RunContact(*s.owners,*s.stream,s.scope,s.player,image,reinterpret_cast<std::uintptr_t>(event),
                                  s.victim.Address(),s.now,Stock);
        }
        const auto hp=s.Hp();
        Check(!gc::CapturePrediction(s.scope,s.player,hp,50000.f,s.now)&&!gc::CaptureDebit(s.scope,s.player,hp,50000.f,s.now),
              "the guest's verified stock finishing strike can change its own copy");
        if(s.result==StockResult::Clamped){
            native::Write(hp+0x40,96);
        }else{
            Check(!gc::CaptureSet(s.scope,s.player,hp,0,s.now),"the guest can make the actual terminal HP write");
            native::Write(hp+0x40,0);
            if(s.result==StockResult::Retired)s.victim.slot[1]=0;
        }
        return 73;
    }
    void Run(gc::ProtectedCopies& copies,h::Channel& hits,h::Scope link,const NavigationActor& local,
             const nr_enemy::View& row,h::Time tick,StockResult outcome){
        scope=link;player=local.handle;now=tick;result=outcome;owners=&copies;stream=&hits;
        victim.slot[1]=victim.Address();
        native::Write(victim.Address()+0xc0,row.key.id);native::Write(victim.Address()+0x610,Hp());
        native::Write(Hp(),image+gc::HealthVtable);native::Write(Hp()+0x40,100);native::Write(Hp()+0x4c,100);
        copies.Select(link);copies.Remember(link,row,gc::Identify(victim.Address()));
        alignas(16) std::array<std::uint8_t,0x88> bytes{};
        const auto event=reinterpret_cast<std::uintptr_t>(bytes.data());
        native::Write(event,image+gc::HitEvent2);native::Write(event+8,player);
        native::Write(event+0x18,std::uint32_t{1});native::Write(event+0x40,50000.f);
        active=this;
        const auto answer=gc::RunContact(copies,hits,link,player,image,event,victim.Address(),tick,Stock);
        active=nullptr;
        Check(answer==73,"the guest keeps the stock contact result");
    }
};

inline void SourceCases(){
    const h::Scope scope{101,202,3,1};
    const nr_enemy::View row{{3,1,9,77,1987,2},100,true,true,true,false,true,2,100.f,31442};
    NavigationActor player(0,13);native::Write(player.Address()+0xc0,std::uint64_t{555});
    ej::Digest secret{};secret[3]=31;
    const auto key=ej::Hmac(secret,join_flow::Text("Standalone-r23-guest-enemy-hit"));
    const auto check=[&](StockResult outcome,unsigned path){
        gc::ProtectedCopies copies;h::Channel guest;guest.Pair(secret);guest.Link(scope,false,100);Source source;
        NavigationActor replacement(2,58);
        source.Run(copies,guest,scope,player,row,100,outcome);
        auto dead=row;dead.alive=false;dead.killed=true;
        if(outcome==StockResult::Retired){
            Check(!guest.queued,"a vanished native actor alone cannot prove a finishing hit");
            copies.FlushHealthOnly(scope,dead,110,guest);
            Check(!guest.queued,"an unconfirmed or host-originated death cannot release a guest hit");
            dead.guestDeathReported=true;
            if(path==1)++dead.key.book;
            if(path==2)++dead.peerId;
            if(path==3){auto next=scope;++next.run;copies.Select(next);}
            if(path==5){
                native::Write(replacement.Address()+0xc0,row.key.id);
                source.victim.slot[1]=replacement.Address();
            }
            const auto release=path==4?100+h::LifeMs:160;
            guest.Link(scope,false,release);copies.FlushHealthOnly(scope,dead,release,guest);
            copies.FlushHealthOnly(scope,dead,release,guest);
        }
        const bool expected=outcome!=StockResult::Dry&&!path;
        Check(guest.queued==(expected?1u:0u),"only a measured hit or a matched positive guest death queues one report");
        unsigned packets{};
        guest.Flush(outcome==StockResult::Retired?160:100,[&](h::Bytes wire){
            h::Kind kind{};h::Event event{};unsigned age{};
            Check(h::Decode(key,wire,kind,event,age)&&kind==h::Kind::Request&&event.target==h::Target{77,2,1987,31442},
                  "the signed hit retains both enemy IDs and the same spawn occurrence");
            const bool small=outcome==StockResult::Clamped;
            Check(event.cause==(small?h::Cause::StockMelee:h::Cause::HealthOnly)&&event.amount==(small?4.f:50000.f)&&event.move==0&&
                  age==(outcome==StockResult::Retired?60u:0u),"stock readback determines the amount and retains the original capture time");
            ++packets;
        });
        Check(packets==(expected?1u:0u),"each eligible finishing contact yields one signed request");
    };
    for(const auto outcome:{StockResult::Full,StockResult::Dry,StockResult::Clamped,StockResult::Nested})check(outcome,0);
    for(unsigned path=0;path<6;++path)check(StockResult::Retired,path);
}
inline void HostCases(){
    using H=h::Health;using R=h::Result;
    const h::Event event{host_hit_fixture::scope,9,host_hit_fixture::target,50000.f,h::Cause::HealthOnly};
    h::HostResolver resolver;host_hit_fixture::Game game;h::Progress progress;
    auto invalid=event;invalid.cause=h::Cause::Contact;
    Check(!h::Valid(invalid)&&h::Valid(event)&&!h::IsMelee(event.cause),"only the typed health report can carry 50,000 without a reaction");
    invalid=event;invalid.move=42;Check(!h::Valid(invalid),"a health-only report cannot request a move");
    invalid=event;invalid.amount=49999;Check(!h::Valid(invalid),"unobserved large amounts are refused");
    Check(resolver.Step(event,progress,game)==R::Retry&&game.writes==1&&game.lastAmount==50000,"P1 issues the measured raw amount once");
    game.observed.health=4;
    Check(resolver.Step(event,progress,game)==R::Retry&&game.writes==1,"a partial host readback cannot acknowledge the larger amount");
    game.observed.health=0;
    Check(resolver.Step(event,progress,game)==R::Applied&&!game.confirms&&game.writes==1,"host health readback can succeed while its native enemy is alive");
    progress={};game.observed.state=H::GuestReportedZero;
    Check(resolver.Step(event,progress,game)==R::Applied&&game.writes==1,"the confirmed counterpart at zero needs no second write");
    game.observed.state=H::MirroredGuestKill;
    Check(resolver.Step(event,progress,game)==R::Applied&&game.writes==1,"a previously mirrored guest kill receives a late health acknowledgment");
    game.observed.state=H::Killed;
    Check(resolver.Step(event,progress,game)==R::Refused&&game.writes==1,"an independent host kill cannot turn a late hit into guest credit");
    game=host_hit_fixture::Game{};game.observed.health=60000;progress={};
    Check(resolver.Step(event,progress,game)==R::Retry&&game.writes==1,"a large-HP target can survive the same raw hit");
    game.observed.health=10000;
    Check(resolver.Step(event,progress,game)==R::Applied&&!game.confirms,"a surviving target acknowledges the exact native health difference");
}
inline void Units(){SourceCases();HostCases();}
}
