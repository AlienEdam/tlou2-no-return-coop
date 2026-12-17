// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_item_event.hpp"
#include "../src/player_shot_wire.hpp"
#include "owner_equipment.hpp"

#include "../src/coop_revive_outcome_native.hpp"
#include <functional>
#include <map>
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
        Put(0xc0,seat&&registering?Sid("player-2"):Sid("player"));Put(0x5528,seat);Put(0x2ec8,Inv());
        inventory[0]=mem::game+0x2cb9600;
        inventory[1]=Body();
        return h;
    }
    void Retire(){inventory[0]=0;inventory[1]=0;Put(0x2ec8,Address{});}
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
    Address saved=mem::game,savedBase=standalone::gameBase;
    bool tracing=trace::enabled.load();
    mem::Handle seats[2]{};
    Actor local,copy,other;
    Wheel first{},replacement{};
    Wheel* wheel=&first;
    Actor* player=&local;
    Context context{};
    Id stock{},hand{},replica{};
    unsigned deliveries{},units{},draws{},invoked{};
    std::map<Id,unsigned> rewards,copyRewards;
    std::map<std::pair<Address,Id>,unsigned> notices;
    unsigned Notices(Address receiver,Id item)const{
        const auto it=notices.find({receiver,item});
        return it==notices.end()?0:it->second;
    }
    std::function<void(const Packet&)> nested;
    bool owned{},lateFailure{};
    // Choose a simulated call site only between complete scenarios or
    // standalone sends. Suspended and nested calls share one fixed base.
    static void Publisher(Address site){
        standalone::gameBase=reinterpret_cast<Address>(&ItemEventReturn)-site;
    }
    explicit Frame(bool added=true){
        Publisher(added?event::pins::New:event::pins::Existing);
        mem::game=reinterpret_cast<Address>(seats)-0x41227b0;
        seats[0]=local.Bind(0,11);seats[1]=copy.Bind(1,22);
        context.actor=local.Body();
    }
    ~Frame(){standalone::gameBase=savedBase;mem::game=saved;trace::enabled=tracing;}
    static void Deliver(void* router,void* target,void* message){
        auto& f=*static_cast<Frame*>(router);
        auto& p=*static_cast<Packet*>(message);
        Require(!target&&p.receiver&&p.count==1,"forwarded packet and target");
        ++f.deliveries;
        if(p.kind!=event::Given)return;
        ++f.notices[{p.receiver,p.item}];
        if(f.nested){auto script=std::exchange(f.nested,{});script(p);}
        if(p.item==Brick||p.item==Bottle)f.wheel->Select(p.item);
    }
    using Step=std::function<void()>;
    void Send(Address rows,Id id,Step before={},Step after={},Id kind=event::Given){
        Packet packet;packet.kind=kind;packet.item=id;packet.receiver=rows;
        packet.before=std::move(before);packet.after=std::move(after);
        SetLastError(137);
        const auto result=event::InventoryAddEntry(rows,reinterpret_cast<Address>(&packet),0x1234,
            reinterpret_cast<Address>(this),0x5678,0xabcdef);
        Require(result==42&&GetLastError()==137,"stock result and last error");
    }
    void Pickup(Id id){
        stock=id;Send(player->Rows(),id);
    }
    bool Grant(Id id,Step before={},Step after={}){
        const auto savedActor=context.actor;
        auto stockCall=[&](const eq::Target& fn,unsigned argc,const Id* args,Id& value){
            Require(context.actor==copy.Body()&&args[0]==id,"grant context and ID");
            if(fn.rva==eq::Has.rva){Require(argc==1,"has arity");value=replica==id;return true;}
            Require(fn.rva==eq::Give.rva&&argc==3&&!args[1]&&!args[2],"stock give arguments");
            ++invoked;
            Send(copy.Rows(),id,[&]{replica=id;++units;if(before)before();},after);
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
        Frame f(added);trace::enabled=tracing;f.owned=owned;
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
            Frame f(added);trace::enabled=tracing;f.owned=owned;
            f.stock=f.first.active=id;f.first.stowed=Sid("pistol");
            const auto change=[&]{
                Require(f.invoked==1&&f.units==1&&f.replica==id,"inside grant after addition");
                switch(scenario){
                case 0:f.stock=f.first.active=0;++f.first.refreshes;break;
                case 1:f.first.Select(Sid("rifle"),true);break;
                case 2:f.first.Select(id,true);break; // independent same-ID request
                case 3:f.Pickup(other);break;
                case 4:f.first.active=f.stock=other;f.seats[1]={};break;
                case 5:
                    f.seats[0]=f.other.Bind(0,88);f.player=&f.other;f.wheel=&f.replacement;
                    f.stock=f.replacement.active=other;f.seats[1]={};break;
                case 6:
                    f.nested=[&](const Packet& p){Require(p.receiver==f.local.Rows()&&p.item==other&&f.Grant(other),"nested script grant");};
                    f.Pickup(other);break;
                case 7:f.Pickup(id);break;
                case 8:
                    f.seats[1]={};f.stock=f.first.active=0;
                    std::async(std::launch::async,[&]{f.Send(f.copy.Rows(),id);}).get();break;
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
            const Id stowed=scenario==1?Sid("rifle"):scenario==2?id:scenario==5?0:Sid("pistol");
            Require(f.wheel->active==active&&f.wheel->stowed==stowed&&f.stock==(scenario==2?id:active)&&
                f.deliveries==unsigned(pickup)&&f.wheel->refreshes==(lost?0u:1u)&&!f.nested,
                "final physical stock, both choices and exact refresh count");
            if(lost){
                f.Pickup(id);
                Require(f.wheel->active==id&&f.wheel->refreshes==1&&f.deliveries==1&&f.stock==id,
                        "physical pickup while copy seat is empty");
                if(scenario==5)Require(f.first.active==id&&!f.first.refreshes,"old wheel untouched");
            }
        }
    }
    Frame f(added);f.owned=owned;trace::enabled=tracing;
    f.replica=Brick;
    Require(f.Grant(Brick)==!owned&&!f.invoked,"already owned skips stock");
    f.lateFailure=true;f.first.active=Brick;
    Require(!f.Grant(Bottle)&&f.replica==Bottle&&f.units==1&&f.first.active==Brick&&!f.deliveries,
            "late failure does not undo a completed addition");
}
inline bool Partner(Address rows,mem::Handle expected){
    const auto owner=event::Owner(rows);
    return owner.partner&&owner.slot==expected.slot&&owner.generation==expected.generation;
}
inline void Lifetime(bool added,bool owned){
    Frame f(added);f.owned=owned;f.first.active=f.stock=Bottle;
    const auto handle=f.seats[1];
    f.local.Put(0xc0,Sid("player-2"));
    Require(Partner(f.copy.Rows(),handle)&&!event::Owner(f.local.Rows()).partner,
            "index zero stays physical even with a partner name");
    f.Grant(Brick,[&]{
        f.other.inventory=f.copy.inventory;
        f.copy.Put(0x2ec8,f.other.Inv());
        Require(Partner(f.other.Rows(),handle)&&!event::Owner(f.copy.Rows()).partner,
                "same generation inventory relocation rejects old rows");
        f.seats[1]={};f.Send(f.other.Rows(),Brick);
        // Move the actor as well, retaining the same slot and generation.
        f.other.body=f.copy.body;f.copy.slot[1]=f.other.Body();
        f.other.inventory[1]=f.other.Body();
        Require(Partner(f.other.Rows(),handle),"relocated owner without a public seat");
        f.copy.slot[1]=0;f.other.Put(0x0c,std::uint8_t{1});f.other.Put(0x94,0u);
        f.Send(f.other.Rows(),Bottle);
        Require(!f.deliveries,"a new addition after retirement stays private");
    });
    Require(f.stock==Bottle&&f.first.active==Bottle&&!f.deliveries&&!f.first.refreshes&&f.replica==Brick,
            "old in-flight and new relocated rows remain private");
    f.other.Retire();
    Require(!event::Owner(f.other.Rows()).partner,"destruction ends ownership");
    f.seats[0]=f.other.Bind(0,88);f.player=&f.other;f.wheel=&f.replacement;f.Pickup(Bottle);
    Require(f.replacement.active==Bottle&&f.deliveries==1,"physical respawn at former copy address");
    f.Send(f.other.Rows(),Brick,[&]{
        f.other.Retire();f.seats[1]=f.other.Bind(1,91);
        f.seats[0]=f.local.Bind(0,93);f.player=&f.local;f.wheel=&f.first;
    });
    Require(f.first.active==Brick&&f.deliveries==2&&f.first.refreshes==1,"old physical addition stays physical on reuse");
    f.Send(f.other.Rows(),Bottle,[&]{
        f.other.Retire();f.seats[0]=f.other.Bind(0,94);f.seats[1]={};
    });
    Require(f.first.active==Brick&&f.deliveries==2,"old copy addition stays private on reuse");
    f.other.Retire();f.other.Bind(1,95,false);f.Send(f.other.Rows(),Bottle);
    Require(f.first.active==Bottle&&f.deliveries==3,"unregistered actor passes through");
    f.other.Retire();f.other.Bind(1,96);
    Frame::Publisher(1);f.Send(f.other.Rows(),Brick);
    Frame::Publisher(added?event::pins::New:event::pins::Existing);
    f.Send(f.other.Rows(),Bottle,{},{},Sid("item-removed"));
    Require(f.first.active==Brick&&f.deliveries==5,"other publishers and event types unaffected");
}
inline void OverlappingMoves(bool added,bool twoCopies,bool highFirst){
    Frame f(added);
    auto& lower=twoCopies?f.other:f.local;
    const auto low=twoCopies?lower.Bind(1,99):f.seats[0],high=f.seats[1];
    using Block=std::array<Id,0x1000/sizeof(Id)>;
    alignas(16) Block blocks[3]{};
    auto address=[&](unsigned i){return reinterpret_cast<Address>(blocks[i].data());};
    auto place=[&](unsigned i,Actor& actor){
        blocks[i][0]=mem::game+0x2cb9600;blocks[i][1]=actor.Body();
        actor.Put(0x2ec8,address(i));
    };
    place(1,lower);place(2,f.copy);
    const auto a=address(0)+16,b=address(1)+16,c=address(2)+16;
    Require(Partner(c,high)&&(twoCopies?Partner(b,low):!event::Owner(b).partner),"original B and C");
    if(twoCopies){
        // An abandoned move changes neither stock object.
        f.Send(b,Brick);f.Send(c,Bottle);
        Require(!f.deliveries&&Partner(b,low)&&Partner(c,high),"occupied copies remain independent");
    }
    f.seats[1]={};
    // Stock adjusts the links to the moved range before the overlapping
    // block copy. Both callbacks must read the original objects, once each.
    auto adjust=[&](unsigned i){
        auto& actor=i==2?f.copy:lower;
        Require(blocks[i][1]==actor.Body(),"read original owner");
        actor.Put(0x2ec8,address(i)-sizeof(Block));
    };
    adjust(highFirst?2:1);adjust(highFirst?1:2);
    std::memmove(blocks,blocks+1,2*sizeof(Block));
    Require(blocks[0][1]==lower.Body()&&blocks[1][1]==f.copy.Body()&&
            (twoCopies?Partner(a,low):!event::Owner(a).partner)&&Partner(b,high)&&!event::Owner(c).partner,
            "A and B have their own recipients without retry or stale source");
    f.Send(a,Bottle);f.Send(b,Brick);
    const auto physical=unsigned(!twoCopies);
    Require(f.Notices(a,Bottle)==physical&&!f.Notices(b,Brick)&&f.deliveries==physical&&
            f.first.refreshes==physical&&f.first.active==(twoCopies?0:Bottle),
            "only a physical occupant broadcasts after either move order");
}
inline void InvalidOwner(bool added){
    Frame f(added);
    auto& copy=f.copy;
    copy.inventory[0]=0;f.Send(copy.Rows(),Brick);
    copy.Bind(1,22);copy.inventory[1]=0;f.Send(copy.Rows(),Brick);
    copy.Bind(1,22);copy.Put(0,Address{});f.Send(copy.Rows(),Brick);
    copy.Bind(1,22);copy.Put(0x2ec8,f.local.Inv());f.Send(copy.Rows(),Brick);
    Require(f.Notices(copy.Rows(),Brick)==4,"unproven owners pass through");
    copy.Bind(1,22);f.Send(copy.Rows(),Bottle);
    copy.inventory=f.local.inventory;f.local.Put(0x2ec8,copy.Inv());
    f.Send(copy.Rows(),Bottle);
    Require(f.Notices(copy.Rows(),Bottle)==1&&f.deliveries==5,"physical arrival at a former copy address");
}

inline void Rewards(bool added,bool owned,bool swapRag){
    Frame f(added);f.owned=owned;f.stock=f.first.active=Bottle;
    constexpr Id currency=Sid("vendor-currency"),parts=Sid("parts"),supplements=Sid("player-upgrade-supplements");
    constexpr Id rag=Sid("rag");
    const std::map<Id,unsigned> payout{{currency,5},{parts,12},{supplements,7},{Sid("training-manual"),1},
        {r256_owner_equipment_tests::EllieGun,1},{rag,2},{Sid("recipe-health-kit"),1}};
    const auto physical=f.local.Rows(),copy=f.copy.Rows();
    auto grant=[&](bool local,Id item,unsigned amount){
        // Negative control: reverse just this pair of routing decisions.
        // Keep the actual packets, balances and total notice count unchanged.
        const bool reverse=swapRag&&item==rag;
        auto exchangeOwners=[&]{
            std::swap(f.local.inventory[1],f.copy.inventory[1]);
            f.local.Put(0x2ec8,f.local.inventory[1]==f.local.Body()?f.local.Inv():f.copy.Inv());
            f.copy.Put(0x2ec8,f.copy.inventory[1]==f.copy.Body()?f.copy.Inv():f.local.Inv());
        };
        if(reverse)exchangeOwners();
        f.Send(local?physical:copy,item,[&]{(local?f.rewards:f.copyRewards)[item]+=amount;});
        if(reverse)exchangeOwners();
    };
    f.nested=[&](const Packet& notice){
        Require(notice.receiver==physical&&notice.item==currency,"only physical currency starts nested rewards");
        for(auto [item,amount]:payout)if(item!=currency)grant(true,item,amount);
    };
    Require(f.Grant(Brick,[&]{
        grant(true,currency,payout.at(currency));
        for(auto [item,amount]:payout)grant(false,item,amount);
    }),"nested physical chest payout");
    Require(!f.nested&&f.rewards==payout&&f.copyRewards==payout&&f.deliveries==payout.size()&&
            f.first.active==Bottle&&f.stock==Bottle&&!f.first.refreshes&&f.replica==Brick&&f.units==1,
            "both balances, one copy grant and the original physical wheel");
    bool physicalOnly=true;
    for(const auto& reward:payout){
        const auto item=reward.first;
        const auto localCount=f.Notices(physical,item),copyCount=f.Notices(copy,item);
        Require(localCount+copyCount==1,"one notice per ID even in the swapped control");
        if(!swapRag||item!=rag)Require(localCount==1&&!copyCount,"each physical reward is delivered once");
        else Require(!localCount&&copyCount==1,"negative control reached the listener from the wrong inventory");
        physicalOnly=physicalOnly&&localCount==1&&!copyCount;
    }
    Require(physicalOnly==!swapRag,"sender check rejects the swapped reward despite equal totals");
}

inline void CombinedEdits(bool added,bool owned,bool tracing){
    constexpr Id pistol=Sid("pistol"),rifle=Sid("rifle"),rag=Sid("rag");
    // A leaked announcement would take the active slot and clear the
    // stowed throwable. The unrelated pickup must change only its quantity.
    for(Id id:{Brick,Bottle})for(bool before:{false,true}){
        Frame f(added);trace::enabled=tracing;f.owned=owned;
        f.first={pistol,id,0};f.stock=id;
        const auto local=f.local.Rows(),copy=f.copy.Rows();
        const auto pickup=[&]{f.Send(local,rag,[&]{f.rewards[rag]+=2;});};
        const auto check=[&](bool picked){
            Require(f.first.active==pistol&&f.first.stowed==id&&!f.first.refreshes&&
                    f.stock==id&&f.replica==id&&f.units==1&&f.rewards[rag]==(picked?2u:0u)&&
                    f.deliveries==unsigned(picked)&&f.Notices(local,rag)==unsigned(picked)&&
                    !f.Notices(copy,id),"unrelated pickup cannot hide copy displacement");
        };
        Require(f.Grant(id,[&]{check(false);if(before)pickup();check(before);},
                           [&]{check(before);if(!before)pickup();check(true);}),"displacement during pickup");
        check(true);
        f.Send(local,id);
        Require(f.first.active==id&&!f.first.stowed&&f.first.refreshes==1&&f.Notices(local,id)==1,
                "positive control actually displaces both selections");
    }
    for(Id id:{Brick,Bottle})for(bool before:{false,true})for(bool lastThrow:{false,true}){
        Frame f(added);trace::enabled=tracing;f.owned=owned;
        f.first={id,pistol,0};f.stock=id;
        const auto local=f.local.Rows(),copy=f.copy.Rows();
        const auto check=[&](bool edited){
            const bool pickup=edited&&!lastThrow;
            const Id stowed=edited?(lastThrow?rifle:id):pistol;
            Require(f.first.active==(edited?0:id)&&f.first.stowed==stowed&&
                    f.stock==(edited&&lastThrow?0:id)&&f.replica==id&&f.units==1&&
                    f.first.refreshes==(edited?(lastThrow?2u:1u):0u)&&
                    f.deliveries==unsigned(pickup)&&f.Notices(local,rag)==unsigned(pickup)&&
                    !f.Notices(copy,id)&&!f.Notices(copy,rag)&&f.rewards[rag]==(pickup?2u:0u),
                    "both choices, throwable quantities, ingredient quantity, sender and refresh count");
        };
        const auto edit=[&]{
            if(lastThrow){
                f.stock=f.first.active=0;++f.first.refreshes;
                f.first.Select(rifle,true);
            }else{
                f.first.Select(id,true); // displace the active slot without consuming its item
                f.Send(local,rag,[&]{f.rewards[rag]+=2;});
            }
        };
        Require(f.Grant(id,[&]{check(false);if(before)edit();check(before);},
                           [&]{check(before);if(!before)edit();check(true);}),"combined edits inside the grant");
        check(true);
    }
}

// One stock addition is paused on each fiber. Resume either one first.
struct Interleaved {
    Frame& f;
    void* mainFiber{};
    bool finished{};
    static void WINAPI Local(void* opaque){
        auto& t=*static_cast<Interleaved*>(opaque);
        t.f.Send(t.f.local.Rows(),Bottle,[&]{
            t.f.stock=Bottle;SwitchToFiber(t.mainFiber);
        });
        t.finished=true;
        SwitchToFiber(t.mainFiber);
    }
};
enum class Order {CopyFirst,PhysicalFirst,PhysicalWorker};
inline void Overlap(bool added,bool owned,Order order){
    Frame f(added);f.owned=owned;
    const auto base=standalone::gameBase;
    constexpr Id pistol=Sid("pistol");
    f.first.stowed=pistol;
    const bool worker=order==Order::PhysicalWorker,physicalFirst=order!=Order::CopyFirst;
    const bool converted=!worker&&!IsThreadAFiber();
    Interleaved t{f,worker?nullptr:converted?ConvertThreadToFiber(nullptr):GetCurrentFiber()};
    void* second=worker?nullptr:CreateFiber(0,Interleaved::Local,&t);
    Require(worker||(t.mainFiber&&second),"two test fibers");
    const auto check=[&](bool delivered){
        Require(standalone::gameBase==base&&t.finished==delivered&&f.stock==Bottle&&f.replica==Brick&&
            f.units==1&&f.first.active==(delivered?Bottle:0)&&f.first.stowed==pistol&&
            f.first.refreshes==unsigned(delivered)&&f.deliveries==unsigned(delivered)&&
            f.Notices(f.local.Rows(),Bottle)==unsigned(delivered)&&!f.Notices(f.copy.Rows(),Brick),
            "overlap preserves both slots, both stocks, publisher, refresh count and image base");
    };
    Require(f.Grant(Brick,[&]{
        if(worker){
            const auto main=GetCurrentThreadId();
            std::async(std::launch::async,[&]{
                Require(main!=GetCurrentThreadId(),"different physical worker");
                f.Pickup(Bottle);
            }).get();
            t.finished=true;
        }else{
            SwitchToFiber(second);check(false);
            if(physicalFirst)SwitchToFiber(second);
        }
        check(physicalFirst);
    },[&]{check(physicalFirst);}),"grant completed in selected order");
    check(physicalFirst);
    if(!physicalFirst)SwitchToFiber(second);
    if(second)DeleteFiber(second);
    if(converted)Require(ConvertFiberToThread()!=0,"restore test worker");
    check(true);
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
    event::OriginalInventoryAdd=StockAddition;outcome::original=Frame::Deliver;
    {
        Frame f;trace::enabled=true;
        const auto before=trace::Status();trace::enabled=false;f.Grant(Brick);trace::enabled=true;
        Require(!f.deliveries&&trace::Status()==before,"trace override leaves suppression active");
        f.Send(f.copy.Rows(),Bottle);f.seats[1]={};
        Frame::Publisher(event::pins::Existing);f.Send(f.copy.Rows(),Bottle);
        // The nested addition publishes first, after the actor has retired.
        f.Send(f.copy.Rows(),Bottle,[&]{
            f.copy.slot[1]=0;f.copy.Put(0x0c,std::uint8_t{1});f.copy.Put(0x94,0u);
            f.Send(f.copy.Rows(),Bottle);
        });
        const auto status=trace::Status();
        const auto item=std::to_string(Bottle),slot=std::to_string(reinterpret_cast<Address>(f.copy.slot));
        const auto row=[&](unsigned generation,char added){
            return "\\{\"ms\":[0-9]+,\"item\":\""+item+"\",\"partnerSlot\":\""+slot+
                "\",\"generation\":"+std::to_string(generation)+",\"newRow\":"+added+"\\}";
        };
        const std::regex exact("\"suppressedPartnerItems\":\\{\"total\":4,\"contended\":0,\"unlisted\":0,\"byItem\":\\{\""+
            item+"\":4\\},\"recent\":\\["+row(22,'1')+","+row(22,'0')+","+row(0,'0')+","+row(22,'0')+"\\]\\}");
        Require(!f.deliveries&&std::regex_search(status,exact),"ordered suppressed rows before and after retirement");
        std::puts("PASS r553 retired addition reports generation zero before the in-flight generation 22");
    }
    for(bool owned:{false,true})for(bool added:{false,true}){
        for(bool tracing:{false,true}){
            ArchiveAndOrder(owned,added,tracing);
            CombinedEdits(added,owned,tracing);
        }
        Lifetime(added,owned);
        for(bool swap:{false,true})Rewards(added,owned,swap);
        for(auto order:{Order::CopyFirst,Order::PhysicalFirst,Order::PhysicalWorker})Overlap(added,owned,order);
    }
    for(bool added:{false,true}){
        InvalidOwner(added);
        for(bool two:{false,true})for(bool highFirst:{false,true})OverlappingMoves(added,two,highFirst);
    }
    Hands();
    outcome::original=nullptr;event::OriginalInventoryAdd=nullptr;
    std::puts("PASS r550 simulated additions preserve five archived starting selections through both grant paths and publishers");
    std::puts("PASS r550 simulated stock ownership, both overlapping move orders, retirement, seat loss, trace override and signed hands on both roles");
    std::puts("PASS r550 simulated grants preserve both wheel slots across combined edits, both fiber orders and a physical worker");
    std::puts("PASS r550 simulated nested rewards require physical senders and reject a swapped notification");
}
}
