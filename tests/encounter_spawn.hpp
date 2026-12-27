#pragma once
#include "encounter_buddy.hpp"
#include "../src/encounter_spawn.hpp"

namespace encounter_spawn_tests {
namespace sp=standalone::encounter_spawn;
namespace action=standalone::assault_director::script::spawn_action;
namespace vm=standalone::assault_director::script;
using sp::Id;
using sp::Point;
constexpr Id hostMarker=sp::Sid("rogue-player-spawner-4"),guestMarker=sp::Sid("rogue-player-spawner-2");
constexpr Id frameId=0x40000;

struct Game {
    native_join::native::Handle owner{0x60000,4};
    Point local{12,3,15},hostStart{12,3,15},buddy{12,3,16.6f},last{};
    std::array<Id,2> list{guestMarker,hostMarker};
    bool preferred{},noMesh{},allBlocked{},badProjection{},busyPool{},missingLocator{},invalidReadback{},namedCheckpoint{};
    unsigned deny{},kicks{},polls{},queries{};
    auto Owner()const{return owner;}
    bool PlayerPoint(Point& result)const{result=local;return sp::Valid(local);}
    bool MarkerPoint(Id id,Point& result)const{result=hostStart;return id==hostMarker&&!missingLocator;}
    bool BuddyPoint(Id group,Point,Point& result)const{
        result=buddy;return preferred&&(group==sp::Boss||group==sp::Sid("player-spawn-points-defense"));
    }
    template<class Match> Id FindMarker(Id,Match match)const{
        for(auto id:list)if(match(id))return id;return 0;
    }
    template<class Match> Id FindCheckpoint(Match match,Point& p)const{
        if(!namedCheckpoint||!match(hostStart))return 0;
        p=hostStart;return hostMarker;
    }
    Id Project(Id,Point sample,Point& floor){
        ++queries;floor=sample;
        if(noMesh)return 0;
        if(badProjection&&queries==1)floor.y+=3;
        if(invalidReadback&&polls==2)floor.x+=.22f;
        return frameId;
    }
    bool Probe(Point,Point floor,sp::Casts& c){
        ++kicks;last=floor;c={100,1,kicks,kicks+50};return !busyPool;
    }
    sp::Clearance Poll(sp::Casts c,Point,Point){
        Check(c.body==kicks&&c.path==kicks+50,"poll the same two clearance queries");
        if(++polls%2)return sp::Clearance::Pending;
        return allBlocked||kicks<=deny?sp::Clearance::Blocked:sp::Clearance::Clear;
    }
};
struct Pair {
    sp::State host,guest;Game hostGame,g;
    sp::Scope hs{14,16,3,true},gs{14,16,3,false};
    sp::Place place{sp::Sid("t2r-assault"),sp::Sid("motel")};
    Id token{},group{};
    void Start(Id mode){
        group=mode;host.Link(hs,8000,0);guest.Link(gs,8000,0);
        token=guest.Open(50,place,mode,guestMarker,g);
        Check(token>1&&guest.Resolve(g)==sp::Wait,"early guest waits on the opening script");
        Check(host.Open(60,place,mode,hostMarker,hostGame)==0&&host.offer,"host publishes and runs stock");
        guest.Link(gs,8100,host.offer);guest.Link(gs,8120,0);guest.Link(gs,8140,host.offer);
    }
    Id Run(){
        const Id marker=guest.Resolve(g);
        if(marker!=hostMarker&&marker!=sp::Boss)return 0;
        for(unsigned i=0;i<100;++i){
            Check(guest.Current(token,place,100+i,g),"live same-seat action");
            const Id answer=guest.PlaceGuest(g);if(answer!=sp::Wait)return answer;
        }
        throw std::runtime_error("unbounded spawn query");
    }
};
inline void Cases(){
    using sp::Sid;
    for(const auto& site:action::sites){
        Pair pair;pair.g.preferred=true;pair.Start(site.group);
        const bool authored=site.group==sp::Boss||site.group==Sid("player-spawn-points-defense");
        const Point expected=authored?pair.g.buddy:sp::SearchPoint(pair.g.hostStart,1);
        Check(pair.Run()==frameId&&sp::Near(expected,pair.g.last,0,0)&&pair.g.kicks==1,"use the mode's authored buddy start or nearby navmesh");
        Check(!pair.guest.Current(pair.token,pair.place,200,pair.g)&&
              !pair.guest.Open(201,pair.place,site.group,guestMarker,pair.g),"duplicate start cannot move the guest");
        Check(!pair.host.request.token,"host never receives a replacement placement");
        Pair occupied;occupied.g.preferred=true;occupied.g.deny=1;occupied.Start(site.group);
        Check(occupied.Run()==frameId&&occupied.g.kicks==2&&sp::Beside(occupied.g.hostStart,occupied.g.last),
              "occupied buddy falls back to nearby clear navmesh");
        Pair invalid;invalid.g.badProjection=true;invalid.Start(site.group);
        Check(invalid.Run()==frameId&&invalid.g.kicks==1&&invalid.g.last.x<invalid.g.hostStart.x,"wrong floor uses the opposite side");
        Pair blocked;blocked.g.allBlocked=true;blocked.Start(site.group);
        Check(!blocked.Run()&&blocked.g.kicks==2*sp::Directions,"no clear landing falls back to stock");
        Pair missing;missing.g.noMesh=true;missing.Start(site.group);
        Check(!missing.Run()&&!missing.g.kicks,"no projected polygon cannot place a player");
    }
    const Id group=action::sites[0].group;
    Pair p;p.Start(group);std::swap(p.g.list[0],p.g.list[1]);Check(p.Run()==frameId,"group order is local");
    Pair absent;absent.Start(group);absent.g.list={guestMarker,9};Check(!absent.Run()&&!absent.g.kicks,"absent host marker");
    Pair unbound;unbound.g.missingLocator=true;unbound.Start(group);
    Check(!unbound.Run()&&!unbound.g.kicks,"a listed spawner without a local locator cannot supply a landing");
    Pair foreign;foreign.Start(group);foreign.guest.offer=sp::Signature(foreign.hs,{11,19},group,hostMarker);
    Check(!foreign.Run(),"marker from another map cannot resolve");
    Pair wrongBoss;wrongBoss.g.local={18,3,15};wrongBoss.Start(sp::Boss);
    Check(!wrongBoss.Run(),"different boss checkpoint cannot place from a network position");
    Pair remoteBoss;remoteBoss.g.local={45,0,11};remoteBoss.g.namedCheckpoint=true;remoteBoss.Start(sp::Boss);
    Check(remoteBoss.Run()==frameId&&sp::Beside(remoteBoss.g.hostStart,remoteBoss.g.last),
          "a different boss opening can resolve the host checkpoint from a local authored player marker");
    const Point origin{0,0,0},hostAt{2,0,0};
    Check(sp::AnchorContact(origin,hostAt,hostAt,.8f)&&!sp::AnchorContact(origin,hostAt,hostAt,.1f)&&
          !sp::AnchorContact(origin,hostAt,origin,.9f)&&!sp::AnchorContact(origin,hostAt,hostAt,NAN),
          "only the host at the clear path endpoint can satisfy an occupied approach sweep");
    Pair moved;moved.Start(sp::Boss);moved.g.local.x+=.7f;
    Check(!moved.guest.Current(moved.token,moved.place,90,moved.g),"never correct a player who already left the checkpoint");
    Pair stale;stale.Start(group);
    Check(!stale.guest.Current(stale.token,stale.place,9000,stale.g),"peer lease expired");
    ++stale.g.owner.generation;Check(!stale.guest.Current(stale.token,stale.place,100,stale.g),"new physical player");
    stale.guest.Link({88,19,1,false},9000,0);Check(!stale.guest.offer&&!stale.guest.request.token,"new session clears the pending start");
    Pair expired;expired.Start(group);expired.guest.expires=900000;
    Check(expired.guest.Current(expired.token,expired.place,600000,expired.g),"the placement outlasts a ten minute load of the host");
    Check(!expired.guest.Current(expired.token,expired.place,expired.guest.request.deadline,expired.g),"bounded wait even with fresh peer");
    Pair full;full.Start(group);full.g.busyPool=true;Check(!full.Run()&&!full.g.polls,"a refused cast never grants clearance");
    Pair fresh;fresh.Start(group);fresh.g.invalidReadback=true;Check(fresh.Run()==frameId&&fresh.g.kicks>1,"revalidate projected point after physics");
    sp::State solo;Game g;Check(!solo.Open(1,{1,2},group,hostMarker,g),"solo keeps retail");
    namespace ej=encounter_join;
    ej::Session sender(ej::Role::Host,14);sender.AdvertiseEncounterSpawn(true);
    ej::BoardState board{};board.known=true;board.encounters=1;
    ej::Message guestHello;guestHello.sender=16;guestHello.receiver=14;guestHello.role=ej::Role::Join;
    auto peerHello=[&](Id now){sender.Receive(guestHello,now,nullptr,[&]{return board;},[](const auto&){});};
    peerHello(100);sender.BeginStart(0,false,board,105);
    sp::State first;const sp::Place place{11,17};
    Check(!first.Sync(sender,true,110)&&!first.Open(115,place,group,hostMarker,g)&&first.offer&&
          !first.Sync(sender,true,120),"host records its stock choice before negotiation without sending it");
    guestHello.encounterSpawn=true;peerHello(125);
    const Id chosen=first.Sync(sender,true,130);
    Check(chosen==first.offer,"host choice becomes available after the addressed capability");
    ej::Message sent;
    sender.Tick(131,true,board,nullptr,[&](const ej::Message& m){if(m.type==ej::Type::Hello)sent=m;},{1,true,chosen});
    auto packet=ej::Encode(sent);
    Check(packet[34]==0x05&&sent.receiver==16&&sent.spawn==chosen,"stock directional and dedicated spawn bits on a real Hello");
    packet[34]|=0x02; // The resources capability may coexist on the same Hello.
    ej::Message combined;Check(ej::Decode(packet,combined)&&combined.encounterSpawn&&combined.directionalMarks,"combined Hello");
    sp::State late;late.Link({14,16,1,false},5100,combined.spawn);
    const auto lateToken=late.Open(140,place,group,guestMarker,g);
    Check(lateToken>1&&late.Current(lateToken,place,141,g)&&late.Resolve(g)==hostMarker,"guest arriving after the host finds its choice");
    packet[34]=0x03;
    Check(ej::Decode(packet,combined)&&combined.directionalMarks&&!combined.encounterSpawn,"a resources-only peer keeps stock");
    sp::State noChoice;noChoice.Link({14,16,1,true},5100,0);noChoice.Open(150,place,group,0,g);
    sp::State fallback;fallback.Link({14,16,1,false},5100,noChoice.offer);
    Check(fallback.Open(155,place,group,guestMarker,g)>1&&!fallback.Resolve(g),"host reports a missing stock selection without a wait");
    ej::Session session(ej::Role::Join,12);session.AdvertiseEncounterSpawn(true);
    ej::Message wire;wire.sender=2;wire.receiver=12;wire.role=ej::Role::Host;wire.directionalMarks=true;
    auto receive=[&]{ej::Message decoded;Check(ej::Decode(ej::Encode(wire),decoded),"compatible Hello");
        session.Receive(decoded,100,nullptr,[]{return ej::BoardState{};},[](const auto&){});};
    receive();Check(!session.SupportsEncounterSpawn()&&session.SupportsDirectionalMarks(),"legacy peer");
    wire.encounterSpawn=true;receive();Check(session.SupportsEncounterSpawn(),"addressed capability");
    wire.receiver=13;receive();Check(!session.SupportsEncounterSpawn(),"wrong boot");
}
inline void Run(const std::filesystem::path& dir,const std::filesystem::path& output){
    Cases();std::filesystem::create_directories(output);
    for(const auto& site:action::sites){
        const std::string name=site.route.manager;
        buddy_tests::Module m(dir/(name+".bin"));
        const auto schema=m.Export(site.route.ownerId);
        vm::Slot slot{};Check(vm::scaling_vm::LocateRule(schema,site.route,slot),"stock entry action");
        const Id original=slot.original;
        auto* fn=reinterpret_cast<const vm::Lambda*>(original);
        const auto first=*reinterpret_cast<const Id*>(fn->code);
        m.Write(static_cast<unsigned>(fn->code-m.Base()),first^1);
        Check(!action::Ensure(schema,site)&&*reinterpret_cast<const Id*>(slot.address)==original,"foreign action keeps stock");
        m.Write(static_cast<unsigned>(fn->code-m.Base()),first);
        Check(action::Ensure(schema,site)&&action::Ensure(schema,site),"install and reselect a verified action");
        fn=reinterpret_cast<const vm::Lambda*>(*reinterpret_cast<const Id*>(slot.address));
        std::ofstream file(output/(name+".bin"),std::ios::binary);
        file.write(reinterpret_cast<const char*>(&fn->count),4);
        file.write(reinterpret_cast<const char*>(fn->code),static_cast<std::streamsize>(8*((fn->size-12)/4)));
        Check(file.good(),"export installed start for VM replay");
    }
    std::cout<<"PASS r294 host-selected encounter starts, local clearance, fallback and session isolation\n";
}
}
