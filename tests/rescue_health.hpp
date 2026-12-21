#pragma once
#include "../src/grapple_rescue_native.hpp"

namespace rescue_health_tests {
namespace g=standalone::grapple_rescue;
namespace gc=standalone::guest_combat;
namespace world=standalone::enemies;
namespace mem=native_join::native;
namespace next=g::successors;
using g::Id;
template<class T> Id At(T& v){return reinterpret_cast<Id>(&v);}
inline void Put(Id at,auto value){std::memcpy(reinterpret_cast<void*>(at),&value,sizeof value);}
inline int& HP(void* p){return *reinterpret_cast<int*>(reinterpret_cast<Id>(p)+0x40);}
inline unsigned sets{};
inline void __fastcall Set(void* p,int n){++sets;HP(p)=n;}
inline void __fastcall Debit(void* p,float n,std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t){
    HP(p)=(std::max)(0,HP(p)-int(n));
}

// Same handles, cached action definitions and controller reads as the health callback.
// A signed saved player has no helper/infected controller on this PC.
inline void Case(bool host,bool owner,unsigned index,std::ostream* decisions){
    namespace getter=standalone::melee_getter;
    std::array<std::array<Id,0x3200/8>,3> bodies{};
    std::array<std::array<Id,64>,3> controllers{};
    std::array<std::array<Id,2>,4> slots{};
    std::array<mem::Handle,2> seats{};
    std::array<Id,0x1200/8> action{};
    std::array<Id,0xf00/8> table{};
    std::array<Id,32> npcTable{},agent{},data{},def{},resource{},left{},right{};
    std::array<Id,12> hp{},other{};
    const auto base=std::exchange(mem::game,At(seats)-0x41227b0);
    const auto& m=g::Moves[index];
    const auto a=At(action);
    const unsigned gen=owner?57885u:71301u;
    const bool victim=!owner;
    gc::activeHost=host;gc::activeGuest=!host;
    const Id scope=host?7:10;
    world::scopeVersion=scope;
    g::Cast c{};
    const mem::Handle live{At(slots[3]),gen,0};
    slots[3][1]=a;Put(a+0x94,gen);
    for(unsigned i=0;i<3;++i){
        const auto b=At(bodies[i]),p=At(controllers[i]);
        const unsigned life=i==2?(host?28756u:31126u):16934+i;
        slots[i][1]=b;c.body[i]=b;
        c.actor[i]={{At(slots[i]),life,0},101ull+i};
        Put(b+0x80,At(slots[i]));Put(b+0x94,life);Put(b+0xc0,c.actor[i].id);
        if(i<2){
            seats[i^unsigned(victim)]=c.actor[i].handle;
            Put(b,mem::game+standalone::tw_player_locator::PlayerVtable);Put(b+0x3108,p);
            Put(p,mem::game+standalone::tw_player_paired::ControllerTable);Put(p+0x118,b);
            if(i==unsigned(victim))Put(p+0x130,live);
        }else{
            Put(b,At(table));Put(At(table)+getter::Slot,mem::game+getter::NpcGetter);
            Put(b+0x1bc8,At(agent));agent[1]=At(data);data[5]=p;Put(p,At(npcTable));
            Put(At(npcTable)+0xe8,mem::game+getter::NpcControllerAction);
            if(owner)Put(p+0x18,live);
            Put(b+0x610,At(hp));other[0]=hp[0]=mem::game+gc::HealthVtable;
            Put(At(hp)+0x4c,100);Put(At(other)+0x4c,100);
        }
    }
    Put(a+0x1108,c.actor[victim?1:0].handle);Put(a+0x1118,c.actor[2].handle);
    def[0]=owner?m.sync:m.victim;def[1]=g::Symbol("buddy-melee-struggle-saves");
    def[13]=At(left);left[4]=m.clips[victim?1:0];right[4]=m.clips[2];if(owner)def[14]=At(right);
    Put(a+0xe90,At(def));Put(a+0xe98,At(resource));Put(a+0xea0,Id{1});
    const g::Attempt id{{{81,host?103ull:73ull,host?73ull:103ull,1},292530222598670ull,
        static_cast<g::Variant>(index%2),host==victim},1};
    const auto receipt=std::make_shared<const g::NativeSync>(g::NativeSync{scope,GetTickCount64()+30000,id,c,
        static_cast<g::Family>(index/2),true,owner?57710u:0u});
    auto& active=owner?g::nativeSync:g::observerSync;
    auto& result=owner?next::sharedReturn:next::signedVictimReturn;
    const auto caller=mem::game+0x426595;
    const auto run=[&](bool held,int before=16,int amount=1,Id offset=0,void* target=nullptr){
        if(!target)target=hp.data();
        const auto count=sets;HP(target)=before;
        SetLastError(732);
        gc::SetHookImplementation(target,amount,nullptr,caller+offset);
        if(held)Check(GetLastError()==732,"rescue guard preserved last error");
        if(decisions){
            const std::array<unsigned,2> row{unsigned(HP(target)),sets-count};
            decisions->write(reinterpret_cast<const char*>(row.data()),sizeof row);
        }
        Check(HP(target)==(held?before:amount)&&sets==count+unsigned(!held),
            held?"verified save reached the stock setter":"unrelated setter was blocked");
    };
    run(false);active.store(receipt);run(false);
    if(owner)result.store(std::make_shared<const next::SharedReturn>(next::SharedReturn{receipt,gen}));
    else next::SignedVictim(receipt,next::ReadAllocation(a));
    Check(result.load()!=nullptr,"verified rescue allocation");
    for(bool enabled:{false,true}){
        if(decisions&&enabled!=standalone::interactions::enabled)continue;
        standalone::interactions::enabled=enabled;
        run(true);run(true,70);run(false,1);run(false,0);run(false,16,0);run(false,16,2);
        run(false,16,1,1);run(false,16,1,0,other.data());
        {world::HealthScope mirror(103);run(false);}
        {gc::ScopedDebit debit(At(hp));run(false);}
        gc::ReactionSource hit{c.body[2],1};auto previous=gc::reactionSource.Set(&hit);
        run(false);gc::reactionSource.Set(previous);
    }
    HP(hp.data())=70;
    auto bullet=[&](float damage){gc::HealthHookImplementation(hp.data(),damage,0,0,0,0,nullptr);};
    bullet(30);Check(HP(hp.data())==40,"first bullet");
    bullet(24);Check(HP(hp.data())==16,"second bullet");
    gc::SetHookImplementation(hp.data(),1,nullptr,caller);
    Check(HP(hp.data())==16,"accepted rescue leaves both wounds intact");
    bullet(30);Check(HP(hp.data())==0,"independent lethal bullet still lands during rescue");
    ++resource[11];run(false);--resource[11];
    ++left[4];run(false);--left[4];
    Put(a+0x1118,c.actor[0].handle);run(false);Put(a+0x1118,c.actor[2].handle);
    Put(a+0x94,gen+1);run(false);Put(a+0x94,gen);
    Put(c.body[2]+0x94,c.actor[2].handle.generation+1);run(false);Put(c.body[2]+0x94,c.actor[2].handle.generation);
    Put(c.body[2]+0x610,At(other));run(false);run(true,16,1,0,other.data());Put(c.body[2]+0x610,At(hp));
    ++world::scopeVersion;run(false);--world::scopeVersion;
    auto expired=*receipt;expired.through=0;
    const auto stale=std::make_shared<const g::NativeSync>(expired);
    const auto priorProof=result.exchange(std::make_shared<const next::SharedReturn>(next::SharedReturn{stale,gen}));
    active.store(stale);run(false);result.store(priorProof);
    auto nextPress=*receipt;++nextPress.id.press;
    active.store(std::make_shared<const g::NativeSync>(nextPress));run(false);
    active.store(receipt);run(true);
    active.store({});run(false);result.store({});
    mem::game=base;
}
inline void Run(std::ostream* decisions=nullptr){
    const auto priorSet=std::exchange(gc::originalSet,&Set);
    const auto priorDebit=std::exchange(gc::originalHealth,&Debit);
    const auto priorGuard=std::exchange(gc::rescueOwnsSet,&g::OwnsHealthSet);
    const bool host=gc::activeHost,guest=gc::activeGuest,enabled=standalone::interactions::enabled;
    const bool worldWas=world::worldActive.exchange(true),practice=native_join::practiceProfile.exchange(false);
    const auto scope=world::scopeVersion.load();
    auto owner=g::nativeSync.exchange({}),observer=g::observerSync.exchange({});
    auto previousShared=next::sharedReturn.exchange({}),solo=next::signedVictimReturn.exchange({});
    for(bool onHost:{true,false})for(bool authority:{true,false})for(unsigned i=0;i<g::Moves.size();++i)
        Case(onHost,authority,i,decisions);
    g::nativeSync.store(owner);g::observerSync.store(observer);next::sharedReturn.store(previousShared);next::signedVictimReturn.store(solo);
    world::scopeVersion=scope;world::worldActive=worldWas;native_join::practiceProfile=practice;
    gc::activeHost=host;gc::activeGuest=guest;standalone::interactions::enabled=enabled;
    gc::originalSet=priorSet;gc::originalHealth=priorDebit;gc::rescueOwnsSet=priorGuard;
    std::puts("PASS r721 rescue health on both routes and seats, six moves, real hits and identity controls");
}
}
