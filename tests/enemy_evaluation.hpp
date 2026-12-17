#pragma once
#include "../src/enemy_evaluation.hpp"
#include "../src/awareness_script.hpp"

namespace r21_enemy_evaluation_fixture {
namespace e=standalone::r21_enemy_evaluation;
namespace g=standalone::guest_combat;
namespace world=standalone::enemies;
namespace anim=standalone::animation;
namespace mem=native_join::native;

inline void Registry(){
    e::Roster roster;
    const e::Encounter room{4,41,82,2,5};
    const e::Mapping map{81,33,73,3,1};
    const e::Identity enemy{0x19000,0x50000,33,7},host{0x24000,0x52000,e::PlayerId,23},partner{0x35000,0x68000,e::PartnerId,18};
    auto publish=[&](e::Mapping m,e::Id now){return roster.Publish(3,room,m,enemy,host,partner,now,now+500);};
    auto read=[&](e::Id at){return roster.Read(enemy.body,host.body,room.version,at);};
    roster.Begin(room);Check(publish(map,1000),"host roster accepts a paired living hostile and two distinct players");
    const auto a=read(1200);Check(a&&a.enemy==enemy&&a.host==host&&a.partner==partner,"roster returns three exact generations");
    Check(!read(999)&&!read(1421)&&!roster.Read(enemy.body,partner.body,room.version,1200),"expired, future and reversed players retain stock");
    auto other=map;other.guestId++;
    Check(publish(other,1250)&&read(1300).revision!=a.revision,"a remapped peer invalidates the earlier evaluation");
    roster.Forget(3);Check(!read(1300)&&publish(map,1300)&&read(1300).revision!=a.revision,"forget and reacquire cannot reuse a nonexpired evaluation");
    roster.Begin({});roster.Begin(room);Check(publish(map,1320)&&read(1350).epoch!=a.epoch,"retiring and reopening a book revokes old scopes");
    const e::Encounter otherRoom{4,41,83,2,5};roster.Begin(otherRoom);
    Check(!roster.Publish(3,room,map,enemy,host,partner,1350,1400)&&!read(1360),"a former authenticated guest cannot supply a new binding");
}

template<class T> void Store(std::uintptr_t address,const T& value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof(value));}
struct Body {
    alignas(16) std::array<std::uint8_t,0x5300> data{};
    alignas(16) std::array<std::uintptr_t,2> canonical{},seatAlias{},targetAlias{};
    std::uintptr_t address{};e::Id id{};unsigned gen{};
    Body(e::Id name,unsigned generation):address(reinterpret_cast<std::uintptr_t>(data.data())),id(name),gen(generation){
        canonical[1]=seatAlias[1]=targetAlias[1]=address;
        Store(address+0x80,reinterpret_cast<std::uintptr_t>(canonical.data()));Store(address+0x94,gen);Store(address+0xc0,id);
    }
    mem::Handle Seat()const{return {reinterpret_cast<std::uintptr_t>(seatAlias.data()),gen,0};}
    mem::Handle Target()const{return {reinterpret_cast<std::uintptr_t>(targetAlias.data()),gen,0};}
};
struct State {
    Body host{e::PlayerId,7},partner{e::PartnerId,9},npc{33,11},other{77,9};
    mem::Handle target{},nextTarget{};
    e::Id name{e::PlayerId};std::uintptr_t stock{},result{},nestedResult{};
    unsigned calls{},lookups{};bool nest{},retire{},dropHost{},recycle{},recycleHost{},swapSeat{};
    void* mainFiber{};void* otherFiber{};
};
inline State* state{};
inline mem::Handle* __fastcall NativeTarget(void*,mem::Handle* out){*out=state->target;return out;}
inline std::uintptr_t __fastcall NativeLookup(e::Id){++state->lookups;SetLastError(291);return state->stock;}
inline void WINAPI OtherFiber(void*){
    state->nestedResult=e::Lookup(e::PlayerId);SwitchToFiber(state->mainFiber);
}
inline void __fastcall NativeEval(void* body){
    auto& s=*state;++s.calls;
    if(reinterpret_cast<std::uintptr_t>(body)!=s.npc.address){s.nestedResult=e::Lookup(e::PlayerId);return;}
    if(s.nest)e::Evaluate(reinterpret_cast<void*>(s.other.address));
    if(s.otherFiber)SwitchToFiber(s.otherFiber);
    if(s.nextTarget.slot)s.target=s.nextTarget;
    if(s.retire)e::Forget(3);
    if(s.dropHost)g::activeHost=false;
    if(s.recycle)Store(s.partner.address+0x94,s.partner.gen+1);
    if(s.recycleHost)Store(s.host.address+0x94,s.host.gen+1);
    if(s.swapSeat)Store(mem::game+0x41227c0,s.other.Seat());
    s.result=e::Lookup(s.name);
    Check(GetLastError()==291,"a scoped lookup preserves the native return's last error");
    SetLastError(751);
}
inline void NativeBoundary(void(*additional)(State&)=nullptr){
    struct Region {void* memory{VirtualAlloc(nullptr,0x4130000,MEM_RESERVE,PAGE_NOACCESS)};
        ~Region(){if(memory)VirtualFree(memory,0,MEM_RELEASE);}} region;
    const auto base=reinterpret_cast<std::uintptr_t>(region.memory);
    Check(base&&VirtualAlloc(reinterpret_cast<void*>((base+0x41227b0)&~std::uintptr_t(4095)),4096,MEM_COMMIT,PAGE_READWRITE),"fixture commits only the physical seat page");
    auto fixture=std::make_unique<State>();state=fixture.get();auto& s=*state;
    const auto oldBase=mem::game,oldVersion=world::scopeVersion.load();const auto version=oldVersion+1;
    const bool oldHost=g::activeHost.load(),oldWorld=world::worldActive.load(),oldAllowed=native_join::shared.actorAllowed.load();
    const auto lease=anim::publishedBinding.load();
    const auto oldEval=e::originalEvaluate;const auto oldLookup=e::originalLookup;const auto oldTarget=e::readTarget;
    mem::game=base;world::scopeVersion=version;g::activeHost=true;world::worldActive=true;native_join::shared.actorAllowed=true;
    Store(base+0x41227b0,s.host.Seat());Store(base+0x41227c0,s.partner.Seat());
    Store(s.partner.address,base+0x2cfc988);Store(s.partner.address+0x180,e::Id{45});
    anim::Binding b{};b.local=s.host.Seat();b.partner=s.partner.Seat();b.place.start=2;b.look=45;
    anim::publishedBinding.store(std::make_shared<const anim::Lease>(b));
    Check(e::frames.Prepare(),"fixture allocates one fiber-local scope slot");
    e::originalEvaluate=&NativeEval;e::originalLookup=&NativeLookup;e::readTarget=&NativeTarget;
    s.stock=s.host.address;
    nr_enemy::Link link{41,82,2,5,GetTickCount64(),true,true,true};
    nr_enemy::View view{};view.key={2,5,3,81,s.npc.id,1};view.paired=view.alive=view.peerAlive=true;view.peerId=73;
    const nr_enemy::Binding binding{s.npc.address,1,2,3,4,s.npc.id,50,s.npc.gen};
    const auto publish=[&]{
        link.at=GetTickCount64();e::Begin(true,version,link);
        const auto eyes=standalone::r15_awareness::Eyes::Read();
        e::Publish(3,version,link,view,binding,g::Identify(s.npc.address),eyes,link.at);
    };
    const auto ask=[&](mem::Handle target,std::uintptr_t expected){
        s.target=target;s.result=0;const auto before=s.calls;SetLastError(17);e::Evaluate(reinterpret_cast<void*>(s.npc.address));
        const auto error=GetLastError();
        Check(s.calls==before+(s.nest?2u:1u)&&s.result==expected&&error==751,"a real evaluator invokes stock once per NPC and preserves its result and last error");
    };
    publish();
    if(additional){
        additional(s);
        // The rescue replay runs independently of the timed evaluator checks.
        // Start those checks with a fresh roster even on a busy machine.
        publish();
    }
    Check(s.partner.Seat().slot!=g::Identify(s.partner.address).handle.slot&&s.partner.Target().slot!=s.partner.Seat().slot,
          "fixture uses separate canonical, physical-seat and intrinsic-target handles");
    ask(s.partner.Target(),s.partner.address);ask(s.host.Target(),s.host.address);ask(s.other.Target(),s.host.address);
    auto stale=s.partner.Target();++stale.generation;ask(stale,s.host.address);ask({},s.host.address);
    s.nextTarget=s.host.Target();ask(s.partner.Target(),s.host.address);s.nextTarget={};
    s.stock=0;ask(s.partner.Target(),0);s.stock=s.other.address;ask(s.partner.Target(),s.other.address);s.stock=s.host.address;
    s.name=e::PartnerId;ask(s.partner.Target(),s.host.address);s.name=e::PlayerId;
    s.nest=true;ask(s.partner.Target(),s.partner.address);Check(s.nestedResult==s.host.address,"an unrelated nested evaluator cannot inherit P2");s.nest=false;
    const bool alreadyFiber=IsThreadAFiber()!=FALSE;
    s.mainFiber=alreadyFiber?GetCurrentFiber():ConvertThreadToFiber(nullptr);
    Check(s.mainFiber!=nullptr,"fixture obtains its current Windows fiber");
    s.otherFiber=CreateFiber(0,&OtherFiber,nullptr);Check(s.otherFiber!=nullptr,"fixture creates a second Windows fiber");
    ask(s.partner.Target(),s.partner.address);Check(s.nestedResult==s.host.address,"the other fiber cannot borrow the suspended evaluation");
    DeleteFiber(s.otherFiber);s.otherFiber=nullptr;if(!alreadyFiber)Check(ConvertFiberToThread()!=FALSE,"fixture restores its original thread");
    s.dropHost=true;ask(s.partner.Target(),s.host.address);s.dropHost=false;g::activeHost=true;
    s.recycle=true;ask(s.partner.Target(),s.host.address);s.recycle=false;Store(s.partner.address+0x94,s.partner.gen);
    s.recycleHost=true;ask(s.partner.Target(),s.host.address);s.recycleHost=false;Store(s.host.address+0x94,s.host.gen);
    s.swapSeat=true;ask(s.partner.Target(),s.host.address);s.swapSeat=false;Store(base+0x41227c0,s.partner.Seat());
    s.retire=true;ask(s.partner.Target(),s.host.address);s.retire=false;publish();ask(s.partner.Target(),s.partner.address);
    e::Begin(false,version,link);ask(s.partner.Target(),s.host.address);
    Check(!e::frames.Any()&&e::Lookup(e::PlayerId)==s.host.address,"the ordinary lookup stays stock after evaluation and outside a session");
    e::frames.Close();e::originalEvaluate=oldEval;e::originalLookup=oldLookup;e::readTarget=oldTarget;
    anim::publishedBinding.store(lease);mem::game=oldBase;world::scopeVersion=oldVersion;g::activeHost=oldHost;
    world::worldActive=oldWorld;native_join::shared.actorAllowed=oldAllowed;state=nullptr;
}
}
inline void R21EnemyEvaluationTests(){
    r21_enemy_evaluation_fixture::Registry();r21_enemy_evaluation_fixture::NativeBoundary();
}
