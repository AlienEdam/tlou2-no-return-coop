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
    const hs::Life life{77,0,7271,83};
    hs::Channel a,b;
    nr_enemy::Link l{11,22,1,1,1000,true,host,true},r=l;r.host=!host;
    Require(Send(a,l,9,1000).empty(),"no capability");
    Connect(a,b,l,9,1000);
    const auto receive=[&](const Wire& w,Id at){r.at=at;return b.Receive(w,r,9,at,Verify);};
    a.Sample(9,1060,life,7,1);
    auto first=Send(a,l,9,1060),bad=first;bad.back()^=1;
    Require(!receive(bad,1060)&&!b.Pending(9,1060).number,"modified proof");
    Require(receive(first,1061)&&!receive(first,1062),"duplicate cannot renew");
    auto q=b.Pending(9,1061);
    Require(q.number==1&&q.life==life&&q.generation==7,"both IDs and hold number");
    b.Bind(9,q,99,8,2,false,true);
    Require(b.Held(9,99,life,8,2,1061)&&!b.Held(9,99,life,7,2,1061)&&
            !b.Held(9,99,life,8,1,1061)&&!b.Held(10,99,life,8,2,1061),"exact life, book and scope");
    Require(b.Target(1185)==99&&!b.Target(1186),"lost renewals expire at 125 ms");
    a.Sample(9,1190,life,7,1);
    const auto renewal=Send(a,l,9,1190);
    Require(receive(renewal,1190),"new number after sampling gap");
    q=b.Pending(9,1190);Require(q.number==2,"new hold after expiry");
    b.Bind(9,q,99,8,2,true,false);
    b.Bind(9,q,99,8,2,false,false);
    Require(b.Target(1191)==99,"unknown is not release");
    b.Bind(9,q,99,8,2,false,true);
    a.Sample(9,1192,life,7,1);
    Require(receive(Send(a,l,9,1192),1193)&&!b.Target(1193)&&!b.Pending(9,1193).number,"visible exit retires that number");
    a.Sample(9,1194);
    auto end=Send(a,l,9,1194);
    Require(receive(end,1195)&&!receive(renewal,1196),"reversed end and renewal");
    a.Sample(9,1197,life,7,1);const auto replacement=Send(a,l,9,1197);
    Require(receive(replacement,1197)&&!receive(end,1198),"late end");
    q=b.Pending(9,1198);b.Bind(9,q,99,8,2);b.Bind(9,q,99,9,2);
    Require(!b.Target(1198)&&!b.Pending(9,1198).number,"no binding to a replacement generation");
    a.Sample(9,1198,life,8,1,true);
    Require(receive(Send(a,l,9,1198),1199)&&!b.Pending(9,1199).number,"no bridge across a different generation");
    b.Connect(10,1200);r.at=1200;
    Require(b.Receive(replacement,r,10,1201,Verify)&&!b.Pending(10,1201).number,"reconnect rejects previous echo");
    r.run=2;Require(!b.Receive(replacement,r,10,1201,Verify),"wrong run");
    std::puts("PASS r658 signed hold, exact life, loss, duplicate, exit, replacement, lease and reconnect");
}
inline void Release(bool host,bool loseEnd){
    hs::Channel a,b;
    nr_enemy::Link l{11,22,1,1,850,true,host,true},r=l;r.host=!host;
    const hs::Life life{77,0,7271,83};
    Connect(a,b,l,9,850);
    a.Sample(9,940,life,7,1);
    const auto start=Send(a,l,9,940);
    r.at=940;Require(b.Receive(start,r,9,940,Verify),"B2 hold");
    b.Bind(9,b.Pending(9,940),99,8,2,false,true);
    Require(!Send(a,l,9,941).empty(),"start repeated next distinct tick");
    a.Sample(9,999,life,7,1);
    const auto renewed=Send(a,l,9,1000);
    a.Sample(9,1000);
    const auto end=Send(a,l,9,1000),again=Send(a,l,9,1001);
    Require(!end.empty()&&!again.empty(),"send end on the same tick, repeat next tick");
    int hp=73;
    const auto swing=[&](Id at){if(!b.Held(9,99,life,8,2,at))hp-=25;};
    swing(999);swing(1030);Require(hp==73,"both sides of physical release before END");
    r.at=1080;Require(b.Receive(renewed,r,9,1080,Verify),"in-flight renewal");
    const Id arrived=loseEnd?1081:1080;
    Require(b.Receive(loseEnd?again:end,r,9,arrived,Verify)&&!b.Receive(renewed,r,9,1082,Verify),"END wins over same-tick renewal");
    swing(arrived);Require(hp==48,"first swing at arrival counts without waiting for script");
    std::puts("PASS r658 B2 held at 999 and 1030, live on END including loss and same-tick reorder");
}
struct HostWorld:World {
    h::MeleeApplication meleeApplication{};
    bool Issue(const h::Event& hit,const h::Observation&,unsigned){
        Require(hit.cause==h::Cause::WeaponMelee,"ordinary weapon dispatch");
        ++ordinary;Debit(reinterpret_cast<void*>(pool),hit.amount,0,0,1,0);
        meleeApplication={true,true,true,true,true};
        return true;
    }
    h::Observation Inspect(const h::Event& hit,h::Progress& p){
        auto seen=World::Inspect(hit,p);
        if(ordinary&&!Health(pool))seen.state=h::Health::Killed;
        return seen;
    }
};
inline void Relay(World base,h::Scope room,h::Target target,Id start){
    const h::MeleeImpact impact{8669615611584350765ULL,{389.580841f,3.062652f,218.827469f,.070154f},
        {-.962468f,-.021737f,-.270522f,-.434313f}};
    for(const int hp:{73,20}){
        HostWorld game{base};gc::hostResolver={};
        alignas(16) std::array<std::byte,0x58> other{};
        const auto guest=Address(other);StartHealth(guest,float(hp));StartHealth(game.pool,float(hp));
        auto tx=std::make_unique<h::Channel>(),rx=std::make_unique<h::Channel>();
        for(auto* c:{tx.get(),rx.get()}){c->Pair(r41_wound_tests::PairKey());c->Link(room,c==rx.get(),start);}
        Require(tx->QueueWeaponMelee(room,target,25,start+20,impact)!=0,"B1 accepted guest contact");
        Debit(reinterpret_cast<void*>(guest),25,0,0,1,0);
        unsigned requests{},calls{};
        for(Id retry:{0,100,200}){
            tx->Flush(start+25+retry,[&](auto bytes){
                ++requests;rx->Receive(bytes,start+60+retry);rx->Receive(bytes,start+60+retry);
            });
            rx->Drain(start+60+retry,[&](const h::Event& e,h::Progress& p){
                ++calls;
                Require(p.service.received==start+60&&p.service.senderAge==5,"first receipt and sender age");
                return gc::ResolveGuestMelee(e,p,game);
            });
            rx->Flush(start+60+retry,[&](auto bytes){if(retry)tx->Receive(bytes,start+60+retry);});
        }
        Require(calls==1&&requests==2&&game.ordinary==1&&tx->acknowledged==1&&!tx->refused&&
            Health(guest)==(hp==73?48:0)&&Health(guest)==Health(game.pool),"B1 agrees once despite lost first receipt");
        if(hp==73){
            for(auto pool:{guest,game.pool})Debit(reinterpret_cast<void*>(pool),10,0,0,1,0);
            Require(Health(guest)==38&&Health(game.pool)==38,"later damage stays");
        }
    }
    StartHealth(base.pool,73);
    std::puts("PASS r658 B1 guest and host 73 to 48 and 20 to 0, one stock hit after lost reply");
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
    auto& ch=hs::channel;hs::Channel peer;Connect(ch,peer,l,c.scope,now-150);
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
    const auto tick=[&](Id at){
        cap::Tick(&c,at,[](void* raw,const nr_enemy::Key& k){
            const auto& f=*static_cast<impact_release_tests::Contact*>(raw);
            nr_enemy::Binding b{};b.actor=f.pair.defenderBody;b.id=k.id;b.generation=f.pair.defender.handle.generation;return b;
        });
    };
    const auto outgoing=[&](Id at){
        auto packet=Send(ch,l,c.scope,at);
        Require(!packet.empty(),"expected immediate physical transition or repeat");
        hs::Packet p{};std::memcpy(&p,packet.data(),sizeof p);return p.proof;
    };
    tick(now-60);Require(!outgoing(now-60).number,"unverified infected link");
    Put(body,table);
    tick(now-50);const auto first=outgoing(now-50);
    Require(first.number&&!first.end&&!cap::Block(body),"holder's own finish remains available");
    Require(!SelectPair(c.pair.defender.handle,nr_runner::Sid("meatshield-ellie-neck-slit-finisher")),"holder finish");
    if(host)Relay({body,pool,c.pair.defender},gc::Scope(l),{spawn,0,id,id},now-50);
    Put(Address(link)+0x94,38u);tick(now-49);
    const auto bridged=outgoing(now-49);
    Require(bridged.number==first.number&&bridged.sample==first.sample&&!bridged.end,"one failure does not refresh or retire");
    Put(Address(link)+0x94,37u);tick(now-35);
    const auto back=outgoing(now-19);
    Require(back.number==first.number&&!back.end,"same hold after a failed reading");
    Put(Address(link)+0x250,mem::Handle{});tick(now-18);
    Require(outgoing(now-18).end==now-18,"confirmed empty ends immediately");
    Put(Address(link)+0x250,c.pair.defender.handle);tick(now-17);
    Require(outgoing(now-17).number==first.number+1,"new number after empty");
    Put(Address(link)+0x94,38u);StartHealth(pool,0);tick(now-16);
    Require(outgoing(now-16).end==now-16,"bullet death beats a failed reading");
    StartHealth(pool,73);Put(Address(link)+0x94,37u);tick(now-15);outgoing(now-15);
    Put(Address(link)+0x94,38u);tick(now-14);tick(now-13);
    Require(outgoing(now-13).end==now-13,"second consecutive failure ends");
    gc::WeaponAttack attack{};const auto event=Address(attack.data);
    attack.Put(0,mem::game+gc::HitEvent2);attack.Put(8,mem::Seat(0));attack.Put(0x18,1u);
    attack.Put(0x20,h::SwitchbladeWeapon);attack.Put(0x40,25.f);
    c.s.Performer(0);c.Play(0,0);
    Require(gc::paired_hit::Registered(body,host)==(host?Owner::Host:Owner::Guest),"physical pair established");
    peer.Sample(c.scope,now-10,life,9,2);
    Require(ch.Receive(Send(peer,other,c.scope,now-10),l,c.scope,now,Verify),"peer hold received");
    tick(now);
    Require(!cap::Event(event,body,true)&&!cap::Block(body,id),"prior local pair continues");
    c.s.NpcAction({});tick(now+1);
    Require(cap::Block(body,id)&&!cap::Block(body,id+1)&&!cap::Block(body+8,id),"both target queries use exact body and ID");
    Require(SelectPair(c.pair.defender.handle,finisher_selection_tests::kick)&&cap::Event(event,body,true),"local melee veto");
    attack.Put(8,mem::Seat(1));
    Require(!cap::Event(event,body,true)&&!cap::Source(body,mem::Seat(1)),"peer finish and signed copy unaffected");
    attack.Put(8,mem::Seat(0));
    const bool practice=native_join::practiceProfile.exchange(true);
    Require(!cap::Event(event,body,true),"practice ignores the hold");
    native_join::practiceProfile=practice;
    en::worldActive=false;Require(!cap::Event(event,body,true),"solo ignores the hold");en::worldActive=true;
    SetLastError(77);
    Require(gc::DispatchFrom(reinterpret_cast<void*>(event),reinterpret_cast<void*>(body),0)==0&&GetLastError()==77,"no stock dispatch");
    gc::WeaponResponse(nullptr,reinterpret_cast<void*>(body),reinterpret_cast<void*>(event),nullptr,0,0);
    Require(GetLastError()==77,"no direct weapon response");
    gc::PhysicalBlow frame{};frame.incomingTarget=body;frame.incomingEvent=event;
    auto* prior=gc::physicalBlow.Set(&frame);auto* hp=reinterpret_cast<void*>(pool);
    Require(!gc::PredictHookImplementation(hp,25,0,0,0),"no lethal prediction");
    gc::HealthHookImplementation(hp,25,0,0,0,0,nullptr);gc::SetHookImplementation(hp,0);
    const std::array<Id,2> reaction{0,body};
    Require(Health(pool)==73&&gate::Reaction(Address(reaction),event),"no reaction, debit or direct zero");
    attack.Put(8,mem::Seat(1));Require(!cap::Debit(pool),"never undo remote damage");
    attack.Put(8,mem::Seat(0));
    for(unsigned type:{0u,4u}){
        attack.Put(0x18,type);Require(!cap::Event(event,body,true)&&!cap::Debit(pool),"bullet or flame");
    }
    attack.Put(0x18,1u);
    for(auto item:{standalone::player_shots::TrapMineItem,standalone::player_shots::ArrowExplosion,standalone::player_shots::MolotovItem}){
        attack.Put(0x20,item);Require(!cap::Event(event,body,true)&&!cap::Debit(pool),"explosive or thrown fire");
    }
    gc::physicalBlow.Set(prior);attack.Put(0x20,h::SwitchbladeWeapon);
    peer.Sample(c.scope,now+2);
    Require(cap::Event(event,body,true)&&ch.Receive(Send(peer,other,c.scope,now+2),l,c.scope,now+82,Verify)&&
        !cap::Event(event,body,true)&&!cap::Block(body,id),"B2 contact immediately before and after delayed END");
    ch.Connect(0,now+83);book.Link(0,false);
    std::puts("PASS r658 physical human, grace, empty, death, prior pair, holder finish, two target gates, contact, push, other damage, solo");
}
inline void Run(){
    for(bool host:{true,false}){
        WireCases(host);Release(host,false);Release(host,true);Physical(host);
    }
}
}
