#pragma once
#include "limb_read_probe.hpp"
#include "enemy_wound_delivery.hpp"
#include "enemy_wound_surface.hpp"
#include "../src/hit_visual_owner.hpp"
#include "../src/hit_visual_emitters.hpp"
#include <fstream>
#include <thread>
#include <future>
#include <iomanip>

namespace r356_tests {
namespace v=standalone::hit_visuals;
namespace w=standalone::enemy_wounds;
namespace s=tests_r262_enemy_wound_surface;
namespace d=r262_enemy_wound_delivery_tests;
using d::Check;
using v::Id;
using Flight=d::Flight;
inline Flight Send(v::Channel& from,Id now){
    Flight packets;from.Send(now,d::Auth,[&](w::Bytes b){packets.emplace_back(b.begin(),b.end());});return packets;
}
inline void Receive(v::Channel& to,const Flight& rows,Id now){
    for(auto it=rows.rbegin();it!=rows.rend();++it)Check(to.Receive(*it,now,d::Verify),"valid authenticated per-hit fragment");
}
inline void Controls(){
    constexpr Id now=1000;
    for(bool host:{false,true})for(auto family:{v::Family::Infected,v::Family::Human}){
        v::Channel tx,rx;auto room=d::Room(host,now);auto peer=d::Room(!host,now);
        tx.Set(room,true,now);rx.Set(peer,true,now);
        v::Key key{w::Scope(room.link),d::A,1,15,host};v::Impact i{27,34,{0,1,0},{0,0,1},{50,30},family,true};
        Check(tx.Queue(key,i,{v::Captured(d::Injury())},now,now)&&!tx.Queue(key,i,{},now,now),"single physical hit sealed");
        const auto a=Send(tx,now);Check(a.size()==2,"stock injury and missing burst");auto bad=a.front();bad.back()^=1;
        Check(!rx.Receive(bad,now,d::Verify),"modified signature rejected");
        Check(rx.Receive(a.back(),now,d::Verify),"first unordered fragment");
        auto noCall=[](auto&,Id)->v::Result{throw std::runtime_error("partial record reached visual");};rx.Drain(now,noCall);
        Receive(rx,Send(tx,now+100),now+100);Receive(rx,a,now+101);
        unsigned issued{},prepared{};bool maskReady=false;
        auto show=[&](const v::Packet& p,Id)->v::Result{
            if(p.part.kind==v::Kind::BurstRequest&&!maskReady){++prepared;return {{v::Decision::Pending,"fixture resource loading"}};}
            ++issued;return v::Isolated(88,[]{return 30.f;},[]{return v::Verdict(v::Decision::Presented);});};
        rx.Drain(now+101,show);Check(issued==1&&prepared==1,"one resource wait cannot block the other channel");
        maskReady=true;rx.Drain(now+103,show);Receive(rx,a,now+104);rx.Drain(now+105,show);
        Check(issued==2,"retry, reordering and duplicate leave one rendering per channel");Receive(tx,Send(rx,now+105),now+106);
        Check(Send(tx,now+220).empty(),"record acknowledgement ended retransmission");
        ++key.damage;Check(tx.Queue(key,i,{v::Captured(d::Injury()),v::Captured(d::Injury(0x891))},now+221,now+221),"distinct hit on same living incarnation");
        auto second=Send(tx,now+221);Receive(rx,second,now+221);unsigned refusals{};
        const auto fail=[&](auto&,Id)->v::Result{++refusals;return {{v::Decision::Refused,"post-call indeterminate"}};};
        rx.Drain(now+222,fail);Receive(rx,second,now+223);rx.Drain(now+224,fail);Check(refusals==3,"indeterminate issues never retried; original siblings retained");
        ++key.damage;++key.generation;Check(tx.Queue(key,i,{},now+230,now+230),"sender new generation fixture");auto life=Send(tx,now+230);
        Check(!rx.Receive(life[0],now+230,d::Verify),"changed original life refused");
        peer.link.run++;rx.Set(peer,true,now+231);Check(!rx.Receive(a[0],now+231,d::Verify),"stale room refused");
        tx.Set(room,false,now+232);++key.damage;Check(!tx.Queue(key,i,{},now+232,now+232),"older peer does not negotiate this path");
    }
    unsigned reads{},draws{};auto changed=v::Isolated(7,[&]{return ++reads==1?70.f:69.f;},[&]{++draws;return v::Verdict(v::Decision::Presented);});
    Check(changed.verdict==v::Decision::Refused&&changed.before==70&&changed.after==69&&draws==1,"numeric HP change caught after issue");
    v::QueryOrigins table;v::QueryKey q{};q.bytes[33]=12;table.Submitted(q,203,now);auto other=q;other.bytes[41]=1;
    Check(!table.Take(other,now)&&table.Take(q,now+3)==203&&!table.Take(q,now+4),"stock copied descriptor attribution is exact and single-use");
    table.Submitted(other,7,now);table.Submitted(other,8,now);Check(!table.Take(other,now+5),"ambiguous independent native queries refused");
    std::puts("PASS r356 authenticated per-hit records, independent channels, retries, stale lives and numeric HP isolation");
}
inline void StockBurst(){
    const Id now=GetTickCount64();auto room=d::Room(true,now);auto peer=d::Room(false,now);
    v::channel.Set(room,true,now);v::Channel rx;rx.Set(peer,true,now);
    s::Actor gunner(4,11),npc(6,22);auto shooter=s::Address(gunner.data),victim=s::Address(npc.data);
    const auto who=s::fx::identity::BodyOf(shooter),body=s::fx::identity::BodyOf(victim);
    v::Contact contact{w::Scope(room.link),who,body,71,{1,2,3},0x468,true};
    auto f=d::Spray();s::Emitter emitter(17,f.group);
    const auto ticket=v::owner.Pellet(contact,now,33);Check(ticket!=0,"ordinary collision has physical owner");
    s::fx::Source source{shooter,victim,contact.weapon,0,0,0,false,0,ticket};
    Check(s::fx::LiveParticle(emitter.Handle(17),f.group),"stock burst fixture provides a live returned emitter");
    s::fx::Witness(source,body,f,emitter.Handle(17),now,room.generation);
    const Id trace=0xf356;v::Impact i{71,0,{0,1,0},{0,0,1},{},v::Family::Human,true};
    v::owner.Begin(trace,contact,i,now+1);v::owner.Hit(trace,contact.scope,{199,0,23,22},17,{52,20});
    v::owner.End(trace,now+2);v::owner.Seal(now+44);
    auto flight=Send(v::channel,now+45);Check(flight.size()==1,"stock burst with no shooter wound");Receive(rx,flight,now+45);
    auto decal=s::Wall();s::fx::Source child=source;child.parentOrdinal=1;
    s::fx::Witness(child,body,decal,{},now+46,room.generation);Receive(rx,Send(v::channel,now+47),now+47);
    unsigned bursts{},masks{},decals{};
    rx.Drain(now+48,[&](const v::Packet& p,Id)->v::Result{
        Check(p.impact.weapon==71&&p.impact.joint==33&&p.key.damage==17,"pellet fields attached to measured damage");
        if(p.part.kind==v::Kind::Blood){if(p.key.child){Check(std::get<1>(p.part.stock)==decal,"late world stamp byte-exact");++decals;}
            else{Check(std::get<1>(p.part.stock)==f,"ordinary emitter payload byte-exact");++bursts;}}
        else if(p.part.kind==v::Kind::MaskRequest)++masks;
        return {v::Decision::Presented,body.generation,20,20};});
    Check(bursts==1&&masks==0&&decals==1,"one ordinary burst and exactly its witnessed child decal");
    v::channel.Set({},false,now+49);
    std::puts("PASS r356 ordinary stock burst witness, copied projectile identity, missing mask and exact child lineage");
}
inline void MaskRecipe(){
    namespace fx=v::mask;
    s::Actor model(7,91);const auto actor=s::Address(model.data);auto body=s::fx::identity::BodyOf(actor);
    alignas(16) std::array<std::uint8_t,0x400> info{};
    s::Store(s::Address(info)+0x58,s::fx::Particle{body.entry,body.generation});
    constexpr Id bone=923;const v::MaskPair uv{d::blood::Sid("posU"),std::bit_cast<unsigned>(.375f)};
    std::array<v::MaskPair,4> params{{{fx::Name,v::BulletMask},{fx::Joint,bone},uv,{d::blood::Sid("index"),2}}};
    fx::Entry event{fx::EventType,0,4,params.data()};s::Store(s::Address(info)+0x388,s::Address(event));
    fx::Source found{};Check(fx::ReadEvent(s::Address(info),actor,found)&&found.complete&&found.recipe.count==2,"authored stock skin UV and index captured on verified model");
    auto skin=found.recipe;skin.point={0,.2f,0,1};skin.rotation={0,0,0,1};auto* stable=fx::Build(bone,skin);
    Check(stable&&stable->pairs[2]==uv&&stable==fx::Build(bone,skin),"immutable native event retains the original UV and exact joint");
    v::Packet offer{};offer.key={w::Scope(d::Room(true,1000).link),d::A,1,3,true};offer.seats={103,203};offer.total=1;
    offer.impact={7,bone,{0,.4f,0},{1,0,0},{99,69},v::Family::Human,true};
    offer.part.kind=v::Kind::Skin;offer.part.skin=skin;offer.digest=v::Digest({offer.part});
    v::Packet decoded{};Check(v::Decode(v::Encode(offer),decoded)&&decoded.part.skin==skin,"authored mask codec preserves every UV and index bit");
    params[2].key=0x101;found={};Check(fx::ReadEvent(s::Address(info),actor,found)&&!found.complete,"unsupported authored input cannot become a claimed stock mask");
    Check(!fx::ReadEvent(s::Address(info),actor+8,found),"authored mask attached to another actor refused");
    std::puts("PASS r356 stock actor mask event retains authored UV, index and joint through source, wire and immutable local event");
}
inline void EmitterLifetime(){
    v::Key hit{};hit.damage=19;
    unsigned currentGeneration=7,reads=0;
    const auto live=[&](v::Id slot,unsigned generation,v::Id group){
        ++reads;return slot==27&&group==17&&generation==currentGeneration;
    };
    v::SampleFrame(100,live);
    v::RecordEmitter({hit,3,17,0,27,0,0,7},v::SampleLane::Observer);
    v::SampleFrame(101,live);v::SampleFrame(101,live);
    ++currentGeneration;
    v::SampleFrame(103,live);v::SampleFrame(104,live);
    const auto& observer=v::samples[unsigned(v::SampleLane::Observer)][0];
    Check(reads==2&&observer.next==1&&observer.fourth==0,"lifetime follows initial slot generation across reuse");
    v::SampleFrame(200,live);
    for(unsigned i=0;i<257;++i)v::RecordEmitter({hit,i,18,0,0,11,i,0,"unclassified stock particle"});
    v::SampleFrame(204,live);
    Check(v::laneWrites[0]==257&&v::samples[0][0].ordinal==256&&v::samples[0][0].next==-1&&v::samples[0][0].fourth==0,
        "full scoped lane remains bounded and a skipped frame remains unknown");
    Check(observer.next==1&&v::EmitterStatus().find("\"scoped\":{\"written\":257,\"overwritten\":1")!=std::string::npos,
        "scoped overflow leaves observer records intact and reports loss");
    std::puts("PASS r369 exact-frame emitter lifetime, slot reuse, skipped frame and bounded retention");
}
namespace hook_fixture {
namespace fx=standalone::enemy_wound_surface;
inline ULONGLONG WINAPI Clock(){return 1000;}
inline unsigned calls{};
inline unsigned producerCalls{};
inline std::array<unsigned,4> TestProducer(fx::Ptr){++producerCalls;return {100,200,0,0};}
inline DWORD stockInput{};
inline bool fail{};
inline fx::Particle alternate{};
inline fx::Particle* __fastcall Stock(fx::Ptr,fx::Particle* out,const fx::Frame*,Id,const fx::Particle*,const void*,const char*,unsigned){
    ++calls;stockInput=GetLastError();
    SetLastError(0x563);
    if(fail)return &alternate;
    *out={91,7};
    return out;
}
inline bool Pose(fx::Ptr,fx::Ptr frame,fx::Pose& pose){
    SetLastError(0x999);
    if(!frame)return false;
    pose=*reinterpret_cast<const fx::Pose*>(frame);return true;
}
inline void Run(){
    const auto prior=fx::installed.exchange(1);
    const auto prevClock=fx::candidateClock;fx::candidateClock=Clock;
    const auto prevSpawn=fx::spawn;const auto prevPose=fx::candidatePose;
    const auto prevProducer=fx::candidateProducer;fx::candidateProducer=TestProducer;producerCalls=0;
    fx::spawn=Stock;fx::candidatePose=Pose;
    s::Actor ownerActor(8,991);auto alias=ownerActor.entry;
    const auto invoke=[&](const fx::Pose* pose,bool failure){
        fail=failure;fx::Particle output{};const unsigned before=calls;
        SetLastError(0x234);
        const fx::Particle spawnOwner{s::Address(alias),8};
        auto* returned=fx::SpawnHook(1+fx::Particles,&output,reinterpret_cast<const fx::Frame*>(pose),3781,&spawnOwner,nullptr,nullptr,41);
        const auto error=GetLastError();
        return error==0x563&&stockInput==0x234&&calls==before+1&&returned==(failure?&alternate:&output)
            &&output.slot==(failure?0u:91u);
    };
    fx::Pose closePose{{1,2,3,1},{0,0,0,1}},distantPose{{8,2,3,1},{0,0,0,1}};
    const auto live=[](Id slot,unsigned generation,Id){return slot==91&&generation==7;};
    v::SampleFrame(300,live);
    const auto now=Clock();
    v::OpenWindow(728,11,now,{1,2,3},s::Address(ownerActor.entry),8);
    v::OpenWindow(729,12,now,{1,2,3},s::Address(ownerActor.entry),9);
    v::OpenWindow(730,13,now-200,{1,2,3},0,0);
    v::Key hit{};hit.damage=31;
    v::SignWindow(728,hit);
    fx::Source scoped{};scoped.trace=11;
    auto* prev=fx::Exchange(&scoped);
    const bool inScope=invoke(&closePose,false);
    fx::Exchange(prev);
    bool workerOk{};
    std::thread worker([&]{workerOk=invoke(&closePose,false)&&invoke(&closePose,true)&&invoke(&distantPose,false)&&invoke(nullptr,false);});
    worker.join();
    fx::candidateProducer=prevProducer;
    fx::candidateClock=prevClock;fx::candidatePose=prevPose;fx::spawn=prevSpawn;fx::installed.store(prior);
    Check(inScope&&workerOk,"actual SpawnHook preserves stock return, original output, input and output last-error");
    Check(v::laneWrites[2]==4&&v::laneWrites[0]==258,"hook scope routing, overlap, distance and expired window");
    auto& candidates=v::samples[2];
    Check(candidates[0].key.damage==31&&!candidates[1].key.damage&&candidates[0].attempt==candidates[1].attempt
       &&candidates[0].returnedOut&&candidates[0].world[1]==2&&!candidates[2].returnedOut&&!candidates[2].slot,
       "nearby stock successes and failures remain distinct candidates, including overlapping windows");
    hit.damage=32;v::SignWindow(729,hit);
    v::SampleFrame(301,live);v::SampleFrame(304,live);
    Check(candidates[1].key.damage==32&&candidates[0].frame==300&&candidates[0].next==1&&candidates[2].fourth==0,
       "worker spawns and service samples share the published frame phase");
    Check(std::any_of(v::windows.begin(),v::windows.end(),[](const auto& w){return w.ticket==728&&w.scopedCalls==1;}),
        "hook entries counted even before particle classification");
    const auto status=v::EmitterStatus();
    Check(producerCalls==2&&candidates[0].ownerMatchesVictim==1&&candidates[1].ownerMatchesVictim==0&&
        candidates[0].ownerSlot==s::Address(alias)&&candidates[0].ownerGeneration==8&&
        status.find("\"producerRvas\":[100,200]")!=std::string::npos,"bounded producer witness and per-window owner generation");
    std::puts("PASS r374 nearby particle producer sampled once per call and owner compared per victim life");
    Check(status.find("\"outsideSpawnCalls\":4,\"poseUnreadable\":1,\"nearbyCandidates\":2")!=std::string::npos,
        "signed window separates zero, out-of-range, unreadable and located cases");
    std::puts("PASS r369 real particle hook preserves stock success failure and last error across scoped and nearby worker calls");
}
}
namespace delivery_fixture {
namespace lr=standalone::limb_record;
namespace hc=standalone::hit_candidates;
struct Overlap {
    std::promise<void> start,done;
    unsigned calls{};
    bool completed{};
    void Release(){
        if(++calls!=1)return;
        start.set_value();
        completed=done.get_future().wait_for(std::chrono::seconds(5))==std::future_status::ready;
    }
};
inline thread_local Overlap* pending{};
inline ULONGLONG WINAPI Clock(){
    pending->Release();
    return GetTickCount64();
}
inline void Run(){
    constexpr Id now=18000;
    const auto enabled=lr::enabled.load();
    for(bool seal:{false,true}){
        Flight baseline;
        for(bool record:{false,true}){
            limb_read_tests::CombatMode combatMode(record);
            lr::enabled=record;
            v::Channel tx;v::Owner owner(tx);
            const auto room=d::Room(true,now);tx.Set(room,true,now,!seal);
            v::Body shooter{81,82,83},victim{84,d::A.hostId,86};
            v::Contact src{w::Scope(room.link),shooter,victim,27,{1,2,3},91,true};
            v::Impact impact{27,34,{0,1,0},{0,0,1},{},v::Family::Infected,true};
            const auto ticket=owner.Pellet(src,now);
            owner.Begin(19,src,impact,now);owner.Hit(19,src.scope,d::A,21,{50,30});owner.End(19,now);
            const hc::Recipe recipe{hc::groups[0],37,{0,1,0,1},{0,0,1,0},hc::Owner::Victim};
            if(seal){
                // The first candidate will be refused by the older peer.
                owner.Candidate(owner.CandidateBinding(recipe.group,src.scope,src.point,{},now+35),recipe,now+35);
            }else owner.Seal(now+41);
            const auto before=lr::transit.total.load(),busy=hc::counts[0].refused[hc::Busy].load();
            const auto captured=hc::counts[0].captured.load();
            Overlap overlap;pending=&overlap;
            auto go=overlap.start.get_future();
            bool bound=false,channelFree=false;
            std::thread worker([&]{
                go.wait();
                const auto binding=owner.CandidateBinding(recipe.group,src.scope,src.point,{},now+47);
                bound=ticket&&binding.ticket==ticket&&binding.victim==victim;
                if(bound)owner.Candidate(binding,recipe,now+47);
                channelFree=tx.Enabled(src.scope,now+47);
                overlap.done.set_value();
            });
            const auto prior=std::exchange(lr::deliveryClock,&Clock);
            bool refused=true;
            if(seal)owner.Seal(now+41);
            else{
                const auto result=owner.Stock(19,0,shooter,victim,v::Captured(d::Injury()),now+46);
                refused=result&&!result->waiting&&result->reason&&std::string_view(result->reason)=="late stock component after seal";
            }
            lr::deliveryClock=prior;pending=nullptr;
            const auto clocks=overlap.calls;
            if(!clocks)overlap.Release();
            worker.join();
            Check(refused&&clocks==unsigned(record)&&overlap.completed&&bound&&channelFree&&
                  hc::counts[0].refused[hc::Busy]==busy&&hc::counts[0].captured==captured+1,
                  "optional effect binds and queues while the delivery clock is paused after both unlocks");
            lr::Transit row{};
            Check(lr::transit.total==before+record&&(!record||(
                lr::transit.cells[(before+1)%lr::transit.cells.size()].Load(row,before+1)&&
                row.kind==lr::Kind::Refused&&row.serial==21&&row.host==d::A.hostId&&bool(row.child)==seal)),
                "refusal belongs to the sealed hit");
            tx.Set(room,true,now+48,true);owner.Seal(now+48);
            const auto packets=Send(tx,now+49);
            Check(packets.size()==2,"parent and concurrent candidate both sent");
            if(!record)baseline=packets;
            else Check(packets==baseline,"all signed parent and candidate bytes equal");
            std::cout<<"delivery seal "<<seal<<" recorder "<<record<<" clocks "<<clocks<<" busy "
                     <<hc::counts[0].refused[hc::Busy]-busy<<" bytes "<<packets[0].size()+packets[1].size()<<'\n';
        }
    }
    lr::enabled=enabled;
    std::puts("PASS r709 concurrent optional effect survives late stock and seal refusals with both locks free and equal packets");
}
}


inline void Candidates(){
    namespace hc=standalone::hit_candidates;namespace c=s::fx::candidate;
    constexpr Id now=18000;
    const auto saved=hc::settings.exchange(0);
    for(unsigned n=0;n<hc::groups.size();++n){
        Check(!hc::Enabled(n),"clearing the mask disables every candidate group");hc::settings=1u<<n;
        for(unsigned j=0;j<3;++j)Check(hc::Enabled(j)==(j==n),"candidate switches select only their own group");
        hc::settings=0;
    }
    for(bool host:{false,true})for(auto group:hc::groups){
        v::Channel tx,rx;v::Owner owner(tx);
        auto room=d::Room(host,now);auto peer=d::Room(!host,now);tx.Set(room,true,now,true);rx.Set(peer,true,now,true);
        v::Body shooter{81,82,83},victim{84,host?d::A.hostId:d::A.guestId,86};
        v::Contact src{w::Scope(room.link),shooter,victim,27,{1,2,3},91,host};
        v::Impact impact{27,34,{0,1,0},{0,0,1},{},v::Family::Infected,true};
        const auto ticket=owner.Pellet(src,now);
        owner.Begin(19,src,impact,now);owner.Hit(19,src.scope,d::A,21,{50,30});owner.End(19,now);
        const auto bind=owner.CandidateBinding(group,src.scope,src.point,{},now+35);
        Check(bind.ticket==ticket&&bind.victim==victim,"stock spawn joins the physical impact window");
        const hc::Recipe f{group,37,{0,1,0,1},{0,0,1,0},hc::Owner::Victim};
        owner.Seal(now+41);auto main=Send(tx,now+41);owner.Candidate(bind,f,now+47);owner.Seal(now+48);
        auto child=Send(tx,now+48);Check(main.size()==1&&child.size()==1,"late candidate does not delay ordinary signed hit");
        Receive(rx,child,now+49);unsigned rendered=0;
        auto observe=[&](const v::Packet& p,Id)->v::Result{
            if(p.part.kind==v::Kind::Candidate){
                Check(p.part.candidate==f&&p.key.damage==21&&p.key.target==d::A,"exact candidate recipe reached the same victim");++rendered;
            }
            return {{v::Decision::Presented}};
        };
        rx.Drain(now+49,observe);Check(rendered==0,"candidate waits for its signed parent");
        Receive(rx,main,now+50);Receive(rx,child,now+50);rx.Drain(now+51,observe);rx.Drain(now+52,observe);
        Receive(rx,child,now+53);rx.Drain(now+54,observe);Check(!rendered,"stock retains its full local spawn window");
        rx.Drain(now+52+hc::StockWindowMs,observe);Check(rendered==1,"candidate presents once through reordering and retries");
        v::Channel legacy;legacy.Set(peer,true,now);
        Check(!legacy.Receive(child.front(),now+55,d::Verify),"legacy pairing refuses candidate extension");
        src.projectile++;owner.Pellet(src,now+55);
        Check(!owner.CandidateBinding(group,src.scope,src.point,{},now+56).ticket,"overlapping shots cannot borrow the spawn");
        c::Ledger ledger;c::Place p{room.generation,group,37,victim,victim,{{1,2,3,1},{0,0,0,1}},{{0,1,0,1},{0,0,0,1}},true,true,true};
        auto flipped=p.world;for(auto& v:flipped.rotation)v=-v;
        Check(c::Placed(p.world,flipped),"equivalent quaternion sign preserves the submitted rotation");
        flipped.point[1]+=.003f;Check(!c::Placed(p.world,flipped),"misplaced candidate frame refused");
        flipped=p.world;flipped.rotation={0,0,.08715574f,.9961947f};
        Check(!c::Placed(p.world,flipped),"candidate frame with a ten degree turn refused");
        auto stock=ledger.Start(p,now,false);Check(stock.serial&&ledger.Start(p,now,true).pending,"observer waits for in-flight local stock");
        ledger.Finish(stock.serial,{125,4},true);auto moved=p;moved.world.point[0]+=7;
        Check(ledger.Start(moved,now+1,true).covered,"stock first covers relocated victim by its local transform");
        auto replay=ledger.Start(moved,now+2,true);ledger.Finish(replay.serial,{126,5},true);
        auto late=ledger.Start(p,now+3,false);Check(late.covered&&late.slot==126,"network first returns the prior emitter to late stock");
        auto keyed=p;keyed.hit={src.scope,d::A,211,victim.generation,host};
        auto old=ledger.Start(keyed,now+3,false);ledger.Finish(old.serial,{141,6},true);
        auto otherFrame=keyed;otherFrame.local.point[0]+=2;otherFrame.world.point[1]+=3;
        otherFrame.joint++;otherFrame.owner={};
        Check(ledger.Start(otherFrame,now+4,true).covered,"signed stock resource covers a different locally chosen frame");
        auto independent=ledger.Start(keyed,now+4,false);ledger.Finish(independent.serial,{142,7},true);
        ++keyed.hit.damage;auto nextHit=ledger.Start(keyed,now+4,true);
        Check(nextHit.serial&&!nextHit.covered,"a different signed hit at the same point has independent stock coverage");
        ledger.Finish(nextHit.serial,{},false);
        c::Ledger twoPoints;auto firstPoint=twoPoints.Start(p,now,false);twoPoints.Finish(firstPoint.serial,{143,8},true);
        auto secondPoint=p;secondPoint.local.point[1]+=.5f;secondPoint.world.point[1]+=.5f;
        Check(twoPoints.Start(secondPoint,now+20,true).uncertain,"unkeyed stock at another point on the same body cannot cover the shot");
        auto unknown=p;unknown.body={};unknown.located=false;unknown.relative=false;
        c::Ledger unknownStock;auto opaque=unknownStock.Start(unknown,now+4,false);unknownStock.Finish(opaque.serial,{127,5},true);
        Check(unknownStock.Start(p,now+5,true).uncertain,"missing stock geometry fails closed");
        v::Component invalid{};invalid.kind=v::Kind::Candidate;invalid.candidate=f;invalid.candidate.group=0;
        Check(!v::Valid(invalid),"unlisted resource rejected");invalid.candidate=f;invalid.candidate.rotation={};
        Check(!v::Valid(invalid),"invalid candidate rotation rejected");
    }
    // Exercise the stock call boundary with a real handle slot and controlled local frame.
    const Id tick=GetTickCount64();auto room=d::Room(true,tick);v::channel.Set(room,true,tick,true);
    s::Actor gunner(54,106),target(55,d::A.hostId);
    const auto shooter=s::fx::identity::BodyOf(s::Address(gunner.data)),victim=s::fx::identity::BodyOf(s::Address(target.data));
    c::Place attached{};attached.world={{1,2,3,1},{0,0,0,1}};
    attached.located=attached.ownerKnown=attached.liveParent=true;
    c::Binding binding{1,shooter,victim,true};
    const auto localize=[&](auto,auto body,c::Place& place){
        if(body!=victim)return false;
        const s::fx::Pose anchor{{2,2,3,1},{0,1,0,0}};
        place.body=body;place.local=s::fx::Relative(anchor,place.world);place.relative=true;
        return c::Placed(s::fx::World(anchor,place.local),place.world);
    };
    Check(!c::BindFrame(1,attached,binding,false,false,localize),"foreign producer refused");
    binding.atImpact=false;
    Check(!c::BindFrame(1,attached,binding,false,true,localize),"companion-only impact refused");
    binding.atImpact=true;attached.owner=shooter;
    Check(!c::BindFrame(1,attached,binding,false,true,localize),"owned unknown parent refused");
    attached.owner={};attached.liveParent=false;
    Check(!c::BindFrame(1,attached,binding,false,true,localize),"stale transform refused");
    attached.liveParent=true;
    auto named=attached;named.joint=10027636507843692755ULL;
    Check(!c::BindFrame(1,named,binding,false,true,localize)&&named.joint,"unresolved named parent refused");
    named.body=shooter;
    Check(!c::BindFrame(1,named,binding,false,true,localize)&&named.joint,"other named parent refused");
    named.body=victim;
    Check(!c::BindFrame(1,named,binding,false,false,localize)&&named.joint,"foreign named producer refused");
    Check(c::BindFrame(1,named,binding,false,true,localize)&&!named.joint&&named.relative&&named.body==victim,
          "confirmed named impact round-trips in victim root space");
    Check(c::BindFrame(1,attached,binding,false,true,localize)&&attached.relative&&!attached.joint,
          "attached impact captured relative to signed victim");
    std::puts("PASS r387 verified parented impact uses the signed victim frame only at contact");
    v::Contact src{w::Scope(room.link),shooter,victim,74,{1,2,3},819,true};
    const auto ticket=v::owner.Pellet(src,tick);v::Impact impact{74,37,{0,1,0},{0,0,1},{},v::Family::Human,true};
    v::owner.Begin(8136,src,impact,tick);
    s::fx::Source source{s::Address(gunner.data),s::Address(target.data),74,0,0,0,false,8136,ticket};
    for(auto group:hc::groups){
        const unsigned n=hc::Index(group);const auto prior=hc::counts[n].captured.load();
        s::Emitter emitter(17,group);s::fx::Particle out{};
        auto inspect=[&](auto,auto epoch,auto g,auto,auto,bool& supported){
            supported=true;
            return c::Place{epoch,g,37,victim,victim,{{1,2,3,1},{0,0,0,1}},{{0,1,0,1},{0,0,1,0}},true,true,true};
        };
        const auto stock=[&]{out=emitter.Handle(17);return &out;};
        Check(c::OnStock(1,room,tick+1,group,nullptr,nullptr,&out,&source,stock,inspect)==&out&&
            hc::counts[n].captured==prior+1,"stock return and victim owner retained for each candidate");
    }
    {
        const auto group=hc::groups[0];
        const auto refused=hc::counts[0].refused[hc::FrameUnknown].load();
        s::Emitter emitter(17,group);s::fx::Particle out{};
        auto inspect=[&](auto,auto epoch,auto g,auto,auto,bool& supported){
            supported=false;
            c::Place place{};place.epoch=epoch;place.group=g;place.world=attached.world;
            place.located=place.liveParent=place.ownerKnown=true;place.ownerProvided=false;
            return place;
        };
        auto stock=[&]{out=emitter.Handle(17);return &out;};
        Check(c::OnStock(1,room,tick+1,group,nullptr,nullptr,&out,&source,stock,inspect,
                         {s::fx::ImpactSpawnReturn,90})==&out,"refused spray returns the stock emitter");
        const auto json=standalone::hit_spray_refusals::journal.Json();
        Check(hc::counts[0].refused[hc::FrameUnknown]==refused+1&&
            json.find("\"ticket\":"+std::to_string(ticket)+",\"callerRva\":"+std::to_string(s::fx::ImpactSpawnReturn)+
                ",\"stockLine\":90,\"joint\":0,\"liveParent\":true,\"atImpact\":true,\"ownerProvided\":false")!=std::string::npos&&
            json.find("\"bound\":false,\"relative\":false,\"victimLive\":null")!=std::string::npos,
            "spray refusal retains actual caller, impact and null owner at the decision");
        std::puts("PASS r394 refused spray records the frame predicates for the same physical hit");
    }
    v::owner.Hit(8136,src.scope,d::A,8124,{50,30});v::owner.End(8136,tick+1);v::owner.Seal(tick+48);
    auto flight=Send(v::channel,tick+49);Check(flight.size()==4,"three actual stock witnesses accompany one unchanged main record");
    v::channel.Set({},false,tick+50);
    hc::settings=saved;
    std::puts("PASS r384 signed hit candidates preserve owner and frame, refuse ambiguity and cover stock in both orders");
}
inline void Run(){Controls();StockBurst();MaskRecipe();EmitterLifetime();hook_fixture::Run();Candidates();}
// Replay archived timing and transforms with an explicitly empty owner and detached frame.
// The old recording did not identify the native owner or the frame parent.
inline void CandidateArchive(const char* input,const char* output){
    namespace hc=standalone::hit_candidates;std::ifstream in(input);std::ofstream out(output);
    Check(bool(in)&&bool(out),"candidate replay files open");Id serial{},start{};unsigned count{},generation{};bool host{};
    standalone::hits::Scope scope{};standalone::hits::Target target{};
    v::Vec contact{};unsigned cases{};
    while(in>>serial>>host>>scope.hostBoot>>scope.guestBoot>>scope.run>>scope.encounter
            >>target.spawner>>target.occurrence>>target.hostId>>target.guestId>>generation
            >>start>>contact[0]>>contact[1]>>contact[2]>>count){
        struct Event {Id group{},tick{},frame{};v::Vec xyz{};s::fx::Quad rotation{};bool live{};};
        std::vector<Event> events(count);
        for(auto& e:events){in>>e.group>>e.tick>>e.frame;for(auto& n:e.xyz)in>>n;for(auto& n:e.rotation)in>>n;in>>e.live;}
        Check(bool(in),"complete stock events in archive");
        for(auto selected:hc::groups){
            {std::lock_guard lock(v::sampleMutex);v::windows={};for(auto& row:v::samples[unsigned(v::SampleLane::Nearby)])row={};}
            v::Channel tx,rx;v::Owner owner(tx,true);auto room=d::Room(host,start);
            room.link.hostBoot=scope.hostBoot;room.link.joinBoot=scope.guestBoot;room.link.run=scope.run;room.link.encounter=scope.encounter;
            auto peer=room;peer.link.host=!host;
            tx.Set(room,true,start,true);rx.Set(peer,true,start,true);
            v::Body shooter{10,11,12},body{13,host?target.hostId:target.guestId,generation};
            v::Contact source{w::Scope(room.link),shooter,body,33,contact,17,host};
            v::Impact impact{33,0,{0,1,0},{0,0,1},{},v::Family::Infected,true};owner.Pellet(source,start);
            owner.Begin(serial,source,impact,start);owner.Hit(serial,source.scope,target,serial,{50,40});owner.End(serial,start);
            unsigned kept{};std::vector<hc::Recipe> expected;
            for(const auto& e:events){
                v::SampleFrame(e.frame,[](Id,unsigned,Id){return true;});
                if(e.group==selected&&e.live){
                    const auto bind=owner.CandidateBinding(e.group,source.scope,e.xyz,{},e.tick);
                    if(bind.ticket){
                        hc::Recipe f{};f.group=e.group;f.rotation=e.rotation;f.point[3]=1;
                        for(unsigned i=0;i<3;++i)f.point[i]=e.xyz[i]-contact[i];
                        Check(hc::Valid(f),"archive candidate recipe is finite");
                        owner.Candidate(bind,f,e.tick);expected.push_back(f);++kept;
                    }
                }
                v::EmitterSample row{};row.group=e.group;row.world=e.xyz;row.rotation=e.rotation;row.tick=e.tick;row.candidateLive=e.live;
                v::NearbySpawn(row,true,[]{return std::array<unsigned,4>{};});
            }
            owner.Seal(start+160);
            auto flight=Send(tx,start+161);Receive(rx,flight,start+162);Receive(rx,flight,start+163);
            unsigned drawn{};const auto observe=[&](const v::Packet& p,Id)->v::Result{
                if(p.part.kind==v::Kind::Candidate){
                    Check(p.key.damage==serial&&p.key.host==host&&p.key.target==target&&p.key.scope==scope&&p.key.generation==generation,
                        "candidate archive hit preserved");
                    auto recipe=std::find(expected.begin(),expected.end(),p.part.candidate);
                    Check(recipe!=expected.end(),"observed recipe matches the sender's transform");
                    expected.erase(recipe);++drawn;
                }
                return {{v::Decision::Presented}};
            };
            rx.Drain(start+164,observe);rx.Drain(start+165+hc::StockWindowMs,observe);
            Check(expected.empty()&&drawn==kept,"all captured archive candidates delivered once");
            out<<serial<<' '<<host<<' '<<selected<<' '<<kept<<' '<<drawn<<'\n';
        }
        ++cases;
    }
    Check(in.eof()&&cases,"candidate archive parsed to completion");
}
inline v::Component ReadComponent(std::istream& in){
    unsigned kind{};in>>kind;
    if(kind==1){
        d::blood::Fields f{};f.kind=d::blood::Kind::Spray;unsigned effectClass{},noMesh{};
        in>>f.group>>f.material>>f.mesh>>effectClass>>noMesh>>f.amount>>f.scale;f.effectClass=static_cast<std::uint8_t>(effectClass);f.noMesh=static_cast<std::uint8_t>(noMesh);
        for(auto* q:{&f.point,&f.rotation})for(float& x:*q)in>>x;
        return v::Captured(f);
    }
    Check(kind==0,"recorded stock category");d::injury::Fields f{};unsigned severity{};
    in>>f.effect>>f.table>>f.weapon>>f.joint>>f.plan>>f.changedRegions>>severity>>f.secondary>>f.contact;
    f.severity=static_cast<std::uint8_t>(severity);for(auto& n:f.levels)in>>n;
    if(f.contact)for(auto* vec:{&f.point,&f.ray})for(float& n:*vec)in>>n;
    return v::Captured(f);
}
inline void Archive(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);Check(bool(in)&&bool(out),"archive replay files open");
    unsigned index{};while(in>>index){
        v::Channel sender,receiver;v::Owner owner(sender);v::Key key{};v::Impact impact{};
        unsigned family{},num{};Id physical{},shooterId{},now{};unsigned shooterGen{};
        in>>key.scope.hostBoot>>key.scope.guestBoot>>key.scope.run>>key.scope.encounter>>key.target.spawner>>key.target.occurrence
          >>key.target.hostId>>key.target.guestId>>key.host>>key.generation>>key.damage>>physical>>now>>shooterId>>shooterGen
          >>family>>impact.weapon>>impact.joint>>impact.hp.before>>impact.hp.after;
        impact.family=v::Family(family);impact.located=true;v::Vec original{},root{};
        for(float& n:original)in>>n;for(unsigned j=0;j<3;++j){root[j]=std::floor(original[j]);impact.point[j]=original[j]-root[j];}
        for(float& n:impact.ray)in>>n;in>>num;
        auto room=d::Room(key.host,now);room.link.hostBoot=key.scope.hostBoot;room.link.joinBoot=key.scope.guestBoot;
        room.link.run=key.scope.run;room.link.encounter=key.scope.encounter;auto peer=room;peer.link.host=!key.host;peer.generation++;
        sender.Set(room,true,now);receiver.Set(peer,true,now);
        v::Contact c{key.scope,{0x201,shooterId,shooterGen},{0x301,key.host?key.target.hostId:key.target.guestId,key.generation},impact.weapon,original,0x902,key.host};
        const Id ticket=owner.Pellet(c,now);owner.Begin(physical,c,impact,now+1);
        for(unsigned n=0;n<num;++n){auto part=ReadComponent(in);auto kept=owner.Stock(physical,ticket,c.shooter,c.victim,part,now+1);
            Check(kept&&kept->waiting,"stock component accepted for its physical owner");}
        Check(bool(in),"archived fixture has complete numeric fields");
        owner.Hit(physical,key.scope,key.target,key.damage,impact.hp);owner.End(physical,now+2);owner.Seal(now+42);
        auto packets=Send(sender,now+43);auto retry=Send(sender,now+145);Receive(receiver,retry,now+145);Receive(receiver,packets,now+146);
        unsigned issued{};receiver.Drain(now+147,[&](const v::Packet& p,Id)->v::Result{
            Check(p.key==key&&p.impact==impact,"signed hit identity, measured impact and classification survive transport");
            const auto hp=impact.hp.after;
            auto res=v::Isolated(key.generation,[&]{return hp;},[&]{
                auto output=[&]{++issued;return v::Verdict(v::Decision::Presented);};
                return v::RenderComponent(p,[&](const d::blood::Fields& blood){
                    if(p.part.Derived()){
                        Check(blood.group==d::blood::Sid("squib-blood")&&blood.kind==d::blood::Kind::Spray,"fallback dispatch selects the approved flesh burst");
                        const auto direction=s::fx::Rotate(blood.rotation,{0,0,1,0});
                        for(unsigned j=0;j<3;++j)Check(std::abs(blood.point[j]-impact.point[j])<.00001f&&std::abs(direction[j]-impact.ray[j])<.002f,"actual burst frame matches independent measured point and direction");}
                    else Check(blood==std::get<1>(p.part.stock),"selected stock blood dispatch unchanged");
                    return output();
                },[&](const d::injury::Fields& wound){Check(wound==std::get<0>(p.part.stock),"selected injury reached visual apply");return output();},
                [&](const v::Packet& mask){Check(mask.impact==impact&&mask.part.kind==v::Kind::MaskRequest,"mask reaches its actor and measured projection");return output();});});
            out<<std::setprecision(10)<<"{\"index\":"<<index<<",\"ordinal\":"<<p.ordinal<<",\"kind\":"<<unsigned(p.part.kind)
               <<",\"family\":"<<unsigned(p.impact.family)<<",\"serial\":"<<p.key.damage<<",\"weapon\":"<<p.impact.weapon
               <<",\"point\":["<<root[0]+p.impact.point[0]<<','<<root[1]+p.impact.point[1]<<','<<root[2]+p.impact.point[2]
               <<"],\"ray\":["<<p.impact.ray[0]<<','<<p.impact.ray[1]<<','<<p.impact.ray[2]
               <<"],\"hpBefore\":"<<res.before<<",\"hpAfter\":"<<res.after<<",\"fields\":";
            if(p.part.Derived())out<<"null";else std::visit([&](const auto& f){out<<Details(f);},p.part.stock);
            out<<"}\n";return res;});
        Receive(receiver,packets,now+148);receiver.Drain(now+149,[](auto&,Id)->v::Result{throw std::runtime_error("duplicate issued");});
        out<<"{\"index\":"<<index<<",\"issued\":"<<issued<<"}\n";
    }
    Check(in.eof()&&out.good(),"archive replay completed");
}
}
