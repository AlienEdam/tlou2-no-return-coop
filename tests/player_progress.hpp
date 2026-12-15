#pragma once
#include "../src/player_progress.hpp"
#include "../src/partner_navigation.hpp"
#include "../src/retail_pins.hpp"
#include "../src/inventory_trace.hpp"
#include <array>
#include <cstdio>
#include <stdexcept>
extern "C" {
#include "../src/third_party/minhook/src/trampoline.h"
void NR_SelectPinnedProgressReset(const void*);
}

namespace player_progress_tests {
namespace progress=standalone::player_progress;
namespace nav=standalone::navigation;
namespace pins=standalone::retail::player_progress;
using Record=std::array<unsigned char,128>;
extern "C" int NrFixtureProgressReset(std::uintptr_t);
extern "C" void NrFixtureProgressStock();
extern "C" void NrFixtureProgressSkip();

inline void Require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
inline void ResetRelocation(){
    alignas(32) std::array<unsigned char,256> storage{};
    auto* source=storage.data()+32;
    auto* copy=storage.data()+112;
    auto* target=storage.data()+224;
    constexpr std::array<unsigned char,4> prefix{0xc5,0xfc,0x11,0x05};
    std::memcpy(source,prefix.data(),prefix.size());
    const auto displacement=static_cast<std::int32_t>(target-(source+8));
    std::memcpy(source+4,&displacement,sizeof(displacement));
    TRAMPOLINE sample{};
    sample.pTarget=source;sample.pDetour=source+16;sample.pTrampoline=copy;
    NR_SelectPinnedProgressReset(source);
    const auto accepted=CreateTrampolineFunction(&sample);
    NR_SelectPinnedProgressReset(nullptr);
    std::int32_t relocated{};
    std::memcpy(&relocated,copy+4,sizeof(relocated));
    Require(accepted&&sample.nIP==2&&sample.oldIPs[1]==8&&sample.newIPs[1]==8&&
            std::memcmp(source,copy,4)==0&&copy+8+relocated==target,"physical reset store lost its original destination");
    Require(!CreateTrampolineFunction(&sample),"unselected vector store was treated as the player reset");
}
struct Actor {
    alignas(16) std::array<unsigned char,0x1c40> bytes{};
    alignas(8) std::array<std::uintptr_t,2> slot{};
    std::uintptr_t Address(){return reinterpret_cast<std::uintptr_t>(bytes.data());}
    std::uintptr_t Component(){return Address()+pins::ActorComponent;}
    nav::Handle Identify(unsigned generation,std::uintptr_t sharedSlot=0){
        const auto handle=nav::Handle{sharedSlot?sharedSlot:reinterpret_cast<std::uintptr_t>(slot.data()),generation};
        std::memcpy(bytes.data()+0x80,&handle.slot,sizeof(handle.slot));
        std::memcpy(bytes.data()+0x94,&generation,sizeof(generation));
        slot[1]=Address();
        return handle;
    }
};
struct Probe {
    Record live{};
    unsigned reads{},writes{};
    std::uintptr_t lastComponent{};
    const void* lastRecord{};
    const void* lastInventory{};
    const char* file{};
    const char* event{};
    unsigned line{};
    DWORD error{};
};
inline Probe* observed{};
inline std::uintptr_t contextActor{};
inline std::uintptr_t __fastcall CurrentPlayer(){return contextActor;}
inline void __fastcall Restore(std::uintptr_t component,const char* file,unsigned line,const char* event,const void* record){
    auto& p=*observed;
    ++p.reads;p.lastComponent=component;p.file=file;p.line=line;p.event=event;p.lastRecord=record;p.error=GetLastError();
    if(record)p.live=*static_cast<const Record*>(record);
}
inline void __fastcall Save(std::uintptr_t component,void* record,void* inventory){
    auto& p=*observed;
    ++p.writes;p.lastComponent=component;p.lastRecord=record;p.lastInventory=inventory;p.error=GetLastError();
    if(record)*static_cast<Record*>(record)=p.live;
}
struct Bindings {
    const decltype(progress::NrProgressConstructing) constructing=progress::NrProgressConstructing;
    void* stock=progress::NrProgressStockReset;
    void* after=progress::NrProgressAfterReset;
    const progress::Restore restore=progress::stockRestore;
    const progress::CurrentPlayer currentPlayer=progress::stockCurrentPlayer;
    const std::uintptr_t game=nav::mem::game;
    const nav::Lifetime building=nav::constructing,current=nav::current,previous=nav::previous;
    const std::uint64_t moves=nav::partnerMoves.load();
    const std::uintptr_t oldContext=contextActor;
    Probe* oldProbe=observed;
    const DWORD lastError=GetLastError();
    static constexpr DWORD testError=37u;
    ~Bindings(){
        progress::NrProgressConstructing=constructing;progress::NrProgressStockReset=stock;progress::NrProgressAfterReset=after;
        progress::stockRestore=restore;progress::stockCurrentPlayer=currentPlayer;nav::mem::game=game;
        nav::constructing=building;nav::current=current;nav::previous=previous;
        nav::partnerMoves=moves;contextActor=oldContext;observed=oldProbe;SetLastError(lastError);
    }
};
inline void Role(const Record& purchase,const Record& peer){
    Bindings bindings;
    Probe probe;observed=&probe;
    Actor owner,replica,moved,other;
    const auto ownerLife=owner.Identify(5);
    const auto partnerLife=replica.Identify(12);
    other.Identify(4);
    std::array<nav::Handle,2> seats{ownerLife,{}};
    nav::mem::game=reinterpret_cast<std::uintptr_t>(seats.data())-0x41227b0;
    nav::constructing={};nav::current={};nav::previous={};
    std::atomic<std::uintptr_t> registering{};
    progress::NrProgressConstructing=&registering;
    progress::NrProgressStockReset=reinterpret_cast<void*>(&NrFixtureProgressStock);
    progress::NrProgressAfterReset=reinterpret_cast<void*>(&NrFixtureProgressSkip);
    progress::stockRestore=&Restore;progress::stockCurrentPlayer=&CurrentPlayer;
    constexpr char file[]="Player",event[]="checkpoint";
    auto restore=[&](Actor& actor,const Record* record){
        SetLastError(Bindings::testError);
        progress::RestoreForPlayer(actor.Component(),file,71,event,record);
    };
    auto stockReset=[&]{probe.live.fill(0);};
    auto init=[&](Actor& actor,const Record* record){
        const auto path=NrFixtureProgressReset(actor.Address());
        Require(path==0||path==1,"progress reset gate changed a live register or flags");
        if(path==1)stockReset();
        restore(actor,record);
    };
    Record checkpoint{};
    auto save=[&](Actor& actor,Record& destination){
        SetLastError(Bindings::testError);
        contextActor=actor.Address();
        const auto who=progress::CheckpointPlayer();
        if(who)Save(who+pins::ActorComponent,&destination,reinterpret_cast<void*>(who));
    };
    // The unguarded stock sequence is the regression control for both possible spawn records.
    probe.live=purchase;stockReset();Restore(replica.Component(),file,71,event,nullptr);
    Require(probe.live==Record{},"empty partner initialization must reproduce the stock reset");
    Restore(replica.Component(),file,71,event,&peer);
    Require(probe.live==peer,"nonempty partner restore must replace the buyer's record");
    probe={};probe.live=purchase;
    save(owner,checkpoint);
    Require(checkpoint==purchase&&probe.lastInventory==owner.bytes.data()&&probe.error==Bindings::testError,"physical purchase saved with its own inventory");

    for(unsigned visit=0;visit<3;++visit){
        registering=replica.Address();nav::BeginConstruction(replica.Address());
        // An interleaved physical callback keeps its normal stock route during a replica spawn.
        Require(NrFixtureProgressReset(owner.Address())==1&&NrFixtureProgressReset(0)==1,"unrelated constructor was gated");
        init(replica,visit==0?nullptr:&peer);
        restore(replica,&peer);
        Record newlyAllocated=peer;save(replica,newlyAllocated);
        Require(newlyAllocated==purchase&&probe.lastComponent==owner.Component()&&probe.lastInventory==owner.bytes.data(),"new checkpoint used the partner's row or inventory");
        Require(probe.live==purchase&&checkpoint==purchase&&probe.reads==visit&&probe.writes==2+2*visit,"replica reset, restore or save escaped during construction");
        nav::ConfirmName(replica.Address());nav::EndConstruction(replica.Address(),partnerLife);
        registering=0;seats[1]=partnerLife;
        moved.Identify(partnerLife.generation,partnerLife.slot);
        restore(moved,&peer);save(moved,checkpoint);
        Require(probe.live==purchase&&probe.reads==visit&&probe.writes==3+2*visit,"moved replica changed local progression");
        probe.live={};init(owner,&checkpoint);
        Require(probe.live==purchase&&probe.lastComponent==owner.Component()&&probe.lastRecord==&checkpoint&&probe.file==file&&probe.event==event&&probe.line==71&&probe.error==Bindings::testError,"physical checkpoint restore or arguments changed");
    }
    // A failed construction publishes no lifetime. An unrelated actor or reused generation stays stock.
    registering=other.Address();nav::BeginConstruction(other.Address());
    init(other,&peer);
    seats[0]={};Record untouched=peer;save(other,untouched);
    Require(untouched==peer&&probe.writes==7,"absent physical player created an empty checkpoint");
    seats[0]=ownerLife;nav::EndConstruction(0,{});registering=0;
    Require(probe.live==purchase,"failed construction erased the owner's record");
    registering=replica.Address();nav::BeginConstruction(replica.Address());
    Record later=purchase;later[9]^=0x40;later[47]^=0x08;
    probe.live=later; // A real local upgrade or removal occurs during this constructor.
    restore(replica,&peer);save(replica,checkpoint);
    nav::EndConstruction(replica.Address(),partnerLife);registering=0;
    init(owner,&checkpoint);
    Require(checkpoint==later&&probe.live==later,"later stock purchases were overwritten by an older snapshot");
    moved.Identify(partnerLife.generation+1,partnerLife.slot);
    restore(moved,&peer);Require(probe.live==peer,"a reused actor slot inherited the old replica's exclusion");
    init(owner,nullptr);Require(probe.live==Record{},"real new run failed to clear personal upgrades");
    save(owner,checkpoint);Require(checkpoint==Record{}&&probe.writes==9,"real stock reset failed to save");
}
inline void Run(){
    ResetRelocation();
    Record host{},guest{};
    // Opaque synthetic purchases in every 32-byte lane, including different purchase levels.
    // The separate retail replay verifies the vendor ID and the wheel predicate.
    for(std::size_t n=0;n<host.size();++n){host[n]=static_cast<unsigned char>(n*3+1);guest[n]=static_cast<unsigned char>(n*7+6);}
    Role(host,guest);Role(guest,host);Role(Record{},host);Role(host,host);
    standalone::inventory_trace::Owner locked,unlocked;locked.shortUpgrade=0;unlocked.shortUpgrade=1;
    Require(locked!=unlocked&&standalone::inventory_trace::Owner{}.shortUpgrade==-1,"short-slot changes must produce a new observation");
    std::puts("PASS personal upgrades survive replica initialization, checkpoint swaps and saves on either seat");
}
}
