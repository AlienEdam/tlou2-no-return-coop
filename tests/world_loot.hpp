#pragma once
#include "world_resources.hpp"

namespace world_loot_tests {
namespace f=world_resource_tests;
namespace fixture=player_shot_visual_tests;
namespace w=standalone::world_resources;
namespace n=w::native;
namespace l=w::loot;
using f::Need;using f::At;using f::Set;using f::Id;
using Ptr=n::Ptr;
using Object=f::Object;
constexpr l::Contents hostRoll{774,0,11,4,2},guestRoll{775,0,0,1,0};
constexpr native_join::Body placement{{3,0,1,1,0,0,0,1}};
constexpr l::Enemy enemy{271,2};
inline Id tick{};
inline void Frame(){n::Frame(tick+=200);}
inline void Link(bool host,w::Pair peers=f::peers){
    w::Link({}, {},host,false,false,true);Frame();
    w::Link(f::room,peers,host,true,true,false,true);
    l::Receive(f::Signer(),l::Encode(f::Signer(),{l::Type::Offer,{},peers,!host}));
}
struct Args {
    n::ItemInfo info{};n::SpawnArgs frame{};native_join::Body pose{placement};
    std::array<std::byte,8> trailing{};
    Args(l::Contents c,Id interaction,Id owner=0){
        n::At(frame,0x28,At(info.bytes));n::At(frame,0x20,reinterpret_cast<Ptr>(&pose));
        n::At(info,0,l::Domain("ItemPickupSpawnInfo"));n::At(info,0x18,interaction);
        n::At(info,0x28,c.item);n::At(info,0x38,c.amount);n::At(info,0x3c,c.ammo);
        n::At(info,0x40,c.bundle);n::At(info,0x90,owner);
    }
};
inline unsigned constructors{},spawns{},awards{},retires{},opens{};
inline Id lastAward{};
inline Object* materialized{};
inline Ptr testEmitter{};
inline Ptr __fastcall Init(Ptr p,Ptr out,Ptr args){
    ++constructors;const auto info=fixture::Get<Ptr>(args,0x28);
    Set(p,0x640,fixture::Get<Id>(info,0x28));Set(p,0x648,fixture::Get<int>(info,0x38));
    Set(p,0x64c,fixture::Get<int>(info,0x3c));Set(p,0x650,fixture::Get<Id>(info,0x40));
    Set(out,0,0);return out;
}
inline bool InitObject(Object& o,l::Contents c,Id interaction,Id owner=0){
    Args a{c,interaction,owner};alignas(16) std::array<Id,2> result{};
    Set(o.p(),0x100,placement);
    Need(n::DataInit(o.p(),At(result),At(a.frame.bytes))==At(result),"pickup initializer preserves result storage");
    return result[0]==0;
}
inline Id Spawn(const l::Entry& e){
    ++spawns;
    Need(materialized&&e.pose.v==placement.v,"host roll uses the signed placement");
    return InitObject(*materialized,guestRoll,l::Scavenge)?n::ident::BodyOf(materialized->p()).id:0;
}
inline void __fastcall Take(Ptr ctl,const void* picker,Ptr,bool*){
    Need(n::ident::Resolve(n::ident::Handle(reinterpret_cast<Ptr>(picker)))==native_join::native::Player(0),
         "only the local physical inventory receives the award");
    auto body=n::ident::Handle(ctl+0x10);auto p=n::ident::Resolve(body);
    ++awards;lastAward=fixture::Get<Id>(p,0x640);n::Retiring(p);Set(body.entry,8,Ptr{});
}
inline void __fastcall Remove(Ptr p){auto body=n::ident::BodyOf(p);++retires;Set(body.entry,8,Ptr{});}
inline void __fastcall Open(Ptr p,const void*,Id action,bool){
    Need(action==n::openSymbol,"stock open event preserved");++opens;
    if(!n::Opened(p)){
        Set(p,0x720,w::book.Host()?hostRoll.item:guestRoll.item);Set(p,0x728,Id{8901});
        Set(p,0x730,w::book.Host()?4:1);Set(p,0x734,std::uint8_t{1});
    }
}
inline bool Enemy(Id id,l::Enemy& out){
    if(id==5001||id==8009)out=enemy;
    return true;
}
inline std::vector<Object*> drops;
inline Ptr __fastcall Drop(Ptr owner){
    const auto id=n::ident::BodyOf(owner).id;
    for(auto* d:drops){
        Set(d->p(),0x150,Ptr{});
        Need(InitObject(*d,w::book.Host()?hostRoll:guestRoll,l::Dropped,id),"each dropped item runs stock selection");
    }
    return owner;
}
inline void Publish(const std::vector<l::Entry>& rows,Id receipts=0,w::Pair peers=f::peers){
    for(std::size_t i=0;i<rows.size();++i){
        const auto& e=rows[i];
        auto wire=l::Encode(f::Signer(),{e.type,f::room,peers,true,i+1,e,receipts});
        Need(l::Receive(f::Signer(),wire)&&l::Receive(f::Signer(),wire),"catalog replay routed on actual signed receiver");
    }
}
inline void Exchange(w::Ledger& host,w::Pair peers=f::peers){
    for(unsigned i=0;i<6;++i){
        for(auto m:w::book.Outgoing())host.Receive(m);
        for(auto m:host.Outgoing()){
            auto bytes=w::Encode(f::Signer(),f::room,peers,m);
            w::Receive(f::Signer(),bytes);w::Receive(f::Signer(),bytes);
        }
        Frame();
    }
}
inline void Native(){
    const auto previousImage=n::image,previousGame=native_join::native::game;
    auto previousData=n::stockData;auto previousPose=n::stockPose;auto previousPickup=n::stockPickup;
    auto previousRetire=n::stockRetire;auto previousOpen=n::stockOpen;auto previousDrop=n::stockDrop;
    auto previousSpawn=n::spawnChosen;auto previousLookup=n::enemyLookup;
    n::image=0x140000000;n::stockData=Init;n::stockPose=f::Pose;n::stockPickup=Take;n::stockRetire=Remove;
    n::stockOpen=Open;n::stockDrop=Drop;n::spawnChosen=Spawn;n::enemyLookup=Enemy;
    fixture::Body local(100,11),partner(101,12),hostNpc(5001,37),guestNpc(8009,81);
    alignas(16) std::array<Id,4> seats{};local.Bind(At(seats),0);partner.Bind(At(seats),16);
    native_join::native::game=At(seats)-0x41227b0;
    tick=GetTickCount64();Link(true);
    {
        Object anonymous(190,2,0);Set(anonymous.p(),0x150,Ptr{});
        Args custom{hostRoll,l::Domain("custom-interaction")};
        auto locator=placement;native_join::Body reported{};
        n::AuthoredPose(&locator,&reported);n::SpawnPose(&locator,&custom.pose);
        n::Birth spot{n::ident::BodyOf(anonymous.p()),n::Source::Data};
        n::ReadOrigin(spot,At(custom.frame.bytes));n::Classify(spot);
        Need(spot.origin.family==n::Family::World,"the stock spawner locator identifies a scripted spot with a custom interaction");
        auto other=placement;n::SpawnPose(&other,&custom.pose);
        n::Birth loose{spot.body,n::Source::Data};n::ReadOrigin(loose,At(custom.frame.bytes));n::Classify(loose);
        Need(loose.origin.family==n::Family::Runtime,"an unrelated runtime locator at the same point retains its stock roll");
    }
    Object hostItem(200,4,0),hostDrop(201,5,0),hostBox(202,6,0,true,81);
    Need(InitObject(hostItem,hostRoll,l::Scavenge),"host keeps its authored roll");
    drops={&hostDrop};n::NpcDrop(hostNpc.p());n::Born(hostBox.p(),n::Source::Container);Frame();
    n::Opening(hostBox.p(),seats.data(),n::openSymbol,false);
    const auto worldKey=n::Lookup(n::ident::BodyOf(hostItem.p())).key;
    const auto dropKey=n::Lookup(n::ident::BodyOf(hostDrop.p())).key;
    const auto boxKey=n::Lookup(n::ident::BodyOf(hostBox.p())).key;
    Need(worldKey==f::Pickup()&&dropKey==w::Key{l::EnemySlots(enemy,37),1}&&w::book.Done(boxKey),
         "host source generation and slot are independent from the drop contents");
    auto host=w::book;
    const auto rows=l::catalog.Rows();
    Need(rows.size()==3&&l::catalog.Find(l::Type::World,worldKey)->contents==hostRoll&&
         l::catalog.Find(l::Type::Box,boxKey)->contents.amount==4,"host saved a world roll, a source generation and the opened box");
    Link(false);
    Object early(301,10,0),replay(302,11,0),guestDrop(303,12,0),extra(304,13,0),guestBox(305,14,0,true,81);
    materialized=&replay;Set(replay.p(),0x150,Ptr{});
    constructors=awards=spawns=retires=opens=0;
    Need(!InitObject(early,guestRoll,l::Scavenge)&&!constructors,"early guest world roll never reaches the stock constructor");
    drops={&guestDrop};n::NpcDrop(guestNpc.p());
    Set(extra.p(),0x150,Ptr{});
    Need(InitObject(extra,guestRoll,l::Dropped,8009),"a delayed death drop retains its stock descriptor's NPC ID");
    n::Born(guestBox.p(),n::Source::Container);Frame();
    bool flag{};
    const auto press=[&](Object& item){return n::Intercept(At(item.control),seats.data(),0,&flag);};
    Need(press(guestDrop)&&!awards,"guest cannot collect an unbound enemy generation");
    n::Opening(guestBox.p(),seats.data(),n::openSymbol,false);
    Need(!opens&&!n::Opened(guestBox.p()),"opening on P2 waits for stock's host contents");
    Publish(rows,host.History().size());Frame();
    Need(!spawns,"late world materialization waits for the accompanying take history");
    Exchange(host);
    Need(spawns==1&&n::Lookup(n::ident::BodyOf(replay.p())).key==worldKey&&
         fixture::Get<Id>(replay.p(),0x640)==hostRoll.item&&fixture::Get<int>(replay.p(),0x648)==hostRoll.amount&&
         fixture::Get<int>(replay.p(),0x64c)==hostRoll.ammo&&fixture::Get<Id>(replay.p(),0x650)==hostRoll.bundle,
         "stock guest materialization uses the exact host item, quantity, ammunition and bundle");
    Need(opens==1&&n::Opened(guestBox.p())&&fixture::Get<Id>(guestBox.p(),0x720)==hostRoll.item&&
         fixture::Get<int>(guestBox.p(),0x730)==4,"guest stock open restores the host's saved choice");
    const auto extraKey=n::Lookup(n::ident::BodyOf(extra.p())).key;
    Need(n::Lookup(n::ident::BodyOf(guestDrop.p())).key==dropKey&&extraKey==w::Key{l::EnemySlots(enemy,37),2}&&
         fixture::Get<Id>(guestDrop.p(),0x640)==guestRoll.item,"different local rolls share only their producer slot");
    Need(press(guestDrop)&&host.Begin(dropKey).action==w::Decision::Collect&&host.Finish(dropKey,0,true),"host races the outstanding guest press");
    Exchange(host);
    Need(!awards&&retires==1&&n::ident::BodyOf(extra.p())&&w::book.Done(dropKey),
         "the losing guest retires only the matching drop via stock, with no inventory grant");
    Need(press(extra),"unmatched guest slot may be taken");Exchange(host);
    Need(awards==1&&lastAward==guestRoll.item&&retires==1&&host.Done(extraKey),
         "the extra stays local and grants its own ammunition once");
    Need(press(replay),"guest presses the host-selected world pickup");
    for(auto m:w::book.Outgoing())host.Receive(m);
    Need(host.Begin(worldKey).action==w::Decision::Refuse,"a granted guest wins the reverse simultaneous grab");
    Exchange(host);Need(awards==2&&lastAward==hostRoll.item&&host.Done(worldKey),"the winning guest receives the authored host result");
    const w::Pair late{f::peers.host,9191};host.Link(f::room,late,true,true,true);Link(false,late);
    Object lateWorld(405,17,0),lateDrop(406,18,0);
    spawns=awards=retires=0;Publish(rows,host.History().size(),late);
    drops={&lateDrop};n::NpcDrop(guestNpc.p());
    Need(!InitObject(lateWorld,guestRoll,l::Scavenge),"late native spawn waits for take history");
    Exchange(host,late);
    Need(!spawns&&!awards&&retires==1&&w::book.Done(worldKey)&&w::book.Done(dropKey),
         "late join replays completed world and enemy takes without respawn or inventory");
    Link(false,late);
    Object delayed(501,21,0);Set(delayed.p(),0x150,Ptr{});
    n::spawnChosen=[](const l::Entry&)->Id{++spawns;return 501;};
    spawns=retires=0;
    Publish({{l::Type::World,worldKey,hostRoll,placement}},0,late);Frame();
    Need(spawns==1&&InitObject(delayed,guestRoll,l::Scavenge),"a delayed initializer accepts the allocated stock process ID");
    Frame();
    Need(n::Lookup(n::ident::BodyOf(delayed.p())).key==worldKey&&fixture::Get<Id>(delayed.p(),0x640)==hostRoll.item,
         "a deferred initializer uses the signed world choice after the spawn call returns");
    w::Link({}, {},true,false,false,true);Frame();Frame();
    Need(retires==1,"encounter exit retires the live deferred pickup once through the stock path");
    Link(false,late);
    Object canceled(502,22,0);Set(canceled.p(),0x150,Ptr{});
    n::spawnChosen=[](const l::Entry&)->Id{++spawns;return 502;};
    Publish({{l::Type::World,worldKey,hostRoll,placement}},0,late);Frame();
    w::Link({}, {},true,false,false,true);Frame();
    Need(!InitObject(canceled,guestRoll,l::Scavenge),"a queued initializer from the previous encounter is canceled");
    Link(true);
    const auto previousGeneration=n::generationLookup;
    n::generationLookup=[](Id spawner,unsigned occurrence,Id& hostId)->unsigned{
        if(spawner!=enemy.spawner||occurrence!=enemy.occurrence)return 0;
        hostId=5001;return 37;
    };
    const auto source=l::Producer(enemy,1);
    const auto request=l::Encode(f::Signer(),{l::Type::NeedGeneration,f::room,f::peers,false,0,{l::Type::NeedGeneration,source}});
    Need(l::Receive(f::Signer(),request),"a guest with an extra drop can ask for its source generation");
    Frame();
    const auto* generation=l::catalog.Find(l::Type::Generation,source);
    Need(generation&&generation->generation==37&&l::catalog.Rows().size()==1,
         "a host with zero local drops answers from its enemy occurrence without creating a pickup");
    n::generationLookup=previousGeneration;
    Link(false);
    Object emptyBox(601,32,0,true,81);
    n::Born(emptyBox.p(),n::Source::Container);Frame();
    w::Ledger emptyHost;emptyHost.Link(f::room,f::peers,true,true,true);
    n::Opening(emptyBox.p(),seats.data(),n::openSymbol,false);
    Publish({{l::Type::Box,boxKey,{}}});
    opens=0;Exchange(emptyHost);
    Need(opens==1&&n::Opened(emptyBox.p())&&!fixture::Get<Id>(emptyBox.p(),0x720),
         "the guest stock container restores an empty host roll");
    w::Link({}, {},true,false,false,true);Frame();
    const auto previousProcessLookup=n::processLookup;
    n::processLookup=[](Id id){return n::ident::BodyOf(testEmitter).id==id?testEmitter:Ptr{};};
    const auto propDrop=[&](bool hostSeat,Id id,float x){
        Link(hostSeat);
        Object prop(id,33,0,false,92),item(id+1,34,0);
        testEmitter=prop.p();Set(item.p(),0x150,Ptr{});
        Args a{hostSeat?hostRoll:guestRoll,l::Dropped,id};a.pose.v[0]=x;
        Set(item.p(),0x100,a.pose);alignas(16) std::array<Id,2> result{};
        n::DataInit(item.p(),At(result),At(a.frame.bytes));Frame();
        const auto key=n::Lookup(n::ident::BodyOf(item.p())).key;
        Need(key.Valid()&&n::ident::BodyOf(item.p()),"a moving runtime drop has a bound stock object");
        w::Link({}, {},hostSeat,false,false,true);Frame();return key;
    };
    const auto fromHost=propDrop(true,701,8.f);
    Need(propDrop(false,801,19.f)==fromHost,"one authored runtime producer matches different item rolls and landing points");
    n::processLookup=previousProcessLookup;testEmitter=0;
    n::stockData=previousData;n::stockPose=previousPose;n::stockPickup=previousPickup;n::stockRetire=previousRetire;
    n::stockOpen=previousOpen;n::stockDrop=previousDrop;n::spawnChosen=previousSpawn;n::enemyLookup=previousLookup;
    n::image=previousImage;native_join::native::game=previousGame;materialized=nullptr;drops.clear();
}
inline void Protocol(){
    l::Catalog guest;guest.Link(f::room,f::peers,false,true);guest.Offer();
    l::Entry a{l::Type::World,f::Pickup(),hostRoll,placement};auto b=a;++b.key.occurrence;
    Need(!guest.Accept(2,b)&&guest.Accept(1,a)&&guest.Accept(1,a)&&!guest.Accept(1,b)&&guest.Accept(2,b),
         "out-of-order, duplicate and conflicting catalog rows preserve the prefix");
    auto wire=l::Encode(f::Signer(),{a.type,f::room,f::peers,true,1,a});
    l::Envelope decoded;
    Need(l::Decode(f::Signer(),wire,decoded)&&decoded.entry==a&&!w::Marker(wire),"signed loot messages have an independent route");
    wire[68]^=1;Need(!l::Decode(f::Signer(),wire,decoded),"a modified signed loot roll is rejected");
    Need(l::EnemySlots(enemy,37)!=l::EnemySlots(enemy,38),"reused enemy occurrence with a new generation is disjoint");
    guest.Link(f::room,{f::peers.host,7004},false,true);Need(!guest.Enabled()&&guest.Rows().empty(),"legacy or new peer starts with fresh negotiation");
    w::Ledger host;host.Link(f::room,f::peers,true,true,true);
    const auto legacy=f::Pickup(771);const w::Key canonicalKey{l::EnemySlots(enemy,37),1};
    Need(host.Begin(legacy).action==w::Decision::Collect&&host.Alias(legacy,canonicalKey)&&
         host.Begin(canonicalKey).action==w::Decision::Refuse&&host.Finish(legacy,0,true)&&host.Done(legacy)&&host.Done(canonicalKey),
         "a pre-negotiation legacy reservation and a source-slot claim elect one winner");
}
inline void Run(){
    Protocol();Native();
    std::puts("PASS r297 host world and container rolls reach the stock guest constructor and openable");
    std::puts("PASS r297 per-seat enemy drops, simultaneous grabs, unmatched slots and late-join takes");
}
}
