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
inline Wire Send(auto& from,nr_enemy::Link link,Id scope,Id at){
    Wire out;link.at=at;
    from.Send(link,scope,at,Sign,[&](auto b){out.assign(b.begin(),b.end());return true;});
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
inline constexpr h::MeleeImpact blade{h::SwitchbladeWeapon,{1,1,1,0},{0,0,1,0}};
inline void Swing(const nr_enemy::View& view,const nr_enemy::Link& l,Id body,Id event,Id pool,Id now){
    const auto room=gc::Scope(l);const auto seat=mem::Seat(0);
    const auto owner=gc::Identify(mem::Resolve(seat));
    alignas(16) std::array<std::byte,0x620> freeBody{};
    alignas(16) std::array<std::byte,0x58> freeHp{};
    const Id otherBody=Address(freeBody),otherPool=Address(freeHp);
    std::array<Id,2> slot{0,otherBody};
    auto second=view;second.slot=1;second.key.id+=10;second.peerId+=10;++second.key.spawner;
    Put(otherBody+0x80,Address(slot));Put(otherBody+0x94,37u);Put(otherBody+0xc0,second.key.id);
    Put(otherBody+0x610,otherPool);Put(otherPool,mem::game+gc::HealthVtable);StartHealth(otherPool,73);
    auto& owners=gc::copies;owners.Select({});owners.Select(room);
    const auto bind=[&](const nr_enemy::View& row,Id address){
        const auto who=gc::Identify(address);owners.Remember(room,row,who);return owners.FindCopy(room,who);
    };
    const auto a=bind(view,body),b=bind(second,otherBody);
    Require(a.hostId&&b.hostId&&cap::Protected(a)&&!cap::Protected(b),"two live targets, only A protected");
    Require(!cap::Event(event,otherBody,true)&&!cap::Source(otherBody,seat),"B remains open beside held A");
    if(l.host){owners.Select({});return;}
    for(const Id delay:{320,480}){
        auto tx=std::make_unique<h::Channel>(),rx=std::make_unique<h::Channel>();
        const Id contact=now-2000+(delay==480?1000:0),start=contact-160,at=contact+delay;
        const Id move=nr_runner::BladeOpeners[0];
        nr_runner::claims.NewSwing(owner.id,owner.handle.generation,start);
        for(auto* stream:{tx.get(),rx.get()}){stream->Pair(r41_wound_tests::PairKey());stream->Link(room,stream==rx.get(),contact);}
        Id storage{};
        Require(!gc::ReportGuestWeapon(owners,*tx,room,seat,body,event,12,blade,contact,storage)&&
            !owners.QueueWeaponMelee(room,a,owner,12,blade,contact,*tx),"no A weapon or late report");
        Require(!owners.QueueContact(room,a,12,contact,*tx,move,owner,true,start)&&
            !owners.QueueContact(room,a,12,contact,*tx,0,owner,true),"no A hand crossing or stock debit");
        Require(gc::MeasuredResponse(owners,*tx,room,seat,mem::game,body,event,h::Cause::MeasuredMelee,contact,
            nullptr,nullptr,0,0,77)&&!owners.QueueMeasured(room,a,owner,h::Cause::MeasuredMelee,{73,61},contact,*tx)&&
            !tx->queued,"no A measured fallback");
        Require(gc::ReportGuestWeapon(owners,*tx,room,seat,otherBody,event,12,blade,at,storage)&&storage==otherPool,
            "B weapon after A");
        Require(!owners.QueueContact(room,b,12,at,*tx,move,owner,true,start)&&tx->queued==1,"B once");
        unsigned reports{};
        tx->Flush(at,[&](auto bytes){rx->Receive(bytes,at);rx->Receive(bytes,at);});
        rx->Drain(at,[&](const h::Event& hit,h::Progress&){
            Require(hit.target==b.Target()&&hit.amount==12&&hit.cause==h::Cause::WeaponMelee,"only B on wire");
            ++reports;return h::Result::Applied;
        });
        Require(reports==1&&Health(pool)==73,"B received exactly once, A untouched");
    }
    std::puts("PASS r658 B3 held A at 160 ms, free B once at swing +480 and crossing +480, no measured A");
}
struct Gap {
    Wire renewal;nr_enemy::Link link;Id version,at,pool;
    static void __fastcall Resume(void* victim,void*,void* scratch,Id,Id){
        auto& gap=*static_cast<Gap*>(scratch);auto* hp=reinterpret_cast<void*>(gap.pool);
        gap.link.at=gap.at;
        Require(hs::channel.Receive(gap.renewal,gap.link,gap.version,gap.at,Verify)&&
            cap::Block(reinterpret_cast<Id>(victim)),"same body protected again inside response");
        Require(gc::PredictHookImplementation(hp,25,0,0,0)==7,"queued prediction reaches stock");
        gc::HealthHookImplementation(hp,25,0,0,1,0,nullptr);
    }
};
inline void Renewal(nr_enemy::Link l,Id version,const nr_enemy::View& view,Id body,Id event,Id pool){
    const Id base=GetTickCount64()-304;
    auto& ch=hs::channel;ch.Connect(0,base-101);hs::Channel peer;
    Connect(ch,peer,l,version,base-100);
    auto other=l;other.host=true;
    auto send=[&](Id offset){return Send(ch,l,version,base+offset);};
    auto receive=[&](const Wire& w,Id offset){other.at=base+offset;return peer.Receive(w,other,version,other.at,Verify);};
    Require(receive(send(0),90),"first echo input");
    const auto late=send(32);const auto life=cap::Key(view,false);
    peer.Sample(version,base+136,life,9,2);
    const auto first=Send(peer,other,version,base+136);
    Require(receive(late,140),"second echo input");
    peer.Sample(version,base+168,life,9,2);Require(!Send(peer,other,version,base+168).empty(),"lost renewal");
    peer.Sample(version,base+200,life,9,2);
    Gap gap{Send(peer,other,version,base+200),l,version,base+308,pool};
    l.at=base+226;Require(ch.Receive(first,l,version,l.at,Verify),"first echo arrives");
    ch.Bind(version,ch.Pending(version,l.at),body,gc::Identify(body).handle.generation,view.key.book);
    Require(ch.Target(base+299)==body&&!ch.Target(base+300)&&!cap::Block(body),"gap from 300 to 308");
    auto tx=std::make_unique<h::Channel>();tx->Pair(r41_wound_tests::PairKey());tx->Link(gc::Scope(l),false,base+304);
    gc::PhysicalBlow pending{};pending.incomingTarget=body;pending.incomingEvent=event;
    auto* prior=gc::physicalBlow.Set(&pending);
    const auto predict=gc::originalPredict;const auto damage=gc::originalHealth;
    gc::originalPredict=[](void*,float,std::uint8_t,std::uint8_t,std::uint8_t){return std::uint8_t{7};};
    gc::originalHealth=Debit;
    Require(gc::GuestWeaponResponse(gc::copies,*tx,gc::Scope(l),mem::Seat(0),body,event,25,blade,base+304,
        Gap::Resume,&gap,0,0,77)&&tx->queued==1&&Health(pool)==48,"one admitted write through renewal");
    gc::PhysicalBlow fresh{};fresh.incomingEvent=event;fresh.incomingTarget=body;gc::physicalBlow.Set(&fresh);
    Require(!gc::PredictHookImplementation(reinterpret_cast<void*>(pool),25,0,0,0)&&cap::Debit(pool),"no new hit exemption");
    gc::physicalBlow.Set(prior);gc::originalPredict=predict;gc::originalHealth=damage;gc::copies.Select({});
    std::puts("PASS r658 S1 8 ms gap, queued at 304, renewal at 308, stock prediction and 73 to 48 once");
}
inline void Physical(bool host,void (*checkRelease)(bool,unsigned,Id)=nullptr){
    impact_release_tests::Contact c(host,0);c.s.NpcAction({});
    gc::activeHost=host;gc::activeGuest=!host;en::worldActive=true;native_join::practiceProfile=false;
    const Id body=c.pair.defenderBody,id=c.pair.defender.id,spawn=c.row.key.spawner;
    auto& book=en::book;
    book.Configure(host?ej::Role::Host:ej::Role::Join,true,ej::EnemyFollow::Off);book.HostAuthority(true);
    book.Link(host?821:822,true);book.EnterStandaloneEncounter();book.Spawned(spawn,88,id,1000);
    book.Spawned(spawn+1,89,id+1,1000);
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
    Require(rx.SupportsCarry(c.scope)&&!rx.SupportsCarry(c.scope+1),"both seats negotiated carry");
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
    if(checkRelease){
        Put(body,mem::game+standalone::r20_off_guard::InfectedTable);
        checkRelease(host,1,pool);
        Put(body,table);
        checkRelease(host,2,pool);
        book.Link(0,false);
        return;
    }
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
    NavigationActor second(3,773);
    const auto extra=book.SelectionView(id+1);
    Put(second.Address(),mem::game+standalone::r20_off_guard::InfectedTable);
    Put(second.Address()+0xc0,id+1);Put(second.Address()+0x610,pool);
    standalone::carry::other.store({cap::Key(extra,host),c.scope,extra.key.book,second.handle.slot,773,now+125,217});
    Require(cap::BlockId(id)&&cap::BlockId(id+1)&&cap::Source(body,mem::Seat(0))&&cap::Source(second.Address(),mem::Seat(0)),
        "human and infected proofs coexist on both target paths");
    standalone::carry::other.store({});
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
    attack.Put(0x40,12.f);Swing(view,l,body,event,pool,now);attack.Put(0x40,25.f);
    peer.Sample(c.scope,now+2);
    Require(cap::Event(event,body,true)&&ch.Receive(Send(peer,other,c.scope,now+2),l,c.scope,now+82,Verify)&&
        !cap::Event(event,body,true)&&!cap::Block(body,id),"B2 contact immediately before and after delayed END");
    if(!host)Renewal(l,c.scope,view,body,event,pool);
    ch.Connect(0,now+83);
    // Keep the original human scenario intact. Exercise the same hooks on a
    // living infected generation with its own accepted, time-limited proof.
    namespace carry=standalone::carry;
    Put(body,mem::game+standalone::r20_off_guard::InfectedTable);
    const auto npc=gc::Identify(body);
    const auto at=GetTickCount64();
    StartHealth(pool,73);
    const carry::Guard hold{life,c.scope,view.key.book,npc.handle.slot,npc.handle.generation,at+125,99};
    // Same role checks as selection, with a signed announcement from the victim's seat.
    alignas(16) std::array<Id,16> definition{};
    alignas(16) std::array<Id,5> firstTrack{},secondTrack{};
    definition[12]=1ULL<<51;definition[13]=Address(firstTrack);definition[14]=Address(secondTrack);
    firstTrack[4]=123;secondTrack[4]=456;
    Require(carry::Opening(Address(definition)),"two authored roles and the shield flag");
    const auto partner=mem::Seat(1);
    carry::attacking[view.slot].store({hold,partner.slot,partner.generation,99,912});
    auto& receiver=carry::channel;carry::Channel sender;
    receiver.Connect(c.scope,at-100);sender.Connect(c.scope,at-100);
    Require(sender.Receive(Send(receiver,l,c.scope,at-32),other,c.scope,at-28,Verify),"challenge delivered");
    carry::Frame status{at};status.attacks[0]={life,99,912,at-575,42};
    sender.Publish(c.scope,status);
    Require(receiver.Receive(Send(sender,other,c.scope,at),l,c.scope,at+4,Verify),"victim proof delivered");
    const std::array<mem::Handle,2> roles{mem::Seat(0),npc.handle};
    Require(carry::RefuseOpening(roles,body,Address(definition),at+4),"earlier attack veto before grab");
    carry::attacking[view.slot].store({});
    Require(carry::RefuseOpening(roles,body,Address(definition),at+4),"active hit before receipt");
    carry::attacking[view.slot].store({hold,partner.slot,partner.generation,99,912});
    Require(carry::RefuseOpening(roles,body,Address(definition),at+94),"fresh receipt after report expired");
    Require(!carry::RefuseOpening({npc.handle,roles[0]},c.s.physical,Address(definition),at),"reverse grab ignored");
    Require(!carry::RefuseOpening(roles,body,Address(definition),at+125),"stale attack ignored");
    m::Move ended{100,life.spawner,life.host,life.guest,912,0,static_cast<std::uint16_t>(life.ordinal),true,false,true,99};
    for(bool solo:{false,true}){
        ended.ended=!solo;if(solo)ended.solo.emplace();
        carry::AttackReceipt(view.slot,c.scope,at+24,standalone::victim_roots::Pair{view.key,view.peerId,npc,gc::Identify(mem::Player(1))},ended);
        Require(!carry::RefuseOpening(roles,body,Address(definition),at+32),"old report after END or unbound solo");
    }
    std::puts("PASS r676 signed END and solo without a defender leave grab selection to stock");
    carry::attacking[view.slot].store({});definition[12]=0;
    Require(!carry::RefuseOpening(roles,body,Address(definition),at+32),"non-grab still admitted");
    receiver.Connect(0,at);
    std::puts("PASS r676 earlier attack refuses the stock grab only, reverse and stale paths admitted");
    carry::other.store(hold);
    attack.Put(8,mem::Seat(0));attack.Put(0x18,1u);attack.Put(0x20,h::SwitchbladeWeapon);
    Require(cap::Block(body,id)&&cap::Event(event,body,true)&&SelectPair(npc.handle,finisher_selection_tests::kick),"infected melee and selection blocked");
    attack.Put(0x18,0u);
    Require(!cap::Event(event,body,true)&&!cap::Debit(pool),"partner bullet not intercepted");
    StartHealth(pool,0);
    Require(!cap::Block(body,id),"stock bullet death invalidates proof immediately");
    StartHealth(pool,73);
    auto reused=hold;++reused.generation;carry::other.store(reused);
    Require(!cap::Block(body,id),"reused infected slot");
    reused=hold;++reused.book;carry::other.store(reused);
    Require(!cap::Block(body,id),"replaced roster");
    carry::other.store({});
    book.Link(0,false);
    std::puts("PASS r676 infected partner melee and finisher refused, bullet admitted, death, generation and book");
    std::puts("PASS r658 physical human, grace, empty, death, prior pair, holder finish, two target gates, contact, push, other damage, solo");
}
inline void Run(){
    for(bool host:{true,false}){
        WireCases(host);Release(host,false);Release(host,true);Physical(host);
    }
}
}
