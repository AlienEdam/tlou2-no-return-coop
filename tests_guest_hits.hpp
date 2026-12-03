#pragma once
#include "src/hit_wire.hpp"
#include "src/world-sync/native-enemy-candidate-v15/bullet_impact.hpp"
#include "src/guest_hit_owners.hpp"
#include "tests_host_hits.hpp"

static void GuestHitUnits() {
    namespace h=standalone::hits;
    h::Channel host,guest,foreign;
    ej::Digest pairing{};pairing[0]=78;host.Pair(pairing);guest.Pair(pairing);pairing[0]=23;foreign.Pair(pairing);
    const h::Scope scope{1001,2022,7,1};
    const h::Target target{635,2,987,111};
    const h::Time now=4000;
    host.Link(scope,true,now);guest.Link(scope,false,now);foreign.Link(scope,true,now);
    Check(!host.Queue(scope,target,20,now)&&!guest.Queue(scope,{0,2,987,111},20,now)&&!guest.Queue(scope,target,NAN,now),"hit role, identity and amount gates");
    Check(guest.Queue(scope,target,40,now),"guest hit queued");
    std::vector<h::Datagram> packets;
    auto save=[&](h::Bytes w){h::Datagram p{};Check(w.size()==p.size(),"hit wire length");std::copy(w.begin(),w.end(),p.begin());packets.push_back(p);};
    guest.Flush(now,save);Check(packets.size()==1,"first hit transmitted");
    const auto request=packets[0];auto tampered=request;tampered[52]^=1;
    host.Receive(tampered,now);foreign.Receive(request,now);guest.Receive(request,now);
    unsigned unexpected{};
    auto never=[&](const h::Event&,h::Progress&){++unexpected;return h::Result::Refused;};
    host.Drain(now,never);foreign.Drain(now,never);guest.Drain(now,never);
    unsigned applications{};
    auto apply=[&](const h::Event& e,h::Progress&){Check(e.scope==scope&&e.target==target&&e.amount==40,"host resolves both paired process IDs");++applications;return h::Result::Applied;};
    host.Receive(request,now);host.Receive(request,now);host.Drain(now,apply);host.Drain(now,never);host.Flush(now,save);
    Check(applications==1&&packets.size()==2,"duplicate hit applied only once");
    // Lose the first host receipt. The guest retries and the host reuses its decision.
    guest.Flush(now+h::RetryMs,save);host.Receive(packets.back(),now+h::RetryMs);host.Drain(now+h::RetryMs,never);host.Flush(now+h::RetryMs,save);
    guest.Receive(packets.back(),now+h::RetryMs);Check(guest.acknowledged==1&&host.applied==1,"lost receipt recovered");
    // A brief break in readiness cannot make an already applied hit new again.
    host.Link({},true,now+100,false);host.Link(scope,true,now+105);
    host.Receive(request,now+106);host.Drain(now+106,never);
    host.Link({1001,2022,8,1},true,now+110);host.Receive(request,now+110);host.Drain(now+110,never);
    guest.Link(scope,false,now+115,false);
    Check(guest.Queue(scope,target,9,now+116),"a brief offer lapse retains the guest's contact");
    const auto before=packets.size();guest.Flush(now+117,save);Check(packets.size()==before,"queued contact awaits fresh scope");
    guest.Link(scope,false,now+118);guest.Flush(now+118,save);
    Check(packets.size()==before+1,"a retained contact transmits on reconnection");
    guest.Link(scope,false,now+119,false);
    Check(!guest.Queue(scope,target,9,now+118+h::LifeMs),"an expired scope cannot queue new contacts");
    Check(!unexpected,"foreign, duplicate and stale hits cannot reach the game");
    guest.Clear();Check(!guest.Queue(scope,target,10,now+120),"left session rejects hits");
    std::array<std::uint8_t,0x140> nativeEvent{};
    const auto event=reinterpret_cast<std::uintptr_t>(nativeEvent.data());
    unsigned count=1;std::array<float,3> ray{1,0,0};
    std::memcpy(nativeEvent.data()+0x44,&count,sizeof(count));
    std::memcpy(nativeEvent.data()+0x120,ray.data(),sizeof(ray));
    auto read=[](auto at,auto& out){return native::Read(at,out);};
    nr_impact::Contact contact;
    Check(nr_impact::ReadSingle(0x11a0af3,event,read,contact)&&!nr_impact::ReadSingle(0,event,read,contact),
        "only a verified retail bullet callback can exempt a player hit from the melee reach limit");
    nativeEvent[0x44]=2;Check(!nr_impact::ReadSingle(0x11a0af3,event,read,contact),"ambiguous contact rejected");

    namespace gc=standalone::guest_combat;
    gc::ProtectedCopies guard;guard.Select(scope);
    NavigationActor npc(2,17);native::Write(npc.Address()+0xc0,std::uint64_t{635});
    const auto actor=gc::Identify(npc.Address());
    nr_enemy::View view{};view.key={7,1,9,921,635,2};view.slot=4;view.alive=true;view.paired=true;
    guard.Remember(scope,view,actor);
    Check(guard.Find(scope,actor)==view.key,"an authenticated paired native identity remains protected during an offer lapse");
    NavigationActor relocated(2,17);native::Write(relocated.Address()+0xc0,actor.id);
    npc.slot[1]=relocated.Address();native::Write(relocated.Address()+0x80,actor.handle.slot);
    const auto moved=gc::Identify(relocated.Address());
    Check(moved==actor&&guard.Find(scope,moved)==view.key&&!actor.Matches(npc.Address()),"native storage relocation preserves the stable generation and backlink");
    native::Write(relocated.Address()+0x94,std::uint32_t{18});
    const auto reused=gc::Identify(relocated.Address());
    Check(reused.id==actor.id&&!guard.Find(scope,reused)&&!actor.Matches(relocated.Address()),"reused NPC address and ID cannot inherit hit suppression");
    Check(!guard.At(scope,view).id,"a recycled body is absent from the actor lookup");
    guard.Remember(scope,view,reused);
    Check(!guard.Find(scope,reused),"a stale roster row cannot reauthorize the recycled generation");
    view.friendly=true;guard.Observe(scope,view);
    Check(!guard.Find(scope,actor),"a now-friendly roster entry leaves enemy authority");
    guard.Select({1001,2022,8,1});Check(!guard.Find(scope,actor),"encounter or pairing teardown forgets prior enemy authority");
    HostHitUnits();
}
