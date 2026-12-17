// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_item_event.hpp"
#include "../src/player_shot_wire.hpp"
#include "owner_equipment.hpp"

#include "../src/coop_revive_outcome_native.hpp"
#include <functional>
#include <regex>

namespace standalone {
inline std::uintptr_t gameBase{};
#include "../src/partner_item_router.inl"
}

namespace partner_item_tests {
namespace event=standalone::partner_item;
namespace outcome=standalone::coop_revive_outcome;
namespace trace=standalone::inventory_trace;
namespace eq=standalone::equipment;
namespace mem=native_join::native;
using event::Address;
using event::Id;
using event::Sid;
using trace::Brick;
using trace::Bottle;
using r256_owner_equipment_tests::Require;
extern "C" Address StockAddition(Address,Address,Address,Address,Address,Address);
extern "C" unsigned char ItemEventReturn;
inline std::atomic<Address> constructing{};
inline Address Init(Address inv,Address actor){
    *reinterpret_cast<Address*>(inv+8)=actor;
    return inv;
}
inline Address Destroy(Address inv,Address){return inv;}
inline Address Move(Address inv,Address,Address,Address){return inv;}

struct Actor {
    alignas(16) std::array<unsigned char,0x5530> body{};
    alignas(16) std::array<Id,16> inventory{};
    Address slot[2]{};
    Address Body()const{return reinterpret_cast<Address>(body.data());}
    Address Inv()const{return reinterpret_cast<Address>(inventory.data());}
    Address Rows()const{return Inv()+16;}
    template<class T> void Put(unsigned offset,T value){std::memcpy(body.data()+offset,&value,sizeof(value));}
    mem::Handle Bind(unsigned seat,unsigned generation,bool registering=true){
        slot[1]=Body();
        mem::Handle h{reinterpret_cast<Address>(slot),generation};
        Put(0,mem::game+0x2cfc988);Put(0x80,h.slot);Put(0x94,generation);
        Put(0xc0,seat?Sid("player-2"):Sid("player"));Put(0x5528,seat);Put(0x2ec8,Inv());
        inventory[0]=mem::game+0x2cb9600;
        constructing=registering?Body():0;
        Require(event::Initialize(Inv(),Body())==Inv()&&inventory[1]==Body(),"stock initializer forwarded");
        constructing=0;
        return h;
    }
    void Retire(){Require(event::Destroy(Inv(),1)==Inv(),"stock destructor forwarded");}
    ~Actor(){Retire();}
};

struct Packet {
    Id kind{event::Given};unsigned char gap[32]{};
    Id item{};unsigned reserved{},tag{7};unsigned char rest[0x128-0x38]{};
    short count{1};
    Address receiver{};
    std::function<void()> before,after;
};
static_assert(offsetof(Packet,item)==0x28&&offsetof(Packet,count)==0x128);
struct Context {
    Address actor{};
    bool fault{};
    bool Faulted(){return fault;}
    bool Read(Address& value){value=actor;return true;}
    bool Change(void* state,Address next,bool enter){
        auto& previous=*static_cast<Address*>(state);
        if(enter){previous=actor;actor=next;}else actor=previous;
        return true;
    }
    void Fault(){fault=true;}
};
struct Wheel {
    Id active{},stowed{};
    unsigned refreshes{};
    void Select(Id id,bool second=false){
        auto& chosen=second?stowed:active;
        auto& displaced=second?active:stowed;
        if(displaced==id)displaced=0;
        chosen=id;++refreshes;
    }
};
struct Frame {
    Address saved=mem::game;
    bool tracing=trace::enabled.load();
    mem::Handle seats[2]{};
    Actor local,copy,other;
    Wheel first{},replacement{};
    Wheel* wheel=&first;
    Actor* player=&local;
    Context context{};
    Id stock{},hand{},replica{};
    unsigned deliveries{},units{},draws{},invoked{};
    std::map<Id,unsigned> rewards,notices,copyRewards;
    std::function<void()> nested;
    bool owned{},added=true,lateFailure{};
    Frame(){
        mem::game=reinterpret_cast<Address>(seats)-0x41227b0;
        seats[0]=local.Bind(0,11);seats[1]=copy.Bind(1,22);
        context.actor=local.Body();
    }
    ~Frame(){mem::game=saved;trace::enabled=tracing;}
    static void Deliver(void* router,void* target,void* message){
        auto& f=*static_cast<Frame*>(router);
        auto& p=*static_cast<Packet*>(message);
        Require(!target&&p.receiver&&p.count==1,"forwarded packet and target");
        ++f.deliveries;
        if(p.kind!=event::Given)return;
        ++f.notices[p.item];
        if(f.nested){auto script=std::exchange(f.nested,{});script();}
        if(p.item==Brick||p.item==Bottle)f.wheel->Select(p.item);
    }
    using Step=std::function<void()>;
    void Send(Address rows,Id id,bool fresh,Step before={},Step after={},Id kind=event::Given,bool foreign=false){
        Packet packet;packet.kind=kind;packet.item=id;packet.receiver=rows;
        packet.before=std::move(before);packet.after=std::move(after);
        const auto site=foreign?1:fresh?event::pins::New:event::pins::Existing;
        const auto previous=std::exchange(standalone::gameBase,reinterpret_cast<Address>(&ItemEventReturn)-site);
        SetLastError(137);
        const auto result=event::InventoryAddEntry(rows,reinterpret_cast<Address>(&packet),0x1234,
            reinterpret_cast<Address>(this),0x5678,0xabcdef);
        standalone::gameBase=previous;
        Require(result==42&&GetLastError()==137,"stock result and last error");
    }
    void Pickup(Id id){
        stock=id;Send(player->Rows(),id,added);
    }
    bool Grant(Id id,Step before={},Step after={}){
        const auto savedActor=context.actor;
        auto stockCall=[&](const eq::Target& fn,unsigned argc,const Id* args,Id& value){
            Require(context.actor==copy.Body()&&args[0]==id,"grant context and ID");
            if(fn.rva==eq::Has.rva){Require(argc==1,"has arity");value=replica==id;return true;}
            Require(fn.rva==eq::Give.rva&&argc==3&&!args[1]&&!args[2],"stock give arguments");
            ++invoked;
            Send(copy.Rows(),id,added,[&]{replica=id;++units;if(before)before();},after);
            return !lateFailure;
        };
        const auto current=[&]{return seats[1].slot!=0;};
        const bool ok=owned?eq::Grant<true>(context,copy.Body(),id,current,stockCall):
                            eq::Grant<false>(context,copy.Body(),id,current,stockCall);
        Require(!context.fault&&context.actor==savedActor,"restore outer script context");
        return ok;
    }
    bool Current(){return true;}
    bool Has(Id id,bool& has){has=id==replica;return true;}
    bool Art(Id id){return eq::VisibleModel(id);}
    bool Give(Id id){return Grant(id);}
    bool RepairHand(const eq::Observation&){return false;}
    bool SelectInstant(Id id){if(id&&id!=replica)return false;hand=id;if(id)++draws;return true;}
    eq::Observation Observe()const{return {true,false,true,hand,hand?copy.Inv():0};}
};
extern "C" void BeforeItemPublication(Address rows,Packet* packet,Address third,Frame* frame,Address fifth,Address sixth){
    Require(packet->receiver==rows&&third==0x1234&&frame&&fifth==0x5678&&sixth==0xabcdef&&GetLastError()==137,
            "all six stock arguments and incoming error");
    if(packet->before)packet->before();
    SetLastError(137);
}
extern "C" Address AfterItemPublication(Packet* packet){
    Require(GetLastError()==137,"router preserves error");
    if(packet->after)packet->after();
    SetLastError(137);return 42;
}

struct Sample {unsigned tick,actor,itemLife;Id owned,given;};
inline constexpr Sample samples[]{
    {98447843,205351,0,0,Bottle},
    {100193484,158585,158597,Bottle,Brick},
    {100290609,185667,185679,Bottle,Brick},
    {66758437,201194,201210,Brick,Bottle},
    {66855546,228817,228833,Brick,Bottle}
};
inline void ArchiveAndOrder(bool owned,bool added,bool tracing){
    for(auto c:samples){
        Frame f;trace::enabled=tracing;f.owned=owned;f.added=added;
        f.seats[0]=f.local.Bind(0,c.actor);
        f.stock=f.first.active=c.owned;
        Require(f.Grant(c.given)&&f.first.active==c.owned&&f.stock==c.owned&&!f.deliveries&&
            !f.first.refreshes&&f.units==1&&f.replica==c.given,"archived stock and wheel");
        f.Pickup(c.given);
        Require(f.deliveries==1&&f.first.refreshes==1&&f.first.active==c.given,"positive listener control");
    }
    for(Id id:{Brick,Bottle})for(bool before:{false,true}){
        const Id other=id==Brick?Bottle:Brick;
        for(unsigned scenario=0;scenario<9;++scenario){
            Frame f;trace::enabled=tracing;f.owned=owned;f.added=added;
            f.stock=f.first.active=id;f.first.stowed=Sid("pistol");
            const auto change=[&]{
                Require(f.invoked==1&&f.units==1&&f.replica==id,"inside grant after addition");
                switch(scenario){
                case 0:f.stock=f.first.active=0;++f.first.refreshes;break;
                case 1:f.first.Select(other,true);break;
                case 2:f.first.Select(id,true);break; // independent same-ID request
                case 3:f.first.Select(id,true);f.Pickup(other);break;
                case 4:f.first.active=f.stock=other;f.seats[1]={};break;
                case 5:
                    f.seats[0]=f.other.Bind(0,88);f.player=&f.other;f.wheel=&f.replacement;
                    f.stock=f.replacement.active=other;f.seats[1]={};break;
                case 6:
                    f.nested=[&]{Require(f.Grant(other),"nested script grant");};
                    f.Pickup(other);break;
                case 7:f.Pickup(id);break;
                case 8:
                    f.seats[1]={};f.stock=f.first.active=0;
                    std::async(std::launch::async,[&]{f.Send(f.copy.Rows(),id,added);}).get();break;
                }
            };
            Frame::Step empty,edit=change;
            const bool result=f.Grant(id,before?edit:empty,before?empty:edit);
            const bool lost=scenario==4||scenario==5||scenario==8;
            // The nested grant replaces the copy's single throwable. Only the
            // inventory caller rechecks possession of the original item.
            const bool replaced=scenario==6;
            const bool expected=owned?(!lost&&!replaced):true;
            Require(result==expected&&f.units==(replaced?2u:1u)&&f.replica==(replaced?other:id),
                    "grant readback and retained copy item");
            const bool pickup=scenario==3||scenario==6||scenario==7;
            const Id active=scenario==0||scenario==2||scenario==8?0:scenario==1||scenario==7?id:other;
            const Id stowed=scenario==1?other:scenario==2||scenario==3?id:scenario==5?0:Sid("pistol");
            Require(f.wheel->active==active&&f.wheel->stowed==stowed&&f.stock==(scenario==2?id:active)&&
                f.deliveries==unsigned(pickup)&&f.wheel->refreshes==(lost?0u:scenario==3?2u:1u)&&!f.nested,
                "final physical stock, both choices and exact refresh count");
            if(lost){
                f.Pickup(id);
                Require(f.wheel->active==id&&f.wheel->refreshes==1&&f.deliveries==1&&f.stock==id,
                        "physical pickup while copy seat is empty");
                if(scenario==5)Require(f.first.active==id&&!f.first.refreshes,"old wheel untouched");
            }
        }
    }
    Frame f;f.owned=owned;f.added=added;trace::enabled=tracing;
    f.replica=Brick;
    Require(f.Grant(Brick)==!owned&&!f.invoked,"already owned skips stock");
    f.lateFailure=true;f.first.active=Brick;
    Require(!f.Grant(Bottle)&&f.replica==Bottle&&f.units==1&&f.first.active==Brick&&!f.deliveries,
            "late failure does not undo a completed addition");
}
inline void Lifetime(bool added,bool owned){
    Frame f;f.owned=owned;f.added=added;f.first.active=f.stock=Bottle;
    const auto handle=f.seats[1];
    Require(event::inventories.Owner(f.copy.Rows())==handle&&!event::inventories.Owner(f.local.Rows()).slot,
            "only partner marked even with stale registration for physical");
    f.Grant(Brick,[&]{
        const auto old=f.copy.Inv(),next=f.other.Inv();
        f.other.inventory=f.copy.inventory;
        f.copy.Put(0x2ec8,next);
        Require(event::Move(old,next-old,old,old+0x420)==old&&event::inventories.Owner(f.other.Rows())==handle&&
                !event::inventories.Owner(f.copy.Rows()).slot,"same generation inventory relocation");
        f.seats[1]={};f.Send(f.other.Rows(),Brick,added);
    });
    Require(f.stock==Bottle&&f.first.active==Bottle&&!f.deliveries&&!f.first.refreshes&&f.replica==Brick,
            "old in-flight and new relocated rows remain private");
    f.other.Retire();
    Require(!event::inventories.Owner(f.other.Rows()).slot,"destruction ends mark");
    f.seats[0]=f.other.Bind(0,88);f.player=&f.other;f.wheel=&f.replacement;f.Pickup(Bottle);
    Require(f.replacement.active==Bottle&&f.deliveries==1,"physical respawn at former copy address");
    f.Send(f.other.Rows(),Brick,added,[&]{
        f.other.Retire();f.seats[1]=f.other.Bind(1,91);
        f.seats[0]=f.local.Bind(0,93);f.player=&f.local;f.wheel=&f.first;
    });
    Require(f.first.active==Brick&&f.deliveries==2&&f.first.refreshes==1,"old physical addition stays physical on reuse");
    f.Send(f.other.Rows(),Bottle,added,[&]{
        f.other.Retire();f.seats[0]=f.other.Bind(0,94);f.seats[1]={};
    });
    Require(f.first.active==Brick&&f.deliveries==2,"old copy addition stays private on reuse");
    f.other.Retire();f.other.Bind(1,95,false);f.Send(f.other.Rows(),Bottle,added);
    Require(f.first.active==Bottle&&f.deliveries==3,"unregistered actor passes through");
    f.other.Retire();f.other.Bind(1,96);
    f.Send(f.other.Rows(),Brick,added,{},{},event::Given,true);
    f.Send(f.other.Rows(),Bottle,added,{},{},Sid("item-removed"));
    Require(f.first.active==Brick&&f.deliveries==5,"other publishers and event types unaffected");
}
inline void Rewards(bool added,bool owned){
    Frame f;f.owned=owned;f.added=added;f.stock=f.first.active=Bottle;
    constexpr Id currency=Sid("vendor-currency"),parts=Sid("parts"),supplements=Sid("player-upgrade-supplements");
    const std::map<Id,unsigned> payout{{currency,5},{parts,12},{supplements,7},{Sid("training-manual"),1},
        {r256_owner_equipment_tests::EllieGun,1},{Sid("rag"),2},{Sid("recipe-health-kit"),1}};
    f.nested=[&]{
        for(auto [item,amount]:payout)if(item!=currency)
            f.Send(f.local.Rows(),item,added,[&]{f.rewards[item]+=amount;});
    };
    Require(f.Grant(Brick,[&]{
        f.Send(f.local.Rows(),currency,added,[&]{f.rewards[currency]+=5;});
        for(auto [item,amount]:payout)
            f.Send(f.copy.Rows(),item,added,[&]{f.copyRewards[item]+=amount;});
    }),"nested physical chest payout");
    Require(f.rewards==payout&&f.copyRewards==payout&&f.deliveries==payout.size()&&f.notices.size()==payout.size()&&
        f.first.active==Bottle&&f.stock==Bottle&&!f.first.refreshes&&f.replica==Brick,"both stocks and progression");
    for(auto [item,amount]:payout)Require(f.notices[item]==1&&f.rewards[item]==amount,"one notification per reward");
}
// Start the physical addition on another fiber, finish the older copy
// addition first, then resume the physical publisher on the same worker.
struct Interleaved {
    Frame& f;
    void* mainFiber{};
    bool finished{};
    static void WINAPI Local(void* opaque){
        auto& t=*static_cast<Interleaved*>(opaque);
        t.f.Send(t.f.local.Rows(),Bottle,t.f.added,[&]{
            t.f.stock=Bottle;SwitchToFiber(t.mainFiber);
        });
        t.finished=true;
        SwitchToFiber(t.mainFiber);
    }
};
inline void Overlap(bool added,bool owned){
    Frame f;f.added=added;f.owned=owned;
    const auto base=standalone::gameBase;
    standalone::gameBase=reinterpret_cast<Address>(&ItemEventReturn)-(added?event::pins::New:event::pins::Existing);
    const bool converted=!IsThreadAFiber();
    Interleaved t{f,converted?ConvertThreadToFiber(nullptr):GetCurrentFiber()};
    Require(t.mainFiber!=nullptr,"primary fiber");
    void* second=CreateFiber(0,Interleaved::Local,&t);
    Require(second!=nullptr,"physical fiber");
    Require(f.Grant(Brick,[&]{SwitchToFiber(second);})&&!f.deliveries&&!f.first.active&&!t.finished,
            "older partner grant returns before physical publication");
    SwitchToFiber(second);
    DeleteFiber(second);
    if(converted)Require(ConvertFiberToThread()!=0,"restore test worker");
    standalone::gameBase=base;
    Require(t.finished&&f.stock==Bottle&&f.replica==Brick&&f.first.active==Bottle&&
            f.deliveries==1&&f.first.refreshes==1,"resumed local addition delivered once");
}
inline void Hands(){
    for(bool client:{false,true})for(Id id:{Brick,Bottle}){
        Frame f;f.first.active=f.stock=id==Brick?Bottle:Brick;
        join_flow::Bytes32 key{};key[0]=7;native_join::Control tx,rx;
        tx.Start(key,client);rx.Start(key,!client);
        native_join::Presence p;p.scene=native_join::Scene::Encounter;p.look=42;
        p.bodyReady=true;p.body.v={0,0,0,1,0,0,0,1};
        eq::Presenter presenter;eq::Model m{};m.ticket=1;m.local=f.local.Body();m.partner=f.copy.Body();
        for(unsigned level=0;level<2;++level){
            m.node=10+level;m.sub=20;m.start=2+level;m.generation=22+level;m.inventory=f.copy.Inv();
            f.copy.Retire();f.seats[1]=f.copy.Bind(1,m.generation);f.replica=0;
            p.place={m.node,m.sub,m.start};
            for(unsigned dt=0;dt<2500;dt+=50){
                const Id now=1000+3000*level+dt;
                p.held={true,dt<2000?id:0};p.heldAt=now;
                auto wire=tx.Encode(native_join::ControlKind::State,p,now);native_join::ControlMessage msg;
                Require(rx.Receive(wire,now+10,msg)&&msg.presence.held==p.held,"signed held and release");
                presenter.Step(m,msg.presence.held,f.Observe(),now+10,f,true);
                if(dt==1950)Require(f.replica==id&&f.hand==id&&f.draws==level+1,"matching partner hand");
            }
            Require(!f.hand&&!f.deliveries&&f.units==level+1&&f.first.active==f.stock&&!standalone::player_shots::IsThrownItem(id),
                    "holster without local wheel change or generic projectile");
        }
    }
}
inline void Run(){
    event::init=Init;event::destroy=Destroy;event::moveInventory=Move;event::registeringActor=&constructing;
    event::OriginalInventoryAdd=StockAddition;outcome::original=Frame::Deliver;
    {
        Frame f;trace::enabled=true;
        const auto before=trace::Status();trace::enabled=false;f.Grant(Brick);trace::enabled=true;
        Require(!f.deliveries&&trace::Status()==before,"trace override leaves suppression active");
        f.Send(f.copy.Rows(),Bottle,true);f.seats[1]={};f.Send(f.copy.Rows(),Bottle,false);
        const auto status=trace::Status();
        const auto item=std::to_string(Bottle),slot=std::to_string(reinterpret_cast<Address>(f.copy.slot));
        const auto row=[&](char added){
            return "\\{\"ms\":[0-9]+,\"item\":\""+item+"\",\"partnerSlot\":\""+slot+
                "\",\"generation\":22,\"newRow\":"+added+"\\}";
        };
        const std::regex exact("\"suppressedPartnerItems\":\\{\"total\":2,\"contended\":0,\"unlisted\":0,\"byItem\":\\{\""+
            item+"\":2\\},\"recent\":\\["+row('1')+","+row('0')+"\\]\\}");
        Require(std::regex_search(status,exact),"exact total, per-item count and ordered identities for both sites");
    }
    for(bool owned:{false,true})for(bool added:{false,true}){
        for(bool tracing:{false,true})ArchiveAndOrder(owned,added,tracing);
        Lifetime(added,owned);Rewards(added,owned);Overlap(added,owned);
    }
    Hands();
    outcome::original=nullptr;event::OriginalInventoryAdd=nullptr;
    std::puts("PASS r550 both stock item publishers preserve five archived wheels, local choices, nested events and last throws");
    std::puts("PASS r550 live partner inventory, relocation, travel, lost seats, trace override and signed hands on both roles");
    std::puts("PASS r550 both grant paths retain inventory ownership across publication, reuse and nested physical chest rewards");
}
}
