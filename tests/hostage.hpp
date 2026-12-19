#pragma once
#include "../src/hostage_native.hpp"
namespace hostage_tests {
using namespace paired_melee_hit_tests;
namespace hs=standalone::hostage;
namespace cap=gc::captive;
namespace en=standalone::enemies;
namespace m=standalone::r97_melee;
using Wire=std::vector<std::uint8_t>;
inline auto Sign(hs::Bytes bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);}
inline bool Verify(hs::Bytes bytes,hs::Bytes tag){
    const auto digest=Sign(bytes);return std::equal(tag.begin(),tag.end(),digest.begin());
}
inline Wire Send(hs::Channel& from,nr_enemy::Link link,Id scope,Id at){
    Wire out;link.at=at;
    from.Send(link,scope,at,Sign,[&](auto b){out.assign(b.begin(),b.end());});
    return out;
}
inline void Connect(hs::Channel& a,hs::Channel& b,nr_enemy::Link l,Id scope,Id at){
    auto r=l;r.host=!l.host;
    a.Connect(scope,at);b.Connect(scope,at);
    Require(b.Receive(Send(a,l,scope,at),r,scope,at,Verify),"offer");
    Require(a.Receive(Send(b,r,scope,at+1),l,scope,at+1,Verify),"first echo");
    Require(b.Receive(Send(a,l,scope,at+50),r,scope,at+50,Verify),"return echo");
}
inline void WireCases(bool host){
    hs::Channel a,b;
    nr_enemy::Link l{11,22,1,1,1000,true,host,true},r=l;r.host=!host;
    const hs::Life life{77,0,7271,83};
    Require(Send(a,l,9,1000).empty(),"no capability");
    Connect(a,b,l,9,1000);
    a.Sample(9,1060,life,7,1);
    auto first=Send(a,l,9,1060);
    const auto deliver=[&](const Wire& wire,Id at){r.at=at;return b.Receive(wire,r,9,at,Verify);};
    auto bad=first;bad.back()^=1;
    Require(!deliver(bad,1060)&&!b.Pending(9,1060).number,"modified proof");
    Require(deliver(first,1061)&&!deliver(first,1062),"duplicate cannot renew");
    auto proof=b.Pending(9,1061);
    Require(proof.number==1&&proof.life==life&&proof.generation==7,"both life IDs and hold number");
    b.Sample(9,1061,life,8,2,true,1);
    Require(b.Held(9,life,8,2,false,1061)&&!b.Held(9,life,8,2,true,1061),"other seat only");
    Require(!b.Held(9,life,8,2,false,1352),"lost renewal");
    Require(!a.Held(9,life,7,1,true,1059)&&a.Held(9,life,7,1,true,1060),"swing followed by hold");
    Require(!a.Held(9,life,8,1,true,1061)&&!a.Held(9,life,7,2,true,1061),"different binding");
    a.Sample(9,1110,life,7,1);const auto renewal=Send(a,l,9,1110);
    a.Sample(9,1120,{},0,0);auto end=Send(a,l,9,1120);
    Require(deliver(end,1121)&&!deliver(renewal,1122)&&!b.Held(9,life,8,2,false,1122),"reversed END and renewal");
    Require(a.Held(9,life,7,1,true,1119)&&!a.Held(9,life,7,1,true,1120),"late contact and release during swing");
    a.Sample(9,1140,life,7,1);auto replacement=Send(a,l,9,1140);
    Require(deliver(replacement,1141)&&b.Pending(9,1141).number==2&&!deliver(end,1142),"late END");
    b.Connect(10,1200);r.at=1200;
    Require(b.Receive(replacement,r,10,1201,Verify)&&!b.Pending(10,1201).number,"reconnect rejects previous echo");
    r.run=2;Require(!b.Receive(replacement,r,10,1201,Verify),"wrong run");
    std::puts("PASS r658 signed hold, loss, duplicates, reversed renewal, replacement, time order and reconnect");
}
inline void Relay(World& game,h::Scope room,h::Target target,Id now){
    h::Channel tx,rx;
    for(auto stream:{&tx,&rx}){stream->Pair(r41_wound_tests::PairKey());stream->Link(room,stream==&rx,now);}
    Require(tx.Queue(room,target,25,now,0,true)&&tx.QueueHealthOnly(room,target,50000,now,now),"queue outside impacts");
    unsigned calls{},packets{};
    const auto drain=[&](Id tick){
        tx.Flush(tick,[&](auto bytes){++packets;rx.Receive(bytes,tick);rx.Receive(bytes,tick);});
        rx.Drain(tick,[&](const h::Event& e,h::Progress& progress){
            ++calls;return gc::ResolveGuestMelee(e,progress,game);
        });
        rx.Flush(tick,[&](auto bytes){if(tick>now){tx.Receive(bytes,tick);tx.Receive(bytes,tick);}});
    };
    drain(now);drain(now+100);drain(now+200);
    std::cout<<"outside calls "<<calls<<" requests "<<packets<<" acks "<<tx.acknowledged.load()<<" guest refusals "<<tx.refused.load()<<" host refusals "<<rx.refused.load()<<std::endl;
    Require(calls==2&&tx.acknowledged==2&&tx.refused==2&&rx.refused==2&&packets==4&&rx.retried==0&&Health(game.pool)==73,
        "each refusal settles once after lost acknowledgement");
    std::puts("PASS r658 two outside receipts, first acknowledgements lost, exactly two settlements at 73 HP");
}
inline void Physical(bool host){
    impact_release_tests::Contact c(host,0);c.s.NpcAction({});
    gc::activeHost=host;gc::activeGuest=!host;en::worldActive=true;native_join::practiceProfile=false;
    const Id body=c.pair.defenderBody,id=c.pair.defender.id,spawn=c.row.key.spawner;
    auto& book=en::book;
    book.Configure(host?ej::Role::Host:ej::Role::Join,true,ej::EnemyFollow::Off);book.HostAuthority(true);
    book.Link(host?821:822,true);book.EnterStandaloneEncounter();book.Spawned(spawn,88,id,1000);
    Roster poller;poller.now=GetTickCount64()-(host?1600:800);
    book.AfterStandaloneFrame(poller,ej::VmCallSite,1);
    ej::EnemyPage page{};Require(book.Build(poller.now,true,101,202,page),"local roster");
    std::swap(page.sender,page.receiver);page.role=host?ej::Role::Join:ej::Role::Host;
    book.Receive(page,poller.now);poller.now+=300;book.AfterStandaloneFrame(poller,ej::VmCallSite,1);
    const auto view=book.SelectionView(id);const auto life=cap::Key(view,host);
    Require(view.alive&&view.paired&&!view.friendly,"paired enemy");
    const auto now=GetTickCount64();
    nr_enemy::Link l{101,202,view.key.run,view.key.encounter,now,true,host,true},other=l;other.host=!host;
    en::channel.LinkState(l);
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,!host,101,202,1,l.run,l.encounter};
    offer.capabilities=nr_enemy::CapAuthority;Require(en::channel.Receive(offer,now),"peer link");
    m::Messages tx(m::Stream::PlayerDodges);auto& rx=m::playerDodges;
    auto forward=[&](auto bytes){return rx.Receive(bytes,l,c.scope,now,Verify);};
    tx.Send<m::PlayerCatalogue::IncludeEscapeRoots>(other,c.scope,now,Sign,forward,true);
    Require(rx.SupportsHostage(c.scope)&&!rx.SupportsHostage(c.scope+1),"capability in this encounter only");
    auto& ch=hs::channel;hs::Channel peer;Connect(ch,peer,l,c.scope,now-120);
    const auto table=mem::game+0x2b9c020,controller=mem::game+0x2d1d550;
    for(const auto address:{table,table+0x1760,controller})
        Require(VirtualAlloc(reinterpret_cast<void*>(address&~Id{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"human pages");
    Put(table+0x1760,mem::game+0x4d22a0);Put(table+0xe98,mem::game+0x4d1cc0);Put(table+0x110,mem::game+0x304790);
    Put(table+standalone::melee_getter::Slot,mem::game+standalone::melee_getter::NpcGetter);
    Put(controller+0x68,mem::game+0xeaa720);Put(controller+0xa0,mem::game+0xea9e80);
    alignas(16) std::array<std::byte,0x58> storage{};
    alignas(16) std::array<std::byte,0x150> control{};
    alignas(16) std::array<std::byte,0x280> link{};
    const Id pool=Address(storage);
    std::array<Id,2> entry{0,Address(link)};
    Put(c.s.physical+0x3110,Address(control));Put(Address(control),controller);
    Put(Address(control)+0x130,mem::Handle{Address(entry),37});Put(Address(link)+0x94,37u);
    Put(Address(link)+0x250,c.pair.defender.handle);
    Put(body+0x610,pool);Put(pool,mem::game+gc::HealthVtable);Put(pool+0x4c,100);StartHealth(pool,73);
    standalone::shield_trace::verified=true;standalone::shield_trace::enabled=false;
    const auto tick=[&](Id at){cap::Tick(&c,at);};
    tick(now-50);Require(!cap::localBody,"infected link is not verified");
    Put(body,table);
    c.s.Performer(1);c.Play(0,1);tick(now-40);
    Require(!cap::localBody,"prior partner pair settles before the hold");c.s.NpcAction({});
    tick(now-30);Require(cap::localBody==body&&cap::Block(body,true,now),"verified physical hold without recorder");
    Require(!cap::Block(body,false,now)&&!cap::Block(body,true,now-31),"holder and earlier contact");
    gc::WeaponAttack attack{};const auto event=Address(attack.data);
    attack.Put(0,mem::game+gc::HitEvent2);attack.Put(8,mem::Seat(1));attack.Put(0x18,1u);
    attack.Put(0x20,h::SwitchbladeWeapon);attack.Put(0x40,25.f);
    Require(gc::DispatchFrom(reinterpret_cast<void*>(event),reinterpret_cast<void*>(body),0)==0,"no stock dispatch");
    gc::WeaponResponse(nullptr,reinterpret_cast<void*>(body),reinterpret_cast<void*>(event),nullptr,0,0);
    Require(SelectPair(c.pair.defender.handle,finisher_selection_tests::kick,true,1),"no partner finish");
    World game{body,pool,c.pair.defender};
    if(host){
        Relay(game,gc::Scope(l),{spawn,0,id,id},now);
        h::Progress progress{};progress.service.received=now;
        h::Event weapon{gc::Scope(l),7,{spawn,0,id,id},25,h::Cause::WeaponMelee};
        weapon.melee={8669615611584350765ULL,{389.580841f,3.062652f,218.827469f,.070154f},
            {-.962468f,-.021737f,-.270522f,-.434313f}};
        Require(h::Valid(weapon)&&gc::ResolveGuestMelee(weapon,progress,game)==h::Result::Refused&&
            !game.ordinary&&!progress.issued&&Health(pool)==73,"7271 original 25 HP weapon report");
        std::puts("PASS r658 archived serial 7 weapon response refused before stock at 73 HP");
    }
    StartHealth(pool,0);tick(now+1);Require(!cap::localBody&&!cap::Block(body,true,now+1),"bullet death retires a still-linked body");
    StartHealth(pool,73);tick(now+2);Put(Address(link)+0x94,38u);tick(now+3);
    Require(!cap::Block(body,true,now+3),"unknown link ends the hold");
    peer.Sample(c.scope,now-20,life,9,2);
    Require(ch.Receive(Send(peer,other,c.scope,now-10),l,c.scope,now,Verify),"peer hold received");
    const auto proof=ch.Pending(c.scope,now);
    ch.Sample(c.scope,now,life,c.pair.defender.handle.generation,view.key.book,true,proof.number);cap::peerBody=body;
    attack.Put(8,mem::Seat(0));
    Require(SelectPair(c.pair.defender.handle,finisher_selection_tests::kick)&&cap::Event(event,body,true),"local attack veto");
    const bool practice=native_join::practiceProfile.exchange(true);
    Require(!cap::Event(event,body,true),"practice ignores the hold");
    native_join::practiceProfile=practice;
    en::worldActive=false;Require(!cap::Event(event,body,true),"solo ignores the hold");en::worldActive=true;
    gc::PhysicalBlow frame{};frame.incomingTarget=body;frame.incomingEvent=event;
    auto* prior=gc::physicalBlow.Set(&frame);auto* hp=reinterpret_cast<void*>(pool);
    Require(!gc::PredictHookImplementation(hp,25,0,0,0),"no lethal prediction");
    gc::HealthHookImplementation(hp,25,0,0,0,0,nullptr);gc::SetHookImplementation(hp,0);
    const std::array<Id,2> reaction{0,body};
    Require(Health(pool)==73&&gate::Reaction(Address(reaction),event),"no reaction, debit or direct zero");
    attack.Put(0x18,0u);Require(!cap::Event(event,body,true),"firearm untouched");
    attack.Put(0x18,1u);attack.Put(0x20,standalone::player_shots::TrapMineItem);
    Require(!cap::Event(event,body,true),"explosion untouched");
    attack.Put(0x20,standalone::player_shots::MolotovItem);
    Require(!cap::Event(event,body,true),"fire item untouched");
    gc::physicalBlow.Set(prior);cap::peerBody=0;ch.Connect(0,now);book.Link(0,false);
    std::puts("PASS r658 both roles, physical human, infected unknown, earlier pair, selection, prediction, reaction, death and setter");
}
inline void Run(){WireCases(true);WireCases(false);Physical(true);Physical(false);}
}
