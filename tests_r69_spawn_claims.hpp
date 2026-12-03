#pragma once
// Included after the Jackson binding fixture so both roles use its actual combat roster.
namespace gc69=standalone::guest_combat;
namespace hits69=standalone::hits;

inline void ClaimControls(){
    using namespace w;
    Ledger ledger;ledger.Link(Room,false);auto birth=Birth(0);birth.slot=1;
    const LocalBody provisional{710,0x1000,0,0},live{710,0x1000,5,0x2000},winner{711,0x3000,6,0x4000};
    const Message message{Room,birth,1,false,true,false,RunnerType};
    Check(ledger.RememberEarly(Room,Runner,provisional,100)&&ledger.RememberEarly(Room,Runner,winner,101),"two early native bodies");
    Check(ledger.Receive(message,200,true)&&ledger.Receive(message,230,true),"repeated signed birth has a single reservation");
    auto choice=ledger.Peek(Room);auto alternate=RunnerType;++alternate.sourceId;
    auto wrong=alternate;++wrong.archetype;
    Check(!ledger.ConfirmClaim(Room,choice,provisional,live,wrong)&&ledger.ConfirmClaim(Room,choice,provisional,live,alternate),
          "same class and archetype can accept the native constructor once its handle resolves");
    LocalBody recycled=live;++recycled.generation;
    Check(!ledger.ConfirmClaim(Room,choice,live,recycled,alternate),"a recycled handle cannot inherit an accepted constructor");
    Check(!ledger.Bind(Room,choice,winner,{Match::Identity,1},[]{return false;})&&!ledger.SeparateClaim(Room,live),
          "before combat binding there is no separate local target");
    Check(ledger.Bind(Room,choice,winner,{Match::Identity,1},[]{return true;})&&ledger.SeparateClaim(Room,live)==1&&
          !ledger.SeparateClaim(Room,winner)&&!ledger.SeparateClaim(Room,recycled),"only the physically different, exact accepted body owns local hits");
    const LocalBody surplus{712,0x5000,7,0x6000};ledger.RetireUnassigned(Room,surplus,Runner,300);
    Check(ledger.Receive(message,8299,true)&&!ledger.MayRetire(Room,surplus,8299)&&ledger.MayRetire(Room,surplus,8300)&&
          !ledger.MayRetire(Room,live,8300),"the eight-second cleanup still targets a genuinely surplus body");
    Ledger race;race.Link(Room,false);
    Check(race.RememberEarly(Room,Runner,live,100)&&race.Receive({Room,{},0,false,true},8200),"an unclaimed body becomes eligible for cleanup");
    const auto scheduled=race.Maintain(Room,8200);
    Check(scheduled.job==Job::Retire&&scheduled.pending.body==live&&race.MayRetire(Room,live,8200),"retirement can be scheduled before a host report");
    Check(race.Receive(message,8201,true)&&!race.MayRetire(Room,live,8201),"a newly arrived birth cancels the scheduled native death");
    auto later=Room;++later.encounter;ledger.Link(later,false);
    Check(!ledger.SeparateClaim(later,live)&&!ledger.Receive(message,8500,true),"an earlier encounter cannot donate its local hit recipient");
}

struct ClaimHealth {
    alignas(16) std::array<std::uint8_t,0x58> storage{};
    explicit ClaimHealth(w::LocalBody body){
        const auto address=reinterpret_cast<std::uintptr_t>(storage.data());
        native::Write(body.actor+0x610,address);
        native::Write(address,en::base+gc69::HealthVtable);native::Write(address+0x40,100);native::Write(address+0x4c,100);
    }
    int Current()const{int value{};std::memcpy(&value,storage.data()+0x40,sizeof(value));return value;}
};
inline void __fastcall StockClaimHit(void* victim,void* event,void* scratch,std::uintptr_t a,std::uintptr_t b){
    auto& calls=*static_cast<unsigned*>(scratch);const auto target=reinterpret_cast<std::uintptr_t>(victim),hit=reinterpret_cast<std::uintptr_t>(event);
    std::uintptr_t component{};int value{};float amount{};
    Check(a==1&&b==2&&gc69::NativeWeaponFrame::Nested(target,hit)&&native::Read(target+0x610,component)&&
          gc69::NativeWeaponFrame::Owns(component)&&native::Read(component+0x40,value)&&native::Read(hit+0x40,amount),"the stock callback receives the correct native victim exactly once");
    native::Write(component+0x40,(std::max)(0,value-static_cast<int>(amount)));++calls;SetLastError(917);
}
inline void EmptyClaimResponse(void*,void*,void*,std::uintptr_t,std::uintptr_t){}
inline std::string ClaimExchange(bool guest,Fixture& f,ej::Udp& udp,ej::Address peer,nr_enemy::Link link,ej::Digest secret){
    const hits69::Scope scope{Room.host,Room.guest,Room.run,Room.encounter};
    auto& stream=gc69::channel;stream.Pair(secret);const auto start=GetTickCount64();stream.Link(scope,!guest,start);
    enemy_root_fixture::WaveGame census;census.now=start;
    en::book.AfterStandaloneFrame(census,ej::VmCallSite,1);
    const auto selected=guest?f.bodies[4]:f.bodies[1];
    ClaimHealth sharedHealth(selected);
    unsigned localContacts{},stockMelee{},hostDebits{};
    if(guest){
        const auto claimed=f.bodies[1];ClaimHealth localHealth(claimed);NavigationActor player(0,42);native::Write(player.Address()+0xc0,w::Id{123});
        gc69::ProtectedCopies owners;owners.Select(scope);
        const auto roster=en::book.Local(selected.id);
        Check(roster.paired&&roster.alive&&!roster.friendly&&roster.peerAlive&&roster.peerId==58866,"the native enemy census confirmed the shared living target");
        owners.Remember(scope,roster,gc69::Identify(selected.actor));
        const auto spawn=Birth(1);const w::Message seen{Room,spawn,12,false,true,false,RunnerType};
        for(const auto [elapsed,amount]:std::array<std::pair<unsigned,float>,2>{{{14000,30.f},{19000,900.f}}}){
            const auto now=start+elapsed;link.at=now;
            // Repeat the host birth already authenticated by the two endpoints, with the observation clock advanced.
            Check(en::ReceiveWave(seen,link,now)&&en::waveOrders.Maintain(Room,now).job!=w::Job::Retire&&
                  !en::waveOrders.MayRetire(Room,claimed,now),"the accepted native actor stays available at both recorded contact times");
            gc69::WeaponAttack hit{};hit.Put(8,f.actors[4]->handle);hit.Put(0x18,0u);hit.Put(0x20,w::Id{0x226cdcf298320a8cULL});hit.Put(0x40,amount);
            auto apply=[&](w::LocalBody victim){return gc69::LocalClaimResponse(link,now,en::base,player.handle,StockClaimHit,
                reinterpret_cast<void*>(victim.actor),hit.data.data(),&localContacts,1,2,19);};
            Check(!apply(claimed),"another actor cannot originate P2's local shot");
            hit.Put(8,player.handle);Check(!apply(selected),"the selected combat runner stays on the ordinary shared hit path");
            Check(apply(claimed)&&GetLastError()==917&&!gc69::NativeWeaponFrame::active,"complete the one native damage callback and preserve its result");
            Check(localHealth.Current()==(amount==30.f?70:0)&&sharedHealth.Current()==100&&!stream.queued,
                  "only the local fixture recipient changes HP and no guest hit crosses the wire");
        }
        for(unsigned i=3;i<5;++i){
            const auto& stab=r34_weapon_tests::strikes[i];gc69::WeaponAttack hit{};
            hit.Put(8,player.handle);hit.Put(0x18,1u);hit.Put(0x20,stab.impact.weapon);hit.Put(0x40,stab.amount);
            hit.Put(0x110,stab.impact.worldPoint);hit.Put(0x120,stab.impact.direction);
            const auto event=reinterpret_cast<std::uintptr_t>(hit.data.data());
            Check(gc69::GuestWeaponResponse(owners,stream,scope,player.handle,selected.actor,event,stab.amount,stab.impact,start,
                  EmptyClaimResponse,nullptr,1,1,0),"the two Jackson switchblade contacts use the verified shared target");
            ++stockMelee;
        }
    }
    hits69::Time done{};
    while(GetTickCount64()-start<5000){
        const auto now=GetTickCount64();stream.Link(scope,!guest,now);
        std::array<std::uint8_t,512> bytes{};sockaddr_in from{};
        for(int n=udp.Receive(from,bytes);n>=0;n=udp.Receive(from,bytes))
            Check(peer.Same(from)&&stream.Receive(hits69::Bytes(bytes).first(static_cast<unsigned>(n)),now),"paired melee exchange");
        if(!guest)stream.Drain(now,[&](const hits69::Event& e,hits69::Progress&){
            const auto row=en::book.Local(selected.id);
            Check(row.paired&&e.target==hits69::Target{Runner,Birth(1).occurrence,row.peerId,row.key.id}&&
                  e.serial>=1&&e.serial<=2&&e.cause==hits69::Cause::WeaponMelee&&e.amount==12.f&&
                  e.melee==r34_weapon_tests::strikes[static_cast<unsigned>(e.serial)+2].impact,"P1 receives the original switchblade contact on its actual roster pair");
            native::Write(reinterpret_cast<std::uintptr_t>(sharedHealth.storage.data())+0x40,sharedHealth.Current()-12);
            ++hostDebits;return hits69::Result::Applied;
        });
        stream.Flush(now,[&](hits69::Bytes wire){
            Check(udp.Send(peer,wire),"send the signed hit or receipt");
            if(guest)Check(udp.Send(peer,wire),"duplicate guest contact for idempotence");
        });
        if(guest?stream.acknowledged==2:stream.applied==2){
            if(!done)done=now;
            if(guest||now-done>300){
                Check(guest?(stockMelee==2&&localContacts==2&&stream.queued==2):(hostDebits==2&&sharedHealth.Current()==76&&stream.duplicates>=2),
                      "only two shared wounds were credited, each once");
                return "{\"waves\":"+en::waveOrders.ReportJson()+",\"localNativeContacts\":"+std::to_string(localContacts)+
                    ",\"pairedMeleeQueued\":"+std::to_string(stockMelee)+",\"pairedMeleeApplied\":"+std::to_string(hostDebits)+
                    ",\"pairedMeleeAcknowledged\":"+std::to_string(stream.acknowledged.load())+"}";
            }
        }
        Sleep(4);
    }
    throw std::runtime_error("separate native contacts and paired switchblade hits did not converge");
}
