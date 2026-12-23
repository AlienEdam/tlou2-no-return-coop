#pragma once
#include "shared_melee.hpp"
#include "../src/hit_wire.hpp"
#include "../src/host_hits.hpp"
#include "../src/host_wounds.hpp"
#include "../src/encounter_scoreboard.hpp"
#include "../src/finisher_presentation.hpp"
#include "../src/lib/run-join/encounter-join/peer_death_melee.hpp"

namespace shared_melee_tests {
namespace hit=standalone::hits;
struct ContactWorld {
    float hp{};
    bool lost{},blocked{};
    unsigned writes{},reactions{},confirmed{};
    hit::MeleeApplication meleeApplication{};
    hit::Observation Inspect(const hit::Event&,const hit::Progress& progress){
        if(progress.issued&&lost){lost=false;return {};}
        return {hp>0?hit::Health::Alive:hit::Health::Killed,{12,17,57,77},0,hp,0,writes};
    }
    bool Issue(const hit::Event&,const hit::Observation&,unsigned amount){
        hp=(std::max)(0.f,hp-amount);++writes;
        meleeApplication={true,true,true,true,true};
        auto& response=meleeApplication.reaction;
        for(unsigned i=0;i<2;++i)if(!response.Block(blocked))++reactions;
        return true;
    }
    bool Confirm(const hit::Event&,const hit::Observation&){++confirmed;return true;}
};
struct HostCopy {
    float hp{85};
    unsigned writes{};
    standalone::host_wounds::Reading Read(const hit::Event&,hit::Stamp,bool=false){
        return {standalone::host_wounds::State::Alive,{12,17,57,77},hp,true};
    }
    bool Lower(const hit::Event& hit,const standalone::host_wounds::Reading&){
        ++writes;hp=hit.health.after;return true;
    }
};
// Reverse the host stream independently. Its signed HP is a ceiling on the
// receiving seat, so a late receipt must not add the same damage a second time.
inline void HostSequence(bool reverse){
    namespace hw=standalone::host_wounds;
    const hit::Scope room{8176543153468222226ULL,4645924501510955881ULL,1,1};
    const hit::Target life{5454861603677196160ULL,0,14514635994184636453ULL,14514635994184636453ULL};
    auto owner=std::make_unique<hit::Channel>(hit::Origin::Host),copy=std::make_unique<hit::Channel>(hit::Origin::Host);
    owner->Pair({});copy->Pair({});owner->Link(room,true,1000);copy->Link(room,false,1000);
    const auto queue=[&](hit::Target target,float before,float after){
        return owner->QueueHostWound(room,target,hit::Cause::MeasuredMelee,{before,after},{1,15},1000);
    };
    for(unsigned i=1;i<6;++i)Check(queue({3,2,1,4},30,15)==i,"advance independent host serial");
    Check(queue(life,85,70)==6&&queue(life,55,40)==7&&queue(life,25,10)==8&&queue(life,10,0)==9,
        "M012 four host contacts");
    std::vector<std::vector<std::uint8_t>> packets;
    owner->Flush(1000,[&](hit::Bytes packet){packets.emplace_back(packet.begin(),packet.end());return true;});
    Check(packets.size()==9,"host wound frames");
    packets.erase(packets.begin(),packets.begin()+5);
    if(reverse)std::reverse(packets.begin(),packets.end());
    HostCopy game;
    for(unsigned i=0;i<4;++i){
        const auto now=1001+i;
        for(int n=0;n<2;++n)Check(copy->Receive(packets[i],now),"duplicated host wound");
        copy->Drain(now,[&](const hit::Event& e,hit::Progress& p){return hw::Settle(e,p,game);});
    }
    Check(copy->applied==4&&game.writes==(reverse?1u:3u)&&game.hp==10&&
          copy->MeleeJson().find("\"ownerHost\":true")!=std::string::npos,
          "host terminal contact leaves one death to roster and older ceilings never debit twice");
}
// The roster gate is shared with humans. Reuse the recorded human life and
// inject two protected contacts with an independently verified hit between
// their serials. Delivery order need not match the send order.
inline void HumanRecovery(){
    using namespace human_death_tests;
    for(bool first:{false,true})for(bool ordinary:{false,true}){
        auto book=std::make_unique<ej::EnemyBook>();
        host_hit_fixture::Roster game;
        book->Configure(ej::Role::Host,true,ej::EnemyFollow::Off);
        book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
        book->Link(1,true);book->EnterStandaloneEncounter();
        const auto birth=book->NaturalSpawn(Spawner).key;
        Check(book->RecordSpawn(birth,77,Enemy,ej::WaveSpawnRecipe,false,500,false,0,true,Gen),"human registration");
        const auto poll=[&](Id at){game.now=at;book->AfterStandaloneFrame(game,ej::VmCallSite,1);};
        poll(600);
        ej::EnemyPage page{};
        Check(book->Build(610,true,Host,Guest,page)&&page.count==1,"human binding");
        page.role=ej::Role::Join;page.sender=Guest;page.receiver=Host;
        book->Receive(page,620);poll(850);
        const auto row=book->TrialAt(0);
        const auto reserve=[&](Id serial,Id at){return book->ProtectGuestMelee(row,Host,Guest,Enemy,Gen,serial,at);};
        const auto loss=[&](Id serial,Id at){return book->NoteGuestDamage(row,Host,Guest,Enemy,Gen,6,1,at,serial);};
        Check(loss(1,900)&&reserve(2,1000)&&reserve(4,1100),"older wound and two distinct protected contacts");
        auto notice=page;
        notice.entries[0].flags=ej::EnemyDead;notice.entries[0].deathTarget=Enemy;notice.guestDeaths=true;
        const auto report=[&](Id at){
            ++page.serial;page.entries[0].flags=ej::EnemyDead;book->Receive(page,at);book->Receive(notice,at);
        };
        if(first)report(1200);
        Check(!loss(3,1099)&&!loss(2,1250)&&!loss(4,1250),"stale evidence and both protected readbacks excluded");
        if(ordinary)Check(loss(3,1300),"a different verified debit inside the receipt window");
        if(!first)report(1400);
        game.reading.health=1;
        for(Id now=1500;now<=3500;now+=200){
            Check(!reserve(2,now)&&!reserve(4,now),"retries cannot erase the independent debit");
            book->Receive(notice,now);poll(now);
        }
        ej::EnemyPage result{};
        Check(book->Build(3510,true,Host,Guest,result)&&result.count==1&&
              result.entries[0].flags==(ordinary?ej::EnemyDead:ej::EnemyAlive),
              "human death requires separate damage in either order");
    }
}
inline void RecoveryOrders(){
    using namespace r194_tests;
    // M047 helper serial 2 left 46 -> 6. Inject an ordinary guest 5 -> 0
    // after release. Its five points leave the host alive, with no lethal proof.
    constexpr Id helper=166764078,debit=helper+500;
    unsigned orders{};
    for(int delta:{-150,-16,-1,1,16,150})for(unsigned delay:{20u,96u,190u})for(unsigned step:{100u,200u,500u,1000u}){
        r194_tests::Fixture f;
        f.book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
        const auto row=f.book->TrialAt(0);
        const auto protect=[&](Id serial,Id at){return f.book->ProtectGuestMelee(row,Host,Guest,row.peerId,Gen(0),serial,at);};
        Check(protect(2,helper),"reserve M047 helper");
        const auto notice=static_cast<Id>(static_cast<std::int64_t>(debit)+delta);
        const auto report=[&]{f.PeerDead(0,notice);f.book->Receive(f.Proof(0),notice);};
        if(delta<0)report();
        const hit::Event ordinary{{Host,Guest,1,1},3,{row.key.spawner,row.key.occurrence,row.peerId,row.key.id},
                                  5.f,hit::Cause::MeasuredMelee,0,{},{},{5,0}};
        const float before=6.f,after=before-ordinary.amount;
        Check(hit::Valid(ordinary)&&f.book->TrialAt(0).guestDeathReported==(delta<0)&&after==1&&
              f.book->NoteGuestDamage(row,Host,Guest,row.peerId,Gen(0),before,after,debit,ordinary.serial),
              "separately attributed ordinary loss survives either notice order");
        if(delta>0)report();
        f.scene.reading.health=after;
        const auto first=(std::max)(notice,debit)+delay;
        for(unsigned age=0;age<=2000;age+=step){
            const auto now=first+age;
            Check(!protect(2,now)&&!f.book->NoteGuestDamage(row,Host,Guest,row.peerId,Gen(0),46,6,now,2),
                  "a helper retry cannot replace or restart later evidence");
            f.Frame(now);
            f.Counts(age<2000?9:8,age<2000?0:1,0);
        }
        f.Frame(first+2200);f.Frame(first+2400);f.Frame(first+4400);
        Check(f.scene.calls[0]==1&&f.book->TrialAt(0).killed,"one death after two seconds of fresh low samples");
        ++orders;
    }
    Check(orders==72,"all M047 orders");
    // A later serial can be queued before the earlier one enters stock.
    // Its verified lethal proof must survive that receipt order too.
    for(bool first:{false,true}){
        r194_tests::Fixture f;
        f.book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
        const auto row=f.book->TrialAt(0);
        const auto report=[&](Id now){f.PeerDead(0,now);f.book->Receive(f.Proof(0),now);};
        Check(f.book->ProtectGuestMelee(row,Host,Guest,row.peerId,Gen(0),2,helper),"helper reserved after receipt");
        if(first)report(helper+1);
        Check(f.book->NotePlayerLethal(row,Host,Guest,row.peerId,{3,helper-1,Gen(0)},helper+2),
              "separately verified lethal serial");
        if(!first)report(helper+3);
        f.Counts(8,1,0);
    }
    HumanRecovery();
    std::puts("PASS r796 M047 72 ordinary recovery orders after protected melee, one host death each");
    std::puts("PASS r796 human protected retries and an independent debit between two protected serials");
}
inline void Contacts(){
    RecoveryOrders();
    HostSequence(false);HostSequence(true);
    namespace fp=standalone::finisher_presentation;
    namespace sc=standalone::scoreboard;
    namespace ej=encounter_join;
    using U=std::uint64_t;
    using Packet=std::vector<std::uint8_t>;
    for(bool late:{false,true})for(bool reverse:{false,true})for(bool blocked:{false,true}){
        const hit::Scope scope=late?hit::Scope{5015593297946630598ULL,12307821990591415219ULL,1,1}:
            hit::Scope{8176543153468222226ULL,4645924501510955881ULL,1,1};
        const hit::Target target=late?hit::Target{8410816843716098218ULL,5,8419387590394666736ULL,8419387590394666736ULL}:
            hit::Target{5454861603677196160ULL,0,14514635994184636453ULL,14514635994184636453ULL};
        auto guest=std::make_unique<hit::Channel>(),host=std::make_unique<hit::Channel>();
        guest->Pair({});host->Pair({});guest->Link(scope,false,1000);host->Link(scope,true,1000);
        const unsigned first=late?6:9;
        for(unsigned i=1;i<first;++i)Check(guest->Queue(scope,{1,1,2,3},1,1000),"advance wire serial");
        for(unsigned i=0;i<3;++i){
            const float hp=late?(i?33.f:70.f):100.f-30*i,damage=late?12.f:15.f;
            const auto weapon=late?14373038215927900109ULL:7692253418644183296ULL;
            const auto serial=(late?i==2:i>0)?guest->QueueWeaponMelee(scope,target,damage,1000,{weapon,{1,2,3,1},{0,0,1,0}}):
                guest->QueueMeasured(scope,target,hit::Cause::MeasuredMelee,{hp,hp-damage},1000);
            Check(serial==first+i,"saved guest serial");
        }
        std::vector<Packet> packets;
        guest->Flush(1000,[&](hit::Bytes data){packets.emplace_back(data.begin(),data.end());return true;});
        Check(packets.size()==first+2,"three signed requests");
        packets.erase(packets.begin(),packets.begin()+first-1);
        if(reverse)std::reverse(packets.begin(),packets.end());
        for(auto& packet:packets)for(int n=0;n<2;++n)Check(host->Receive(packet,1001),"admit duplicate");
        ContactWorld world{late?70.f:100.f,true,blocked};
        hit::HostResolver resolver;
        unsigned hostWrites{};
        const auto apply=[&](const hit::Event& e,hit::Progress& p){
            const auto result=resolver.Step(e,p,world);
            if(result==hit::Result::Applied){
                if(!late){world.hp-=15;++hostWrites;}
                else if(e.serial==6){Check(world.hp==58,"M227 request 6");world.hp=33;++hostWrites;}
                else if(e.serial==7){Check(world.hp==21,"M227 before host kill");world.hp=0;++hostWrites;}
            }
            return result;
        };
        host->Drain(1002,apply);
        Check(world.writes==1&&!host->applied,"lost readback holds later contacts");
        host->Drain(1050,apply);host->Drain(1100,apply);
        for(auto& packet:packets)host->Receive(packet,1101);
        host->Drain(1102,apply);
        Check(world.writes==(late?2u:3u)&&host->applied==world.writes&&host->refused==unsigned(late)&&
              world.reactions==(blocked?0:world.writes)&&!world.confirmed,"charge once, reaction permission independent");
        if(!late){Check(world.hp==10&&hostWrites==3,"M012 alternating debits");world.hp=0;++hostWrites;}
        Check(!world.hp&&hostWrites==(late?2u:4u),"independent final host debit");
        const auto json=host->MeleeJson();
        Check(json.find("\"received\":1001")!=std::string::npos&&json.find("\"issuedAt\":1002")!=std::string::npos&&
              json.find("\"readAt\":1050")!=std::string::npos&&json.find("\"total\":3")!=std::string::npos&&
              (!late||json.find("host target already killed before issue")!=std::string::npos),"join receipt to readback and final reason");
    }
    for(bool shown:{false,true}){
        // M006. Both local HP readings reached zero. The host still has one life to close.
        const fp::Key key{{17970026407988693038ULL,16809795839783906938ULL,4,1},
            {8410816843716098218ULL,45,6403060337359068898ULL,6403060337359068898ULL},1,41};
        auto ledger=std::make_unique<fp::Ledger>();
        const sc::Room room{key.scope.hostBoot,key.scope.guestBoot,4,1};
        const sc::Life life{key.target.spawner,key.target.hostId,45};
        sc::Ledger score;score.Begin(room,sc::Seat::Host,1,1);
        unsigned presented{},closed{};
        const auto settle=[&](bool held){
            return ej::SettlePeerDeath({},[&]{return ej::DeathReading{held?ej::MeleeAtDeath::LocalPair:ej::MeleeAtDeath::Free};},
                [](const auto&){return false;},[&]{
                    return ledger->ClaimUnshown(0,key,[&]{++presented;return true;});
                },[](bool){return true;});
        };
        Check(settle(true).held&&!presented,"protected role stays live");
        if(shown){ledger->Presented(0,key,101,fp::ShownBy::SignedRole);++presented;}
        for(int i=0;i<2;++i){
            if(settle(false).issued)++closed;
            score.Enemy(room,life,sc::Seat::Guest,true);
        }
        Check(presented==1&&closed==unsigned(!shown)&&score.View().board.kills==std::array<unsigned,2>{0,1},
              "one visible death, no duplicate stock issue or award");
        auto newer=key;++newer.generation;
        Check(ledger->ClaimUnshown(0,newer,[]{return true;}),"replacement has an independent death");
    }
    std::puts("PASS r796 M012 M227 reversed duplicates, lost readback and M006 simultaneous zero, one presentation and award");
}
}
