#pragma once
#include "tests_r21_enemy_evaluation.hpp"
#include "src/r25_partner_probe.hpp"

namespace r25_partner_probe_fixture {
namespace p=standalone::r25_partner_probe;
namespace e=p::event;
namespace mem=p::mem;
namespace baseFixture=r21_enemy_evaluation_fixture;
using baseFixture::Store;

enum class Case { Ordinary,Paused,ZeroCount,Alternate,NoFiber,StaleLink,OtherContext,ReplacedSeat,NewCanonical,Recycled,BootChanged,
                  WrongAccessor,CorruptFirst,FullAtIndex,NestedHost,NestedPartner,NestedOther,DrainDuringRepeat,ThrowKick };
struct Melee {
    alignas(std::uintptr_t) std::array<std::uint8_t,0x180> bytes{};
    std::uintptr_t provider{};
    std::uintptr_t address()const{return reinterpret_cast<std::uintptr_t>(bytes.data());}
    void Attach(baseFixture::Body& actor){
        provider=mem::game+p::ProviderTable;
        Store(actor.address+0x3108,address());Store(address(),mem::game+p::ComponentTable);
        Store(address()+0x118,actor.address);Store(address()+0x150,reinterpret_cast<std::uintptr_t>(&provider));
    }
};
struct Run {
    baseFixture::State* actors{};
    Melee host{},partner{};
    std::array<mem::Handle,2> rows{};unsigned count{};
    std::uintptr_t info{},alternative{},current{};
    p::Id peer{82};
    unsigned gate{},depth{},driverCalls{},indexedP2{},kickP1{},kickP2{},companionP1{},companionP2{},
             finishP1{},finishP2{},nestedOther{};
    bool nested{},nativeP2WasP2{},nativeP1WasP1{true};
    void* mainFiber{};void* otherFiber{};bool leakedFiber{};
    Case scenario{Case::Ordinary};
};
inline Run* run{};
inline nr_enemy::Link Link(){
    const auto now=GetTickCount64();
    return {41,run->peer,2,5,run->scenario==Case::StaleLink?0:now,true,true,true};
}
inline bool __fastcall Fiber(){return run->scenario!=Case::NoFiber;}
inline std::uintptr_t __fastcall Player(){return run->current;}
inline bool Change(void* scratch,std::uintptr_t actor,bool entering){
    auto& previous=*static_cast<std::uintptr_t*>(scratch);
    if(entering){previous=run->current;run->current=actor;}
    else run->current=previous;
    return true;
}
inline void* __fastcall Info(unsigned,unsigned){
    SetLastError(314);
    return run->scenario==Case::Alternate?&run->alternative:&run->info;
}
inline std::uintptr_t __fastcall Indexed(unsigned index){
    if(index==1){++run->indexedP2;if(run->scenario==Case::WrongAccessor)return run->actors->other.address;}
    SetLastError(273);return mem::Player(static_cast<int>(index));
}
inline void __fastcall NativeKick(void* object){
    auto& s=*run;const auto c=reinterpret_cast<std::uintptr_t>(object);
    if(c==s.host.address()){++s.kickP1;s.nativeP1WasP1&=s.current==s.actors->host.address;}
    else if(c==s.partner.address()){++s.kickP2;s.nativeP2WasP2=s.current==s.actors->partner.address;}
    else {++s.nestedOther;Check(s.current==s.actors->host.address,"a nested unrelated melee provider sees the original player");}
    if(s.scenario==Case::ThrowKick&&c==s.partner.address())RaiseException(0xe0422501,0,0,nullptr);
    if(!s.nested&&s.depth==1&&((s.scenario==Case::NestedHost&&c==s.host.address())||
                               (s.scenario==Case::NestedPartner&&c==s.partner.address()))){
        s.nested=true;p::Driver();
    }
    if(!s.nested&&s.scenario==Case::NestedOther&&c==s.partner.address()){
        s.nested=true;p::Kick(&s.alternative);
        Check(s.current==s.actors->partner.address,"returning from a nested unrelated provider restores P2 until the original kick returns");
    }
    SetLastError(712);
}
inline void Schedule(unsigned index){
    auto& s=*run;const auto actor=p::IndexedPlayer(index);
    if(!actor)return;
    std::uintptr_t component{};Check(mem::Read(actor+0x3108,component),"the fixture uses the actor's own component");
    p::Kick(reinterpret_cast<void*>(component));
    if(actor==s.actors->host.address)++s.companionP1;else ++s.companionP2;
    Check(s.count<s.rows.size(),"the native unchecked writer has one of its two constructed slots");
    auto handle=standalone::guest_combat::Identify(actor).handle;handle.reserved=0xa51dc37b;s.rows[s.count++]=handle;
}
inline void WINAPI OtherFiber(void*){
    auto& s=*run;s.leakedFiber=p::ContinueCount(0,0)!=&s.info;SwitchToFiber(s.mainFiber);
}
inline void __fastcall NativeDriver(){
    auto& s=*run;++s.driverCalls;++s.depth;++s.gate;
    if(s.scenario!=Case::Paused){
        s.count=0;
        if(s.scenario!=Case::ZeroCount){
            Schedule(0);
            if(s.otherFiber&&s.depth==1)SwitchToFiber(s.otherFiber);
            if(s.scenario==Case::CorruptFirst)s.rows[0]=s.actors->partner.Target();
            void* info=p::ContinueCount(0,0);Check(GetLastError()==314,"count retains the native getter's last error");
            if(info!=&s.info&&info!=&s.alternative){
                if(s.scenario==Case::OtherContext)s.current=s.actors->npc.address;
                if(s.scenario==Case::ReplacedSeat)Store(mem::game+0x41227c0,s.actors->other.Seat());
                if(s.scenario==Case::NewCanonical)Store(s.actors->partner.address+0x80,s.actors->partner.Target().slot);
                if(s.scenario==Case::Recycled)Store(s.actors->partner.address+0x94,s.actors->partner.gen+1);
                if(s.scenario==Case::BootChanged)++s.peer;
                if(s.scenario==Case::FullAtIndex)s.count=2;
                Schedule(1);
                Check(p::ContinueCount(0,0)==&s.info,"the private offer never exposes a third player");
            }
            if(s.scenario==Case::DrainDuringRepeat)p::Drain();
        }
    }
    --s.depth;SetLastError(846);
}
inline void __fastcall NativeDrain(){
    auto& s=*run;
    for(unsigned i=0;i<s.count&&i<s.rows.size();++i){
        const auto actor=mem::Resolve(s.rows[i]);
        if(actor==s.actors->host.address)++s.finishP1;
        if(actor==s.actors->partner.address)++s.finishP2;
    }
    s.count=0;SetLastError(571);
}
inline bool StockRaises(void* component){
    __try{p::Kick(component);}
    __except(GetExceptionCode()==0xe0422501?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return true;}
    return false;
}
inline void Exercise(baseFixture::State& a){
    Run s{};run=&s;s.actors=&a;s.info=mem::game+p::coord::GameInfoTable;
    Check(VirtualAlloc(reinterpret_cast<void*>(s.info&~std::uintptr_t(4095)),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
          "fixture has a page for the supported GameInfo class");
    Store(s.info+0xc8,mem::game+p::coord::CountRva);s.host.Attach(a.host);s.partner.Attach(a.partner);
    const auto oldLease=standalone::animation::publishedBinding.load();
    standalone::animation::Binding signedLease=*oldLease;signedLease.ticket=74;
    standalone::animation::publishedBinding.store(std::make_shared<const standalone::animation::Lease>(signedLease));
    const auto oldLink=p::readLink;const auto oldInfo=p::getInfo;const auto oldIndexed=p::indexed;const auto oldDriver=p::originalDriver;
    const auto oldKick=p::originalKick;const auto oldDrain=p::originalDrain;const auto oldPlayer=e::nativePlayer;const auto oldChange=e::changePlayer;
    const auto oldFiber=standalone::r24_melee_owner::fiberReady;const auto oldCount=p::countAddress,oldQueue=p::queueAddress;
    p::readLink=&Link;p::getInfo=&Info;p::indexed=&Indexed;p::originalDriver=&NativeDriver;p::originalKick=&NativeKick;p::originalDrain=&NativeDrain;
    e::nativePlayer=&Player;e::changePlayer=&Change;standalone::r24_melee_owner::fiberReady=&Fiber;
    p::countAddress=reinterpret_cast<std::uintptr_t>(&s.count);p::queueAddress=reinterpret_cast<std::uintptr_t>(s.rows.data());
    Check(p::passes.Prepare()&&p::overrides.Prepare(),"fixture enables both fiber-local scopes");
    const auto reset=[&](Case mode){
        s.scenario=Case::Ordinary;p::Drain();s.rows={};s.scenario=mode;s.peer=82;s.current=a.host.address;
        Store(mem::game+0x41227c0,a.partner.Seat());Store(a.partner.address+0x94,a.partner.gen);
        Store(a.partner.address+0x80,reinterpret_cast<std::uintptr_t>(a.partner.canonical.data()));
        s.depth=s.driverCalls=s.indexedP2=s.kickP1=s.kickP2=s.companionP1=s.companionP2=s.finishP1=s.finishP2=s.nestedOther=0;
        s.nested=false;s.nativeP1WasP1=true;s.nativeP2WasP2=false;
    };
    const auto drive=[&]{SetLastError(132);p::Driver();Check(GetLastError()==846,"the driver retains the native return error");};
    reset(Case::Ordinary);Check(static_cast<bool>(p::Current()),"two live typed providers are signed by the current encounter");
    drive();
    Check(s.indexedP2==1&&s.kickP1==1&&s.kickP2==1&&s.companionP1==1&&s.companionP2==1&&s.nativeP1WasP1&&s.nativeP2WasP2&&
          s.current==a.host.address&&s.count==2,"each physical player receives one matching native kick and companion operation under its own owner");
    drive();
    Check(s.kickP1==2&&s.kickP2==1&&s.count==2,"an undrained repeat runs native P1 and retains the same single outstanding P2 completion");
    standalone::guest_combat::activeHost=false;p::Drain();standalone::guest_combat::activeHost=true;
    Check(s.finishP1==1&&s.finishP2==1&&!s.count&&GetLastError()==571,"native completion drains both physical handles even after session withdrawal");
    reset(Case::Ordinary);drive();s.scenario=Case::DrainDuringRepeat;drive();p::Drain();
    Check(s.kickP2==1&&!s.count&&s.finishP2==0&&!p::queue.pending,"a drainer invalidates pending retention before stock runs and cannot be replayed");
    reset(Case::Ordinary);drive();s.rows[1]=a.other.Target();drive();
    Check(s.kickP2==1&&s.count==1,"a malformed formerly full queue cannot republish a different second row");
    reset(Case::Ordinary);s.rows[0]=standalone::guest_combat::Identify(a.host.address).handle;
    s.rows[1]=standalone::guest_combat::Identify(a.partner.address).handle;s.count=2;drive();
    Check(s.kickP1==1&&s.kickP2==0&&s.count==1,"an otherwise plausible full queue without our prior admission remains stock");
    for(const auto mode:{Case::Paused,Case::ZeroCount,Case::Alternate,Case::NoFiber,Case::StaleLink,Case::CorruptFirst}){
        reset(mode);drive();Check(!s.indexedP2&&!s.kickP2,"pause, empty initial count, alternate GameInfo, absent fiber, stale link and mismatched queue stay stock");
    }
    for(const auto mode:{Case::ReplacedSeat,Case::NewCanonical,Case::Recycled,Case::BootChanged,Case::OtherContext,Case::FullAtIndex}){
        reset(mode);drive();Check(!s.indexedP2&&!s.kickP2,"a revoked offer returns null before the native accessor can touch another actor");
    }
    reset(Case::WrongAccessor);drive();Check(s.indexedP2==1&&!s.kickP2&&s.count==1,"an unexpected native lookup result takes the original null branch");
    reset(Case::NestedHost);drive();
    Check(s.driverCalls==2&&!s.kickP2&&s.kickP1==2&&s.count==2,"reentry during P1 invalidates the outer offer and respects the two stock slots");
    reset(Case::NestedPartner);drive();p::Drain();
    Check(s.driverCalls==2&&s.kickP1==2&&s.kickP2==1&&s.nativeP1WasP1&&s.nativeP2WasP2&&s.finishP1==1&&s.finishP2==1,
          "reentry during P2 never extends the inner producer, and native completion drains each valid row once");
    reset(Case::NestedOther);drive();Check(s.nestedOther==1&&s.current==a.host.address,"nested native calls restore both owner scopes");
    reset(Case::ThrowKick);Check(StockRaises(reinterpret_cast<void*>(s.partner.address()))&&s.current==a.host.address&&!p::overrides.Any(),
          "a native exception propagates after the original current player is restored");
    reset(Case::Ordinary);s.current=a.partner.address;p::Kick(reinterpret_cast<void*>(s.partner.address()));
    Check(s.nativeP2WasP2&&s.current==a.partner.address,"an already-correct P2 context remains untouched");
    const bool wasFiber=IsThreadAFiber()!=FALSE;s.mainFiber=wasFiber?GetCurrentFiber():ConvertThreadToFiber(nullptr);
    s.otherFiber=CreateFiber(0,&OtherFiber,nullptr);Check(s.mainFiber&&s.otherFiber,"the suspended scheduler fixture uses two actual fibers");
    reset(Case::Ordinary);drive();Check(!s.leakedFiber&&s.kickP2==1,"another fiber cannot borrow a suspended producer's second index");
    DeleteFiber(s.otherFiber);s.otherFiber=nullptr;if(!wasFiber)Check(ConvertFiberToThread()!=FALSE,"fixture restores the original thread");
    reset(Case::Ordinary);p::Close();p::countAddress=oldCount;p::queueAddress=oldQueue;
    p::readLink=oldLink;p::getInfo=oldInfo;p::indexed=oldIndexed;p::originalDriver=oldDriver;p::originalKick=oldKick;p::originalDrain=oldDrain;
    e::nativePlayer=oldPlayer;e::changePlayer=oldChange;standalone::r24_melee_owner::fiberReady=oldFiber;
    standalone::animation::publishedBinding.store(oldLease);run=nullptr;
}
}
inline void R25PartnerProbeTests(){r21_enemy_evaluation_fixture::NativeBoundary(&r25_partner_probe_fixture::Exercise);}
