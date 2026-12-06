#pragma once
#include <map>
#include "../src/equipment_native.hpp"

namespace equipment_fixture {
namespace eq=standalone::equipment;
constexpr std::uint64_t Molotov=0x2a3164cb4a1c95d9ULL,TommyRifle=0x0ffbe6b3052573baULL;
struct Memory {
    std::map<std::uintptr_t,std::uint64_t> data;
    template<class T> bool operator()(std::uintptr_t at,T& out)const{
        const auto found=data.find(at);if(found==data.end())return false;
        std::memcpy(&out,&found->second,sizeof(out));return true;
    }
};
inline void Readback(){
    constexpr std::uintptr_t base=0x10000000,actor=0x20000,seat=0x28000,component=0x30000,
        weapon=0x40000,link=0x48000,table=0x50000,part=0x60000;
    const native::Handle owner{seat,11};Memory m;
    m.data={{base+0x4194b68,65},{component+0x68,actor},{component+0x90,0},{component+0x98,0},
            {component+0xa8,0},{component+0xb0,0},{component+0x70,link},{component+0x78,19},
            {link+8,weapon},{weapon+0x94,19},{weapon,base+0x2db01a8},{weapon+0x40,table},{table+0x30,2},
            {weapon+0x80,link},{weapon+0x840,TommyRifle},{weapon+0x4b0,part},
            {part,link},{part+8,19},{part+0x10,seat},{part+0x18,11},{seat+8,actor},{actor+0x94,11}};
    auto observe=[&]{return eq::Observe(m,base,owner,actor,component);};
    auto seen=observe();
    Check(seen.valid&&seen.attached&&seen.id==TommyRifle,"retail component, live weapon and attached model belong to Tommy");
    m.data[part+0x10]=seat+64;
    Check(!observe().valid,"another player's render attachment cannot confirm the replica");
    m.data[part+0x10]=seat;m.data[part+8]=18;
    Check(!observe().valid,"retired weapon generation refused");
    m.data[part+8]=19;m.data[weapon+0x4b0]=0;
    seen=observe();Check(seen.valid&&!seen.attached&&seen.id==TommyRifle,"inventory identity without model is not a rendered match");
    m.data[weapon+0x4b0]=part;m.data[weapon+0x840]=Molotov;
    Check(observe().id==Molotov&&observe().attached,"held throwable uses the same per-actor identity");
    m.data[weapon]=base+0x12340;
    Check(observe().id==Molotov&&!observe().propLayout&&!observe().attached,"unknown subclass retains selection without interpreting a foreign part layout");
    m.data[weapon]=base+0x2db01a8;
    m.data[component+0x90]=link;m.data[component+0x98]=19;m.data[component+0xb0]=1;
    Check(observe().switching,"pending retail draw is transient");
    m.data[component+0xb0]=0;m.data[component+0x70]=0;m.data[component+0x78]=0;
    seen=observe();Check(seen.valid&&!seen.switching&&!seen.id,"empty hands are authored explicitly");
    m.data[component+0x70]=link;m.data[component+0x78]=20;
    Check(!observe().valid,"stale current handle cannot publish a holster");
    m.data[component+0x78]=19;m.data[table+0x30]=0;
    Check(!observe().valid,"non-weapon process cannot become equipment");
    m.data[table+0x30]=2;m.data[component+0x68]=actor+64;
    Check(!observe().valid,"component with different owner is refused");
}
struct Actions {
    std::uint64_t localHeld{},localInventory{},replicaHeld{},replicaInventory{};
    bool current=true,art=true,attached=true;
    unsigned grants{},draws{},holsters{};
    bool Current()const{return current;}
    bool Art(std::uint64_t)const{return art;}
    bool Has(std::uint64_t id,bool& present)const{present=id==replicaInventory;return current;}
    bool Give(std::uint64_t id){if(!current)return false;replicaInventory=id;++grants;return true;}
    bool SelectInstant(std::uint64_t id){
        if(!current||(id&&replicaInventory!=id))return false;
        replicaHeld=id;attached=false;
        if(id)++draws;else ++holsters;
        return true;
    }
    bool RepairHand(const eq::Observation& seen){if(!current||seen.id!=replicaHeld)return false;attached=true;return true;}
    eq::Observation Read()const{return {true,false,attached,replicaHeld,0};}
};
inline void Ownership(){
    eq::Model model;model.ticket=7;model.partner=2;model.local=1;model.look=44;
    eq::Presenter host,guest;
    Actions first{Molotov,Molotov,Molotov,Molotov},second{TommyRifle,TommyRifle,TommyRifle,Molotov};
    auto a=[&](std::uint64_t now,eq::Held h){return host.Step(model,h,first.Read(),now,first);};
    auto b=[&](std::uint64_t now,eq::Held h){return guest.Step(model,h,second.Read(),now,second);};
    const eq::Held rifle{true,TommyRifle},bottle{true,Molotov},empty{true,0};
    a(10,rifle);b(10,bottle);
    first.art=false;
    Check(a(110,rifle)==eq::Result::Loading&&!first.grants,"missing Tommy art defers replica inventory");
    Check(b(110,bottle)==eq::Result::Drew&&second.replicaHeld==Molotov,"guest's Ellie equips the owner's throwable");
    first.art=true;a(260,rifle);
    Check(a(1260,rifle)==eq::Result::Granted&&first.replicaInventory==TommyRifle&&!first.draws,"absent Tommy rifle provisioned only on replica after art settles");
    Check(a(2260,rifle)==eq::Result::Drew&&first.replicaHeld==TommyRifle,"host's Tommy equips the owner's rifle");
    Check(a(2300,rifle)!=eq::Result::Matched,"request alone does not confirm visible mesh");
    first.attached=second.attached=true;
    Check(a(2301,rifle)==eq::Result::Matched&&b(2301,bottle)==eq::Result::Matched,"both PCs confirm their independent rendered items");
    Check(first.localHeld==Molotov&&first.localInventory==Molotov&&second.localHeld==TommyRifle&&second.localInventory==TommyRifle,"each local actor retains its own item and inventory");
    const auto calls=first.draws+first.holsters+first.grants;
    Check(a(2350,{false,0})==eq::Result::Idle&&a(2500,{true,0xfeedface})==eq::Result::Idle&&
          first.draws+first.holsters+first.grants==calls,"unknown and unobserved samples cannot change equipment");
    a(2550,empty);first.current=false;
    Check(a(2650,empty)==eq::Result::Blocked&&!first.holsters,"revoked actor cannot receive a pending holster");
    first.current=true;
    Check(a(2700,empty)==eq::Result::Holstered&&a(2701,empty)==eq::Result::Matched&&!first.replicaHeld,"explicit empty holsters only the replica");
    Check(a(3000,{true,eq::HealthKit})==eq::Result::Unsupported,"replica never initiates remote gameplay heal");
    model.ticket=8;first.replicaHeld=TommyRifle;first.attached=false;
    const auto previousChanges=first.draws+first.holsters;
    a(3200,rifle);
    Check(a(3300,rifle)==eq::Result::Reattached&&a(4050,rifle)==eq::Result::Matched&&
          first.draws+first.holsters==previousChanges,"a missing selected prop is repaired without another equipment transition");
    using Port=eq::Parts;
    const Port local{1,2,3,4,5},copy{6,7,8,9,10};
    Check(eq::Distinct(local,copy)&&!eq::Distinct(local,{6,7,3,9,10})&&!eq::Distinct(local,{6,2,8,9,10})&&
          !eq::Distinct(local,{6,7,8,9,5}),"shared inventory, component or attachment table blocks replica writes");
}
inline void Wire(){
    join_flow::Bytes32 key{},wrongKey{};key[0]=1;wrongKey[0]=2;
    Control host,guest,foreign;host.Start(key,false);guest.Start(key,true);foreign.Start(wrongKey,true);
    Presence p;p.scene=Scene::Encounter;p.look=42;p.place={10,20,2};p.body=Sample(1);p.bodyReady=true;
    p.held={true,TommyRifle};p.heldAt=100;
    const auto wire=host.Encode(ControlKind::State,p,100);
    auto corrupted=wire;corrupted[136]^=1;
    ControlMessage message;
    Check(wire.size()==PresenceWireSize&&!guest.Receive(corrupted,900,message)&&!foreign.Receive(wire,900,message)&&
          guest.Receive(wire,900,message)&&message.presence.held==p.held&&!guest.Receive(wire,901,message),
          "equipment identity is signed, session scoped and replay protected");
    auto receive=[&](std::uint64_t now){return guest.Receive(host.Encode(ControlKind::State,p,now),now+1000,message);};
    p.held={true,0};
    Check(receive(101)&&message.presence.held.valid&&!message.presence.held.id,"signed holster distinct from missing sample");
    Check(receive(449)&&message.presence.heldAge==349&&eq::FreshReport(message.presence.heldAge,3,4)&&
          !eq::FreshReport(message.presence.heldAge,3,5),"old sample gets its remaining millisecond on an unrelated receiver clock");
    Check(receive(451)&&!message.presence.held.valid,"stalled owner sampling expires while control heartbeats continue");
    p.held={true,Molotov};p.heldAt=460;p.scene=Scene::Loading;
    Check(receive(460)&&!message.presence.held.valid,"loading cannot send held equipment");
    p.scene=Scene::Encounter;p.place.start=0;
    Check(receive(460)&&!message.presence.held.valid,"unaccepted encounter start cannot send equipment");
    p.scene=Scene::Hub;p.held={true,0xfeedface};
    Check(receive(460)&&!message.presence.held.valid,"unrecognized catalog ID omitted");
    Check(eq::Verify([](const auto& pin){return pin.rva&&pin.length&&pin.fingerprint;})&&
          !eq::Verify([](const auto& pin){return pin.rva!=eq::Give.rva;}),"equipment dispatch refuses a mismatched full VM entry");
}
struct FakeContext {
    std::uintptr_t player=33,saved{};
    bool enterOK=true,leaveOK=true,restoreWrong{},fault{};
    unsigned enters{},leaves{};
    bool Read(std::uintptr_t& out)const{out=player;return true;}
    bool Faulted()const{return fault;}
    void Fault(){fault=true;}
    bool Change(void*,std::uintptr_t actor,bool enter){
        if(enter){++enters;saved=player;player=actor;return enterOK;}
        ++leaves;if(leaveOK)player=restoreWrong?77:saved;return leaveOK;
    }
};
inline void ContextRestore(){
    FakeContext ctx;
    Check(eq::InScope(ctx,44,[&]{return ctx.player==44;})&&ctx.player==33,"pre-existing non-primary VM actor restored after successful equip");
    Check(!eq::InScope(ctx,44,[]{return false;})&&ctx.player==33&&!ctx.fault,"failed inventory call restores original VM actor");
    ctx.enterOK=false;
    Check(!eq::InScope(ctx,44,[]{return true;})&&ctx.player==33&&!ctx.fault&&ctx.leaves==3,"partially entered VM scope is unwound");
    ctx.enterOK=true;ctx.restoreWrong=true;
    Check(!eq::InScope(ctx,44,[]{return true;})&&ctx.fault,"wrong post-leave player latches equipment off");
    const auto count=ctx.enters;
    Check(!eq::InScope(ctx,44,[]{return true;})&&ctx.enters==count,"latched equipment cannot enter another actor's inventory");
    FakeContext refused;refused.leaveOK=false;
    Check(!eq::InScope(refused,44,[]{return true;})&&refused.fault,"native leave failure cancels a successful equipment result");
}
}
inline void EquipmentUnits(){
    equipment_fixture::Readback();equipment_fixture::Ownership();equipment_fixture::Wire();equipment_fixture::ContextRestore();
}
