#pragma once
#include "world_loot_wire.hpp"
#include "equipment_native.hpp"
#include "supply_drop.hpp"
#include "player_throw_native.hpp"
#include "retail_pins.hpp"
#include <set>

namespace standalone::world_resources::native {
namespace ident=r15_audio::identity;
using Ptr=std::uintptr_t;
using Body=ident::Body;
using PickupFn=void(__fastcall*)(Ptr,const void*,Ptr,bool*);
using RetireFn=void(__fastcall*)(Ptr);
using InitFn=Ptr(__fastcall*)(Ptr,Ptr,Ptr);
using OpenFn=void(__fastcall*)(Ptr,const void*,Id,bool);
using PoseFn=native_join::Body*(__fastcall*)(void*,native_join::Body*);
inline constexpr Ptr dataInit=0x884c60,scriptInit=0x87ab80,containerInit=0x88e2e0,openAction=0x88eeb0;
inline constexpr Id openSymbol=0xf84f97b4633670e9ULL;
inline Ptr image{};
inline InitFn stockData{},stockScript{},stockContainer{};
inline PickupFn stockPickup{};
inline RetireFn stockRetire{};
inline OpenFn stockOpen{};
inline PoseFn stockPose{};

enum class Source {Data, Script, Container};
enum class Family {Unknown,World,Child,Enemy,Runtime,Personal};
struct Provenance {
    Family family{};
    Id interaction{},ownerId{};
    Body owner{};
    Key box{},producer{},shared{},fallback{};
    loot::Enemy enemy{};
    unsigned slot{};
    Anchor authored{};
    bool replica{},unregistered{};
};
struct Birth {
    Body body{};
    Source source{};
    Anchor anchor{};
    bool located{};
    Id retryAt{};
    Provenance origin{};
    loot::Contents contents{};
    native_join::Body pose{};
};
struct Binding {Body body{};Key key{},legacy{};Provenance origin{};loot::Contents contents{};native_join::Body pose{};};
struct Input {
    Body actor{};
    bool withMode{};
    std::uint8_t flag{},secondary{};
    Id action{};
};
struct Press {Room room{};Pair peers{};Binding target{};Input input{};Id ticket{};};
inline std::vector<Birth> newborn;
inline std::map<Ptr,Binding> byHandle;
inline std::map<Key,Body> byKey;
inline std::map<Key,Body> applied;
inline std::map<Anchor,std::uint32_t> occurrences;
inline std::map<Id,Press> presses;
inline std::set<Key> toApply;
inline std::size_t seen{};
inline Room boundRoom{};
inline Pair boundPair{};
inline Id lastSweep{};

inline Ptr Component(const Body& body){
    Ptr p=ident::Resolve(body),control{},back{};
    if(!p||!ident::Read(p+0x4a8,control)||!control||ident::Handle(control+0x10)!=body||
       !ident::Read(control,back)||back!=image+0x2c2bbd0)return 0;
    return control;
}
inline bool Opened(Ptr p){std::uint8_t v{};return p&&ident::Read(p+0x734,v)&&v==1;}
inline bool Item(Ptr control,Id& value){
    using Get=Id*(__fastcall*)(Ptr,Id*);
    __try{return control&&reinterpret_cast<Get>(image+0x880410)(control,&value)==&value&&value;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool InitialPoint(Ptr object,std::array<float,3>& point){
    native_join::Body pose{};
    __try{
        if(!stockPose||stockPose(reinterpret_cast<void*>(object+0x100),&pose)!=&pose)return false;
        std::copy_n(pose.v.begin(),3,point.begin());return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool Locate(Birth& b){
    Ptr p=ident::Resolve(b.body),src{},level{};
    if(!p||!ident::Read(p+0x150,src))return false;
    Id name{},map{};
    if(src){
        if(!ident::Read(src+0x58,name)||!ident::Read(src+0x88,level)||
           (level&&!ident::Read(level+0x50,map)))return false;
        if(Named(map)&&b.source!=Source::Container){
            std::array<float,3> placement{};
            if(ident::Read(src,placement))
                b.origin.authored=MakeAnchor(Kind::Pickup,map,Named(name)?name:loot::Domain("unnamed-world-spot"),0,placement);
        }
        if(!Named(name)||!Named(map)){name=map=0;}
    }
    std::array<float,3> point{};
    if(name){
        if(!ident::Read(src,point))return false;
    }else if(!InitialPoint(p,point))return false;
    for(auto v:point)if(!std::isfinite(v)||std::abs(v)>100000.f)return false;
    b.anchor=MakeAnchor(b.source==Source::Container?Kind::Container:Kind::Pickup,map,name,0,
                        point);
    b.located=true;return true;
}
#include "world_loot_native.inl"
// Caller holds the existing resource lock. Status formatting runs on the writer.
inline void Note(inventory_trace::Action action,const Binding& b,int result=0,Id ticket=0){
    using namespace inventory_trace;
    if(!enabled.load(std::memory_order_relaxed))return;
    const auto& room=book.World();
    const auto& key=b.key.Valid()?b.key:b.legacy;
    Resource row{{room.node,room.sub,room.start},action,b.body.id,b.body.generation,b.origin.ownerId,
        key.anchor.level,key.anchor.spawner,key.occurrence,b.contents.item,b.origin.interaction,ticket,
        key.anchor.position,unsigned(b.origin.family),unsigned(key.anchor.kind),b.contents.amount,result,book.Host()};
    RecordResource(GetTickCount64(),row);
}
inline void Align(){
    const auto room=book.World();
    if(room!=boundRoom&&!room.Signs(boundRoom)){
        byHandle.clear();byKey.clear();applied.clear();occurrences.clear();toApply.clear();presses.clear();
        seen=0;
        supply::pending={};
        ResetLoot();
    }
    if(room.Signs(boundRoom))rebindLoot=true;
    boundRoom=room;
    if(book.Peers()!=boundPair){
        presses.clear();supply::pending={};
        if(!book.Host()){seen=0;CancelPendingSpawns();worldWork.clear();}
        boundPair=book.Peers();
        lootCursor=0;rebindLoot=true;nextLootFrame=0;
    }
}
inline void Bind(const Birth& b){
    auto old=byHandle.find(b.body.entry);
    if(old!=byHandle.end()){
        if(old->second.body==b.body)return;
        auto prior=byKey.find(old->second.key);
        if(prior!=byKey.end()&&prior->second==old->second.body)byKey.erase(prior);
    }
    Key key=b.origin.replica?b.origin.shared:Key{b.anchor,++occurrences[b.anchor]};
    Binding binding{b.body,key,key,b.origin,b.contents,b.pose};
    SelectKey(binding);
    byHandle[b.body.entry]=binding;
    Note(inventory_trace::Action::Birth,binding);
    if(b.origin.replica)replicas.push_back(b.body);
    if(binding.key.Valid()){
        byKey[binding.key]=b.body;
        if(book.Done(binding.key))toApply.insert(binding.key);
    }
    if(b.origin.family==Family::World){
        if(book.Host())loot::catalog.Publish({loot::Type::World,b.origin.shared,b.contents,b.pose});
        else if(loot::catalog.Enabled())worldWork.insert(b.origin.shared);
    }
}
inline void Born(Ptr p,Source source){
    Birth birth{ident::BodyOf(p),source};
    if(!birth.body)return;
    // Preserve the spawning position even if the object subsequently falls or moves.
    Locate(birth);
    CaptureContents(p,birth);
    std::lock_guard lock(mutex);
    newborn.push_back(birth);
}
inline Ptr AfterInit(InitFn stock,Source source,Ptr p,Ptr out,Ptr args){
    Birth birth{ident::BodyOf(p),source};
    ReadOrigin(birth,args);
    if(source!=Source::Container){
        Id process=birth.body.id;
        if(!process)ident::Read(p+0xc0,process);
        Id name=birth.anchor.spawner;
        Ptr sourceData{};
        if(!name&&ident::Read(p+0x150,sourceData)&&sourceData)ident::Read(sourceData+0x58,name);
        if(name){
            std::lock_guard lock(mutex);
            if(supply::Claim(name,process))birth.origin.family=Family::Personal;
        }
    }
    const auto result=source==Source::Data?InitWorld(stock,birth,p,out,args):stock(p,out,args);
    const auto error=GetLastError();int status{};
    if(result==out&&ident::Read(out,status)&&!status){
        birth.body=ident::BodyOf(p);
        if(birth.body){
            if(!birth.located)Locate(birth);
            if(source!=Source::Container&&birth.origin.family!=Family::Personal&&birth.anchor.spawner){
                std::lock_guard lock(mutex);
                if(supply::Claim(birth.anchor.spawner,birth.body.id))birth.origin.family=Family::Personal;
            }
            if(source==Source::Data)CaptureContents(p,birth);
            std::lock_guard lock(mutex);
            if(activeRoom&&birth.origin.family==Family::Enemy)PrepareKey(birth);
            newborn.push_back(birth);
        }
    }
    SetLastError(error);return result;
}
inline Ptr __fastcall DataInit(Ptr p,Ptr out,Ptr args){return AfterInit(stockData,Source::Data,p,out,args);}
inline Ptr __fastcall ScriptInit(Ptr p,Ptr out,Ptr args){return AfterInit(stockScript,Source::Script,p,out,args);}
inline Ptr __fastcall ContainerInit(Ptr p,Ptr out,Ptr args){return AfterInit(stockContainer,Source::Container,p,out,args);}

inline void Discover(Ptr pressed=0){
    std::vector<Birth> births;
    Room room;
    {
        std::lock_guard lock(mutex);Align();
        if(!activeRoom||newborn.empty())return;
        room=boundRoom;births.swap(newborn);
    }
    std::vector<Birth> waiting;
    const auto now=GetTickCount64();
    for(auto& b:births){
        const auto p=ident::Resolve(b.body);
        if(!p)continue;
        if(b.retryAt>now&&b.body.entry!=pressed){waiting.push_back(b);continue;}
        b.retryAt=now+500;
        if(!b.located&&!Locate(b)){waiting.push_back(b);continue;}
        if(b.source!=Source::Container&&!b.anchor.spawner){
            if(b.source==Source::Data)ident::Read(p+0x640,b.anchor.item);
            if(!Named(b.anchor.item)&&(!Item(Component(b.body),b.anchor.item)||!Named(b.anchor.item))){waiting.push_back(b);continue;}
        }
        if(!b.anchor.Valid())continue;
        if(b.source!=Source::Container&&!b.contents.Valid()){
            CaptureContents(p,b);
            if(!b.contents.Valid()&&b.source==Source::Script){waiting.push_back(b);continue;}
        }
        std::lock_guard lock(mutex);
        if(!activeRoom||book.World()!=room)continue;
        if(auto existing=byHandle.find(b.body.entry);existing!=byHandle.end()&&existing->second.body==b.body)continue;
        if(auto it=spawnedIds.find(b.body.id);it!=spawnedIds.end()){
            b.origin.family=Family::World;b.origin.shared=it->second;b.origin.replica=true;
            spawningKeys.erase(it->second);spawnedIds.erase(it);
        }
        if(b.source!=Source::Container&&supply::Claim(b.anchor.spawner,b.body.id))b.origin.family=Family::Personal;
        PrepareKey(b);
        Bind(b);
        if(b.source==Source::Container&&Opened(p)){
            const auto key=byHandle.at(b.body.entry).key;
            SaveBox(p,key);book.Opened(key);
        }
    }
    if(!waiting.empty()){
        std::lock_guard lock(mutex);
        if(book.World()==room)newborn.insert(newborn.begin(),waiting.begin(),waiting.end());
    }
}
inline Binding Lookup(Body body){
    auto it=byHandle.find(body.entry);
    return it!=byHandle.end()&&it->second.body==body?it->second:Binding{};
}
inline bool ReadInput(const void* picker,Ptr mode,Input& input){
    input.actor=ident::Handle(reinterpret_cast<Ptr>(picker));
    if(!input.actor||ident::Resolve(input.actor)!=native_join::native::Player(0))return false;
    input.withMode=mode!=0;
    return !mode||(ident::Read(mode+0x10,input.flag)&&ident::Read(mode+0x11,input.secondary)&&ident::Read(mode+0x18,input.action));
}
struct Execution {Ptr body{};bool retired{};};
inline thread_local Execution* collecting{};
inline bool Execute(PickupFn fn,Ptr control,const void* picker,Ptr mode,bool* result,Ptr body){
    Execution x{body};auto* previous=collecting;collecting=&x;
    __try{fn(control,picker,mode,result);}__finally{collecting=previous;}
    return x.retired;
}
inline bool Take(const Binding& target,Ptr control,const void* picker,Ptr mode,bool* result,Ptr body,Id ticket=0){
    auto stock=[&]{return Execute(stockPickup,control,picker,mode,result,body);};
    if(!inventory_trace::Throwable(target.contents.item))return stock();
    return equipment::physical_trace::Around("stock world pickup",stock,
        {target.contents.item,target.body.id,ticket,target.body.generation});
}
// Called only from the game's pickup-success return address in the existing retirement hook.
inline void Retiring(Ptr body){if(collecting&&collecting->body==body)collecting->retired=true;}

inline bool Intercept(Ptr control,const void* picker,Ptr mode,bool* result){
    {
        std::lock_guard lock(mutex);
        if(!book.Enforced())return false;
    }
    const auto body=ident::Handle(control+0x10);
    auto p=ident::Resolve(body);Ptr table{},init{};
    if(!p||!ident::Read(p,table)||!ident::Read(table+0x58,init)||
       (init!=image+dataInit&&init!=image+scriptInit))return false;
    Discover(body.entry);
    Input input;
    const bool physical=ReadInput(picker,mode,input);
    bool personal{};
    Decision decision;Binding target;Room room;
    {
        std::lock_guard lock(mutex);
        if(!book.Enforced())return false;
        if(!activeRoom){if(!book.Sharing())return false;if(result)*result=false;return true;}
        Align();room=boundRoom;target=Lookup(body);
        if(target.origin.family==Family::Personal){
            Note(inventory_trace::Action::Pickup,target,physical?Decision::Stock:Decision::Refuse);
            if(!physical){if(result)*result=false;return true;}
            personal=true;
        }else if((!physical||!target.key.Valid())&&!book.Sharing())return false;
        if(!personal&&physical&&target.key.Valid()&&LootReady(target)&&Component(body)==control){
            decision=book.Begin(target.key);
            if(decision.action==Decision::Wait)
                presses[decision.ticket]={room,book.Peers(),target,input,decision.ticket};
        }
        if(!personal)Note(inventory_trace::Action::Pickup,target,decision.action,decision.ticket);
    }
    if(personal){
        const bool retired=Take(target,control,picker,mode,result,p);
        std::lock_guard lock(mutex);Note(inventory_trace::Action::StockPickup,target,retired);return true;
    }
    if(decision.action==Decision::Collect){
        const auto retired=Take(target,control,picker,mode,result,p);
        std::lock_guard lock(mutex);
        if(book.World()==room||book.World().Signs(room)){
            Note(inventory_trace::Action::StockPickup,target,retired);
            if(retired)applied[target.key]=target.body;
            book.Finish(target.key,0,retired);
        }
    }else if(result)*result=false;
    return true;
}
inline void Deliver(const Press& press){
    const auto p=ident::Resolve(press.target.body);
    const auto control=Component(press.target.body);
    std::uint8_t disabled{1};
    bool retired{};
    if(p&&control&&ident::Resolve(press.input.actor)==native_join::native::Player(0)&&
       ident::Resolve(press.input.actor)&&ident::Read(control+0x45a,disabled)&&!disabled){
        // Retail reads two option bytes and a symbol. Rebuild them in local storage
        // along with a freshly validated actor handle. The caller's stack is gone.
        alignas(16) std::array<std::uint8_t,32> mode{};
        mode[0x10]=press.input.flag;mode[0x11]=press.input.secondary;
        std::memcpy(mode.data()+0x18,&press.input.action,8);
        alignas(16) const std::array<Id,2> handle{press.input.actor.entry,press.input.actor.generation};
        bool stockFlag{};
        retired=Take(press.target,control,handle.data(),press.input.withMode?reinterpret_cast<Ptr>(mode.data()):0,
                     &stockFlag,p,press.ticket);
    }
    std::lock_guard lock(mutex);
    if(press.room==book.World()&&press.peers==book.Peers()){
        Note(inventory_trace::Action::StockPickup,press.target,retired,press.ticket);
        if(retired)applied[press.target.key]=press.target.body;
        book.Finish(press.target.key,press.ticket,retired);
    }
}
inline void __fastcall Opening(Ptr p,const void* actor,Id action,bool immediate){
    bool observe{};
    {std::lock_guard lock(mutex);observe=activeRoom&&book.Enforced();}
    if(!observe||action!=openSymbol){stockOpen(p,actor,action,immediate);return;}
    const auto body=ident::BodyOf(p);
    const bool wasOpen=Opened(p);
    Discover();
    Key key;
    {std::lock_guard lock(mutex);const auto found=Lookup(body);key=found.key;
     Note(inventory_trace::Action::OpenRequest,found,wasOpen);
     if(!book.Host()&&loot::catalog.Enabled()&&key.Valid()&&!wasOpen){
         book.Opened(key);return;
     }}
    OpenStock(p,actor,action,immediate,key);
    const auto error=GetLastError();
    if(!wasOpen&&ident::Resolve(body)==p&&Opened(p)){
        Discover();
        std::lock_guard lock(mutex);
        const auto found=Lookup(body);
        Note(inventory_trace::Action::StockOpen,found,1);
        if(activeRoom&&found.key.Valid())book.Opened(found.key);
    }
    SetLastError(error);
}
inline bool Apply(Binding target){
    auto p=ident::Resolve(target.body);
    if(!p)return true;
    if(target.key.anchor.kind==Kind::Container){
        alignas(16) const std::array<Id,2> emptyActor{};
        if(!OpenShared(target,p,emptyActor.data()))return false;
        return ident::Resolve(target.body)!=p||Opened(p);
    }
    if(!Component(target.body))return false;
    stockRetire(p);
    return true;
}
inline void Frame(Id now){
    Discover();
    CleanupReplicas();
    ReconcileLoot(now);
    std::vector<Press> grants;
    std::vector<Binding> work;
    Room room;
    {
        std::lock_guard lock(mutex);Align();
        if(now-lastSweep>=1500){
            lastSweep=now;
            std::erase_if(newborn,[](const Birth& b){return !ident::Resolve(b.body);});
            std::erase_if(presses,[](const auto& p){return !book.Pending(p.second.target.key,p.first);});
        }
        if(!activeRoom)return;
        room=boundRoom;
        while(auto grant=book.PopGrant()){
            auto it=presses.find(grant->number);
            if(it==presses.end()){book.Finish(grant->key,grant->number,false);continue;}
            grants.push_back(it->second);presses.erase(it);
        }
        const auto& history=book.History();
        while(seen<history.size())toApply.insert(history[seen++]);
        for(auto key:toApply){
            auto it=byKey.find(key);
            if(it!=byKey.end()&&(!applied.contains(key)||applied.at(key)!=it->second))work.push_back({it->second,key});
        }
        toApply.clear();
    }
    for(const auto& press:grants){
        {std::lock_guard lock(mutex);
         if(press.room!=book.World()||press.peers!=book.Peers()||!book.Pending(press.target.key,press.ticket))continue;
         const auto current=Lookup(press.target.body);
         if(!activeRoom||current.key!=press.target.key||!LootReady(current)){
             book.Finish(press.target.key,press.ticket,false);continue;}}
        Deliver(press);
    }
    for(auto& target:work){
        {std::lock_guard lock(mutex);
         if(room!=book.World()||!book.Done(target.key))continue;
         if(!activeRoom){toApply.insert(target.key);continue;}}
        const bool done=Apply(target);
        std::lock_guard lock(mutex);
        if(room!=book.World())continue;
        Note(target.key.anchor.kind==Kind::Container?inventory_trace::Action::Restore:inventory_trace::Action::ObserverRetire,Lookup(target.body),done);
        if(done)applied[target.key]=target.body;
        else toApply.insert(target.key);
    }
}
inline bool Install(Ptr base,PickupFn pickup,RetireFn retire){
    if(!pickup||!retire||!retail::resource::WorldResourcesVerified(base)||!retail::resource::LootVerified(base))return false;
    const auto hook=[&](Ptr at,auto fn,auto& stock){
        return MH_CreateHook(reinterpret_cast<void*>(base+at),reinterpret_cast<void*>(fn),reinterpret_cast<void**>(&stock))==MH_OK;
    };
    if(!hook(dataInit,&DataInit,stockData)||!hook(scriptInit,&ScriptInit,stockScript)||
       !hook(containerInit,&ContainerInit,stockContainer)||!hook(openAction,&Opening,stockOpen)||
       !hook(retail::resource::npcDrop,&NpcDrop,stockDrop)||
       !hook(retail::resource::npcEquipment,&NpcEquipment,stockEquipment)||
       !hook(retail::resource::npcWeapon,&NpcWeapon,stockWeapon))return false;
    stockPose=reinterpret_cast<PoseFn>(base+player_throw_native::ReadPose.rva);
    const auto observe=[&](Ptr call,PoseFn fn){
        return MH_CreateCallHook(reinterpret_cast<void*>(base+call),reinterpret_cast<void*>(stockPose),
                                 reinterpret_cast<void*>(fn))==MH_OK;
    };
    if(!observe(retail::resource::authoredPoseCall,&AuthoredPose)||!observe(retail::resource::spawnPoseCall,&SpawnPose))return false;
    image=base;stockPickup=pickup;stockRetire=retire;return true;
}
}
