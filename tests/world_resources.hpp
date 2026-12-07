#pragma once
#include "../src/breakable_glass.hpp"
#include "../src/world_resources_native.hpp"
#include "player_shot_visual.hpp"

namespace world_resource_tests {
namespace w=standalone::world_resources;
namespace n=w::native;
namespace f=player_shot_visual_tests;
namespace join=encounter_join;
using f::Need;
using f::At;
using f::Set;
using w::Id;
constexpr w::Room room{123,7,19,3};
constexpr w::Pair peers{7001,7002};
inline w::Key Pickup(Id slot=41,float x=3.f){
    return {w::MakeAnchor(w::Kind::Pickup,37,slot,95,{x,0,1}),1};
}
inline join::Signer Signer(){join::Digest secret{};secret.fill(0xe1);return join::Signer(secret);}
inline void JoinedCapabilities(){
    const auto signer=Signer();
    join::Message hello;
    hello.sender=peers.host;
    hello.receiver=peers.guest;
    hello.spawn=731;
    join::Session guest(join::Role::Join,peers.guest);
    guest.AdvertiseEncounterSpawn(true);
    for(unsigned mask=0;mask<8;++mask){
        hello.directionalMarks=(mask&1)!=0;
        hello.sharedResources=(mask&2)!=0;
        hello.encounterSpawn=(mask&4)!=0;
        const auto wire=signer.Sign(hello);
        join::Message decoded;
        Need(wire[34]==mask&&signer.Authentic(wire)&&
             join::Decode(std::span(wire).first(join::PayloadBytes),decoded)&&decoded==hello,
             "signed Hello retains each independent bit and its spawn offer");
        guest.Receive(decoded,100+mask,nullptr,[]{return join::BoardState{};},[](const auto&){});
        Need(guest.SupportsDirectionalMarks()==hello.directionalMarks&&
             guest.SupportsSharedResources()==hello.sharedResources&&guest.SupportsEncounterSpawn()==hello.encounterSpawn,
             "session updates each capability from the current peer Hello");
    }
    for(auto type:{join::Type::Start,join::Type::Reply}){
        for(unsigned verdict=0;verdict<=static_cast<unsigned>(join::Verdict::Busy);++verdict){
            auto message=hello;
            message.type=type;
            message.verdict=static_cast<join::Verdict>(verdict);
            const auto wire=signer.Sign(message);
            join::Message decoded;
            Need(wire[34]==verdict&&signer.Authentic(wire)&&
                 join::Decode(std::span(wire).first(join::PayloadBytes),decoded)&&decoded.verdict==message.verdict&&
                 !decoded.directionalMarks&&!decoded.sharedResources&&!decoded.encounterSpawn,
                 "Start and Reply use the legacy verdict byte");
        }
    }
    namespace glass=standalone::breakables;
    const auto poll=w::Encode(signer,room,peers,{w::Op::Poll});
    const auto control=signer.Sign(hello);
    Need(w::Marker(poll)&&!glass::Marker(poll)&&!w::Marker(control)&&!glass::Marker(control),
         "resource and control messages route independently of glass");
    glass::Channel glassHost;
    glassHost.Bind({{peers.host,peers.guest,11,12,9,{room.node,room.sub,room.start},native_join::Scene::Encounter},true},100);
    nr_enemy::Signer glassSigner{join::Digest{}};
    unsigned offers{};
    glassHost.Send(100,[&](glass::Span data){return glassSigner.Mac(data);},[&](glass::Span wire){
        Need(glass::Marker(wire)&&!w::Receive(signer,wire)&&!signer.Authentic(wire),
             "a signed glass offer passes through the other two receivers");
        ++offers;
        return true;
    });
    Need(offers==1&&!glassHost.Enabled(),"glass requires its own peer offer");
    std::puts("PASS r296 signed Hello masks, legacy verdicts and independent resource and glass messages");
}
inline void Exchange(w::Ledger& guest,w::Ledger& host,const join::Signer& signer,w::Pair p=peers){
    auto deliver=[&](w::Ledger& from,w::Ledger& to){
        for(auto m:from.Outgoing()){
            auto wire=w::Encode(signer,room,p,m);w::Message decoded{};
            Need(w::Decode(signer,wire,room,p,decoded)&&decoded==m,"signed resource packet round trip");
            to.Receive(decoded);to.Receive(decoded);
        }
    };
    deliver(guest,host);deliver(host,guest);
}
inline void Transport(){
    const auto signer=Signer();
    auto key=Pickup();
    auto same=w::MakeAnchor(w::Kind::Pickup,37,41,709,{3.f,-0.f,1.f});
    Need(same==key.anchor&&Pickup(96)!=key&&Pickup(41,3.01f)!=key,"authored slot survives different rolled contents and signed zero");
    auto loose=w::MakeAnchor(w::Kind::Pickup,0,0,95,{3,0,1});auto otherLoose=loose;++otherLoose.item;
    Need(loose.Valid()&&otherLoose.Valid()&&loose!=otherLoose&&loose!=same,"loose drops match by type and initial world placement");
    auto looseBox=w::MakeAnchor(w::Kind::Container,0,0,0,{3,0,1});
    Need(looseBox.Valid()&&looseBox!=loose,"unlabelled stock openables use their own placement and kind");
    auto missing=loose;missing.item=0x3c0d17bad169557bULL;auto unnamed=key.anchor;unnamed.spawner=0xf8cff7598726a837ULL;
    Need(!missing.Valid()&&!unnamed.Valid(),"stock absence sentinels cannot identify a shared item");
    auto invalid=key;invalid.anchor.position[0]=0x7fc00000;
    Need(!invalid.Valid(),"nonfinite placement refused");
    join::Session seat(join::Role::Host,peers.host),other(join::Role::Join,peers.guest);
    seat.AdvertiseSharedResources(true);
    seat.Tick(100,true,{},nullptr,[&](join::Message hello){
        join::Message copy{};auto payload=join::Encode(hello);
        Need(payload[34]<=static_cast<unsigned>(join::Verdict::Busy)&&join::Decode(payload,copy)&&copy.sharedResources,"Hello fits the legacy detail byte");
        other.Receive(copy,100,nullptr,[]{return join::BoardState{};},[](auto){});
        Need(other.SupportsSharedResources(),"new peer negotiates resource capability");
        copy.sharedResources=false;other.Receive(copy,101,nullptr,[]{return join::BoardState{};},[](auto){});
        Need(!other.SupportsSharedResources(),"older Hello retains stock co-op");
    });
    w::Ledger host,guest;host.Link(room,peers,true,true,true);guest.Link(room,peers,false,true,true);
    Need(guest.Begin(key).action==w::Decision::Wait,"guest waits before stock inventory");
    auto request=guest.Outgoing().at(0);
    auto tampered=w::Encode(signer,room,peers,request);tampered[81]^=1;w::Message decoded;
    Need(!w::Decode(signer,tampered,room,peers,decoded),"tampered request rejected");
    const auto original=w::Encode(signer,room,peers,request);auto different=room;++different.start;
    Need(!w::Decode(signer,original,different,peers,decoded)&&!w::Decode(signer,original,room,{3,4},decoded),"past encounter and different boots rejected");
    auto outOfOrder=request;++outOfOrder.number;
    Need(!host.Receive(outOfOrder)&&host.Receive(request),"out-of-order guest command refused");
    Need(host.Begin(key).action==w::Decision::Refuse,"guest request winning the host race reserves one occurrence");
    Exchange(guest,host,signer);
    const auto grant=guest.PopGrant();
    Need(grant&&grant->key==key&&!guest.PopGrant(),"replayed grant cannot run a second pickup");
    Need(guest.Finish(key,grant->number,true),"only a completed stock pickup confirms a take");
    Exchange(guest,host,signer);Exchange(guest,host,signer);
    Need(host.Done(key)&&guest.Done(key)&&host.History().size()==1&&guest.History().size()==1,"single removal survives command and entry replay");
    auto second=Pickup(96);
    Need(host.Begin(second).action==w::Decision::Collect&&guest.Begin(second).action==w::Decision::Wait,"two local grabs before either has seen the other");
    Exchange(guest,host,signer);
    Need(!guest.PopGrant()&&host.Finish(second,0,true),"host-first race has one taker");
    Exchange(guest,host,signer);
    auto third=Pickup(98);
    auto refused=guest.Begin(third);Exchange(guest,host,signer);
    Need(guest.PopGrant().has_value()&&guest.Finish(third,refused.ticket,false),"failed pre-grant stock checks release a reservation");
    Exchange(guest,host,signer);
    Need(host.Begin(third).action==w::Decision::Collect&&host.Finish(third,0,false)&&!host.Done(third),"host can retry an untaken item");
    auto guestOnly=Pickup(106);
    auto one=guest.Begin(guestOnly);Exchange(guest,host,signer);
    Need(guest.PopGrant().has_value()&&guest.Finish(guestOnly,one.ticket,true),"host arbitrates a genuine guest-only spawn");
    Exchange(guest,host,signer);
    w::Key container{w::MakeAnchor(w::Kind::Container,37,81,0,{2,0,1}),1};
    guest.Opened(container);guest.Opened(container);
    Exchange(guest,host,signer);Exchange(guest,host,signer);
    const w::Pair reconnect{peers.host,8003};
    w::Ledger late;host.Link(room,reconnect,true,true,true);late.Link(room,reconnect,false,true,true);
    const auto page=host.Outgoing();
    Need(page.size()==4&&!late.Receive(page.back()),"late join waits for the missing history prefix");
    Exchange(late,host,signer,reconnect);Exchange(late,host,signer,reconnect);
    Need(host.History()==late.History()&&late.Done(guestOnly)&&late.Done(container)&&!late.PopGrant(),"late join reproduces the full world without granting past inventory");
    late.Link(room,reconnect,false,true,false);
    Need(late.Begin(third).action==w::Decision::Refuse,"guest cannot spend a lost authority lease");
    w::Ledger legacy;legacy.Link(room,reconnect,false,false,true);
    Need(legacy.Begin(key).action==w::Decision::Stock&&legacy.Outgoing().empty(),"legacy peer never waits for resource packets");
    late.Link(room,{888,999},false,false,true);
    Need(late.Begin(third).action==w::Decision::Stock&&late.Outgoing().empty(),"a new legacy boot drops the previous capability");
    auto provisional=room;provisional.start=0;
    w::Ledger solo,newGuest;solo.Link(provisional,{},true,false,false);
    Need(solo.Begin(key).action==w::Decision::Collect&&solo.Finish(key,0,true),"a host can take a real item before a peer arrives");
    solo.Opened(container);
    Need(solo.Outgoing().empty()&&!w::Decode(signer,w::Encode(signer,provisional,peers,request),provisional,peers,decoded),"unsigned worlds never exchange traffic");
    solo.Link(room,peers,true,true,true);newGuest.Link(room,peers,false,true,true);Exchange(newGuest,solo,signer);
    Need(newGuest.History()==solo.History()&&newGuest.Done(key)&&newGuest.Done(container)&&!newGuest.PopGrant(),"a new guest inherits the host's pre-pair takes and openings");
    host.Link(different,reconnect,true,true,true);
    Need(!host.Done(key)&&host.Begin(key).action==w::Decision::Collect,"same placement is collectable in a new encounter");
}

struct Object {
    alignas(16) std::array<std::uint8_t,0x780> bytes{};
    alignas(16) std::array<std::uint8_t,0x470> control{};
    std::array<n::Ptr,20> table{};
    std::array<n::Ptr,2> entry{};
    std::array<std::uint8_t,0xb0> source{};
    std::array<std::uint8_t,0x60> level{};
    n::Ptr p(){return At(bytes);}
    Object(Id actor,unsigned gen,Id item,bool container=false,Id slot=41){
        table[0x58/8]=n::image+(container?n::containerInit:n::dataInit);entry[1]=p();
        Set(p(),0,At(table));Set(p(),0x80,At(entry));Set(p(),0x94,gen);Set(p(),0xc0,actor);
        Set(p(),0x150,At(source));Set(p(),0x4a8,At(control));Set(p(),0x640,item);
        Set(At(control),0,n::image+0x2c2bbd0);Set(At(control),0x10,At(entry));Set(At(control),0x18,gen);
        Set(At(source),0,std::array<float,3>{3,0,1});Set(At(source),0x58,slot);Set(At(source),0x88,At(level));Set(At(level),0x50,Id{37});
    }
};
inline unsigned awards{},removals{},opens{},actorOpens{};
inline bool accept{};
inline n::Ptr expectedActor{};
inline void __fastcall Collect(n::Ptr control,const void* input,n::Ptr mode,bool* flag){
    const auto picker=n::ident::Resolve(n::ident::Handle(reinterpret_cast<n::Ptr>(input)));
    Need(picker==expectedActor&&mode&&f::Get<Id>(mode,0x18)==811&&f::Get<std::uint8_t>(mode,0x10)==5,
         "stock collector receives the original physical player and options");
    if(flag)*flag=false; // This output is independent of the stock retirement.
    if(!accept)return;
    ++awards;n::Retiring(n::ident::Resolve(n::ident::Handle(control+0x10)));
}
inline void __fastcall Remove(n::Ptr){++removals;}
inline native_join::Body* __fastcall Pose(void* source,native_join::Body* result){
    std::memcpy(result,source,sizeof(*result));return result;
}
inline void __fastcall Open(n::Ptr p,const void* actor,Id action,bool){
    Need(action==n::openSymbol,"stock container opens with the open action");
    if(*static_cast<const Id*>(actor)){
        Need(n::ident::Resolve(n::ident::Handle(reinterpret_cast<n::Ptr>(actor)))==expectedActor,"opening player is the local physical actor");
        ++actorOpens;
    }
    ++opens;Set(p,0x734,std::uint8_t{1});
}
inline void Native(){
    const auto prevGame=native_join::native::game,prevImage=n::image;
    auto prevPick=n::stockPickup;auto prevRetire=n::stockRetire;auto prevOpen=n::stockOpen;auto prevPose=n::stockPose;
    n::image=0x140000000;n::stockPickup=&Collect;n::stockRetire=&Remove;n::stockOpen=&Open;n::stockPose=&Pose;
    const auto signer=Signer();
    f::Body local(1207,17),partner(1208,21);
    alignas(16) std::array<Id,4> slots{};local.Bind(At(slots),0);partner.Bind(At(slots),16);
    native_join::native::game=At(slots)-0x41227b0;expectedActor=local.p();
    alignas(16) std::array<std::uint8_t,32> mode{};
    Set(At(mode),0x10,std::uint8_t{5});Set(At(mode),0x18,Id{811});
    for(bool host:{true,false}){
        w::Link({}, {},host,false,false,true);n::Frame(GetTickCount64());w::Link(room,peers,host,true,true,false);
        w::Ledger remote;remote.Link(room,peers,!host,true,true);
        Id clock=GetTickCount64(),sent{};
        auto pump=[&]{
            for(auto m:remote.Outgoing()){
                const auto wire=w::Encode(signer,room,peers,m);w::Receive(signer,wire);w::Receive(signer,wire);
            }
            clock+=70;
            w::SendDue(signer,clock,sent,[&](auto wire){
                w::Message m;Need(w::Decode(signer,wire,room,peers,m),"real resource extension encodes valid packet");
                remote.Receive(m);remote.Receive(m);return true;
            });
            n::Frame(GetTickCount64());
        };
        Object item(host?201:987,host?3:19,host?95:709);
        n::Born(item.p(),n::Source::Data);n::Frame(GetTickCount64());
        const auto key=Pickup();Need(n::Lookup(n::ident::BodyOf(item.p())).key==key,"different native process IDs and generations resolve to the same authored pickup");
        bool result=true;awards=removals=opens=actorOpens=0;accept=false;
        Need(n::Intercept(At(item.control),slots.data()+2,At(mode),&result)&&!result&&!awards,"partner replica cannot collect physical inventory");
        Need(n::Intercept(At(item.control),slots.data(),At(mode),&result),"stock refusal is observed");
        for(unsigned i=0;i<6;++i)pump();
        Need(!awards&&!removals&&!w::book.Done(key)&&!remote.Done(key),"a stock refusal leaves both inventories and the world untouched");
        accept=true;
        Need(n::Intercept(At(item.control),slots.data(),At(mode),&result),"physical callback is owned");
        if(!host)Need(!awards,"guest has no stock debit before the grant");
        for(unsigned i=0;i<8;++i)pump();
        Need(awards==1&&!removals&&w::book.Done(key)&&remote.Done(key),"exactly one native grant, false stock flag, no extra retirement on the collector");
        Object twin(311,4,96);
        n::Born(twin.p(),n::Source::Data);pump();
        auto repeat=key;++repeat.occurrence;
        Need(n::Lookup(n::ident::BodyOf(twin.p())).key==repeat&&!removals,"a later spawn at the same slot has its own occurrence");
        Object looseItem(host?397:391,host?17:58,751);
        Set(looseItem.p(),0x150,n::Ptr{});Set(looseItem.p(),0x100,native_join::Body{{9,8,7,2,0,0,0,1}});
        n::Born(looseItem.p(),n::Source::Data);
        Set(looseItem.p(),0x100,native_join::Body{{20,31,42,1,0,0,0,1}});pump();
        w::Key looseKey{w::MakeAnchor(w::Kind::Pickup,0,0,751,{9,8,7}),1};
        Need(n::Lookup(n::ident::BodyOf(looseItem.p())).key==looseKey,"an anonymous drop keeps its birth point after physics moves it");
        Object other(401,2,107,false,107);
        const auto otherKey=Pickup(107);
        if(host){auto d=remote.Begin(otherKey);pump();pump();Need(remote.PopGrant().has_value()&&remote.Finish(otherKey,d.ticket,true),"guest wins unseen pickup");}
        else{Need(remote.Begin(otherKey).action==w::Decision::Collect&&remote.Finish(otherKey,0,true),"host wins unseen pickup");}
        for(unsigned i=0;i<4;++i)pump();
        Need(!removals&&awards==1,"one-sided spawn cannot remove a different item");
        n::Born(other.p(),n::Source::Data);for(unsigned i=0;i<3;++i)pump();
        Need(removals==1&&awards==1,"late matching native spawn retires once without inventory");
        Object box(500,11,0,true,81);n::Born(box.p(),n::Source::Container);n::Frame(GetTickCount64());
        const auto boxKey=n::Lookup(n::ident::BodyOf(box.p())).key;remote.Opened(boxKey);
        for(unsigned i=0;i<5;++i)pump();
        Need(n::Opened(box.p())&&opens==1&&!actorOpens&&awards==1,"both directions open once without a collector or a second inventory change");
        Object localBox(501,12,0,true,82);n::Born(localBox.p(),n::Source::Container);pump();
        const auto localBoxKey=n::Lookup(n::ident::BodyOf(localBox.p())).key;
        n::Opening(localBox.p(),slots.data(),n::openSymbol,false);
        for(unsigned i=0;i<5;++i)pump();
        Need(remote.Done(localBoxKey)&&opens==2&&actorOpens==1&&awards==1,"the original local stock open publishes and never reopens on its owner");
    }
    w::Link({}, {},true,false,false,true);n::Frame(GetTickCount64());
    auto localRoom=room;localRoom.start=0;w::Link(localRoom,{},true,false,false,false);
    Object early(899,4,87);n::Born(early.p(),n::Source::Data);n::Frame(GetTickCount64());
    bool flag{};awards=removals=0;accept=true;
    Need(n::Intercept(At(early.control),slots.data(),At(mode),&flag)&&awards==1,"ordinary unpaired host pickup uses stock");
    w::Link(room,peers,true,true,true,false);n::Frame(GetTickCount64());
    Need(w::book.Done(Pickup())&&n::Lookup(n::ident::BodyOf(early.p())).key==Pickup()&&!removals,"host bindings and winner survive first signed start");
    w::Link({}, {},true,false,false,true);n::Frame(GetTickCount64());
    n::image=prevImage;n::stockPickup=prevPick;n::stockRetire=prevRetire;n::stockOpen=prevOpen;n::stockPose=prevPose;native_join::native::game=prevGame;
}
inline void Run(){
    JoinedCapabilities();
    Transport();Native();
    std::puts("PASS r293 shared resource identity, host arbitration, replay, one-sided spawns and late joins");
    std::puts("PASS r293 both stock collectors, observer-only retirement and actor-free container opening");
}
}
