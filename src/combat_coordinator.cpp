#include "combat_coordinator.hpp"
#include "animation_native.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <intrin.h>

namespace coord=standalone::r21_combat_coordinator;
namespace mem=native_join::native;
namespace {
using Tick=coord::Tick;
using Counter=std::atomic<Tick>;
using Getter=void*(__fastcall*)(unsigned,unsigned);
using IndexedActor=std::uintptr_t(__fastcall*)(void*,unsigned,bool);
using Eligible=std::uint8_t(__fastcall*)(void*,const mem::Handle*);
std::array<Counter,4> construction{};
Counter alternate{},unknownGame{};
Counter indexedPartner{},indexedRefused{};
std::array<Counter,7> cursors{};
struct RowCounts {
    Counter first{},second{},firstWithPartner{},secondIsPartner{},secondEligible{},one{},two{},extended{};
    coord::EnumerationCounts Read()const{
        return {first.load(),second.load(),firstWithPartner.load(),secondIsPartner.load(),secondEligible.load(),
                one.load(),two.load(),extended.load()};
    }
};
RowCounts hostRows,guestRows;
Eligible stockEligible{};
coord::StartupRegistry startupRegistry{};
struct CountTable {std::array<std::uintptr_t,25> preceding{};unsigned(__fastcall* count)(const void*,unsigned);};
static_assert(offsetof(CountTable,count)==0xc8);
unsigned __fastcall TwoPlayers(const void*,unsigned){return 2;}
const CountTable countTable{{},&TwoPlayers};
struct CountView {const CountTable* table;};
const CountView countView{&countTable};
thread_local coord::NextRow nextRow;
struct ActorView;
using ActorEntry=std::uintptr_t(__fastcall*)(const ActorView*,unsigned,bool);
struct ActorTable {std::array<std::uintptr_t,29> preceding{};ActorEntry indexed;};
struct ActorView {const ActorTable* table;coord::Grant grant;};
static_assert(offsetof(ActorTable,indexed)==0xe8);
std::uintptr_t __fastcall ReturnNoActor(const ActorView*,unsigned,bool){return 0;}
std::uintptr_t __fastcall ResolveAddedActor(const ActorView*,unsigned,bool);
const ActorTable nullTable{{},&ReturnNoActor},checkedTable{{},&ResolveAddedActor};
const ActorView nullView{&nullTable,{}};
thread_local ActorView addedView{&checkedTable,{}};

coord::NativeSeat Seat(unsigned index){
    const auto h=mem::Seat(index);
    return {mem::Resolve(h),h.slot,h.generation};
}
coord::Seats PhysicalSeats(){return {Seat(0),Seat(1)};}
bool Owned(const coord::Seats& pair,std::uint32_t start){
    return coord::TwoSeats(pair)&&standalone::animation::OwnedEncounterPartner(
        {pair.partner.handle,pair.partner.generation,0},pair.partner.actor,start);
}
unsigned Width(void* coordinator){
    unsigned width{};
    if(coordinator)mem::Read(reinterpret_cast<std::uintptr_t>(coordinator)+coord::WidthOffset,width);
    return width;
}
unsigned UsableWidth(void* coordinator){
    const auto at=reinterpret_cast<std::uintptr_t>(coordinator);
    std::uintptr_t records{},players{};
    const auto width=Width(coordinator);
    if((width!=2&&width!=64)||!mem::Read(at+0x11780,records)||!mem::Read(at+0x11798,players))return 0;
    return coord::AllocatedWidth(width,records,players);
}
std::uintptr_t ReadNativePartner(IndexedActor call,void* info){
    __try {return call(info,1,true);}
    __except(NR_FREEZE_FILTER(159, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
bool KnownInfo(const void* info){
    const auto base=mem::game;std::uintptr_t table{},count{},indexed{};
    return info&&mem::Read(reinterpret_cast<std::uintptr_t>(info),table)&&table==base+coord::GameInfoTable&&
        mem::Read(table+0xc8,count)&&count==base+coord::CountRva&&mem::Read(table+0xe8,indexed)&&indexed==base+coord::ActorRva;
}
bool CurrentGrant(const coord::Grant& g){
    const auto now=GetTickCount64();
    const auto state=coord::admission.At(now);
    if(state.phase!=coord::Phase::Host||!g.start||state.start!=g.start||g.revision!=coord::admission.Revision())return false;
    const auto width=UsableWidth(reinterpret_cast<void*>(g.invocation.coordinator));
    if(width!=2&&width!=64)return false;
    const auto pair=PhysicalSeats();
    return coord::GrantCurrent(g,state,coord::admission.Revision(),pair,Owned(pair,state.start),now);
}
std::uintptr_t __fastcall ResolveAddedActor(const ActorView* view,unsigned index,bool active){
    if(view!=&addedView||index!=1||!active)return 0;
    if(addedView.grant.invocation.frame!=reinterpret_cast<std::uintptr_t>(_AddressOfReturnAddress())||
       addedView.grant.invocation.fiber!=reinterpret_cast<std::uintptr_t>(GetCurrentFiber())){++indexedRefused;return 0;}
    // Keep the proof on this actual caller's stack before the native accessor
    // can run a nested game job. A later lookup on the thread cannot replace it.
    const auto grant=addedView.grant;addedView.grant={};
    const auto error=GetLastError();
    auto nativeError=error;
    const auto result=coord::CheckedActor(grant,[&]{
        SetLastError(error);
        const auto actor=ReadNativePartner(reinterpret_cast<IndexedActor>(mem::game+coord::ActorRva),reinterpret_cast<void*>(grant.info));
        nativeError=GetLastError();return actor;
    },[&]{return CurrentGrant(grant)&&KnownInfo(reinterpret_cast<void*>(grant.info));});
    if(result)++indexedPartner;else ++indexedRefused;
    SetLastError(nativeError);return result;
}
const void* ActorInfo(void* info,const coord::Invocation& invocation,unsigned index){
    if(index!=1)return info;
    const auto grant=nextRow.Take(invocation);
    if(!grant.invocation.frame){
        // This exact stock table always counts one. Only our additional row
        // can reach index 1 on it, even when the signed room has since ended.
        if(!KnownInfo(info))return info;
        ++indexedRefused;return &nullView;
    }
    if(grant.info!=reinterpret_cast<std::uintptr_t>(info)||!KnownInfo(info)||!CurrentGrant(grant)){++indexedRefused;return &nullView;}
    addedView.grant=grant;
    return &addedView;
}
coord::Invocation InvocationFor(void* coordinator,void* frame,void* caller){
    const auto ret=reinterpret_cast<std::uintptr_t>(caller)-mem::game;
    const bool first=ret==coord::CountCalls[0]+5||ret==coord::CountCalls[1]+5||ret==coord::ActorCalls[0]+5;
    return {reinterpret_cast<std::uintptr_t>(coordinator),reinterpret_cast<std::uintptr_t>(frame),
            reinterpret_cast<std::uintptr_t>(GetCurrentFiber()),first?1u:2u};
}
const void* CursorInfo(void* info,const coord::Invocation& invocation,unsigned upcomingIndex){
    nextRow.Clear();
    // The initial test enters for either positive count and the index-two test
    // exits for either bound. Only the post-row-zero comparison can add a row.
    if(upcomingIndex!=1)return info;
    const auto now=GetTickCount64(),revision=coord::admission.Revision();
    const auto room=coord::admission.At(now);
    if(room.phase!=coord::Phase::Host||!room.encounter)return info;
    if(!KnownInfo(info)){
        ++unknownGame;return info;
    }
    const auto coordinator=reinterpret_cast<void*>(invocation.coordinator);
    const auto width=UsableWidth(coordinator);
    const auto players=width==2||width==64?PhysicalSeats():coord::Seats{};
    const auto decision=coord::DecideCursor(room,width,players,Owned(players,room.start),
        [&]{
            std::uint8_t alternateLookup{};
            if(!mem::Read(mem::game+0x4082fbb,alternateLookup))return std::uintptr_t{};
            // With the alternate manager disabled, the pinned real accessor
            // resolves this exact physical registry. Defer its accessed mark
            // until the actual second-index lookup.
            return alternateLookup?ReadNativePartner(reinterpret_cast<IndexedActor>(mem::game+coord::ActorRva),info):players.partner.actor;
        },
        [&]{
            const auto current=coord::admission.At(GetTickCount64());
            return current.phase==coord::Phase::Host&&current.start==room.start&&revision==coord::admission.Revision()&&
                   UsableWidth(coordinator)==width&&PhysicalSeats()==players&&Owned(players,room.start);
        });
    ++cursors[static_cast<unsigned>(decision)];
    if(decision==coord::Cursor::Two)
        nextRow.Issue({invocation,players,reinterpret_cast<std::uintptr_t>(info),revision,now,room.start});
    return coord::CountObject(decision,info);
}
void ObserveRow(void* coordinator,const mem::Handle* handle,unsigned index,std::uint8_t accepted,coord::State state){
    auto& rows=state.phase==coord::Phase::Host?hostRows:guestRows;
    const auto seats=PhysicalSeats();
    mem::Handle h{};
    if(handle)mem::Read(reinterpret_cast<std::uintptr_t>(handle),h);
    const coord::NativeSeat returned{mem::Resolve(h),h.slot,h.generation};
    const auto evidence=coord::IdentifyRow(seats,index,returned,Owned(seats,state.start),accepted!=0);
    if(index==0){
        ++rows.first;
        if(evidence.firstWithPartner)++rows.firstWithPartner;
        const auto width=Width(coordinator);
        if(width==1)++rows.one;
        else if(width==2)++rows.two;
        else if(width==64)++rows.extended;
    }else if(index==1){
        ++rows.second;
        if(evidence.secondIsPartner)++rows.secondIsPartner;
        if(evidence.secondEligible)++rows.secondEligible;
    }
}
}
extern "C" {
void* R21CoordinatorStockSettings{};
void R21CoordinatorSettings();
void R22CoordinatorCountFromRsi();
void R22CoordinatorCountFromRdi();
void R22CoordinatorRowFromEdi();
void R22CoordinatorRowFromEbx();
void R22CoordinatorActorFromRsi();
void R22CoordinatorActorFromRdi();
void R22CoordinatorConstruction(unsigned mode) noexcept{
    const auto error=GetLastError();
    if(mode)++alternate;
    else ++construction[static_cast<unsigned>(coord::admission.At(GetTickCount64()).phase)];
    SetLastError(error);
}
__declspec(noinline) const void* __fastcall R22CoordinatorCountObject(unsigned index,unsigned second,void* coordinator,unsigned upcomingIndex){
    const auto real=reinterpret_cast<Getter>(R21CoordinatorStockSettings)(index,second);
    const auto error=GetLastError();
    const auto selected=CursorInfo(real,InvocationFor(coordinator,_AddressOfReturnAddress(),_ReturnAddress()),upcomingIndex);
    SetLastError(error);
    return selected;
}
__declspec(noinline) const void* __fastcall R22CoordinatorActorObject(unsigned index,unsigned second,void* coordinator,unsigned participant){
    const auto real=reinterpret_cast<Getter>(R21CoordinatorStockSettings)(index,second);
    const auto error=GetLastError();
    const auto selected=ActorInfo(real,InvocationFor(coordinator,_AddressOfReturnAddress(),_ReturnAddress()),participant);
    SetLastError(error);
    return selected;
}
std::uint8_t __fastcall R22CoordinatorRow(void* coordinator,const mem::Handle* handle,unsigned index){
    const auto revision=coord::admission.Revision();
    const auto result=stockEligible(coordinator,handle);
    const auto error=GetLastError();
    const auto state=coord::admission.At(GetTickCount64());
    if(state.encounter&&index<2&&revision==coord::admission.Revision())ObserveRow(coordinator,handle,index,result,state);
    SetLastError(error);
    return result;
}
}
namespace standalone::r21_combat_coordinator {
const void* CountObject(Cursor decision,const void* realInfo){
    return decision==Cursor::Two?static_cast<const void*>(&countView):realInfo;
}
SelectionCounts Counts(){
    return {0,construction[1].load(),alternate.load(),construction[0].load(),construction[2].load(),construction[3].load(),
            hostRows.Read(),guestRows.Read(),cursors[5].load(),cursors[1].load(),cursors[2].load(),cursors[3].load(),cursors[4].load(),unknownGame.load(),cursors[6].load(),startupRegistry,indexedPartner.load(),indexedRefused.load()};
}
bool Install(std::uintptr_t base,bool withPractice){
    startupRegistry=ReadStartup(base,[](std::uintptr_t address,auto& value){return mem::Read(address,value);});
    R21CoordinatorStockSettings=reinterpret_cast<void*>(base+SettingsGetter);
    stockEligible=reinterpret_cast<Eligible>(base+EligibleRva);
    const auto call=[&](std::uintptr_t site,void* original,auto replacement){
        return MH_CreateCallHook(reinterpret_cast<void*>(base+site),original,reinterpret_cast<void*>(replacement))==MH_OK;
    };
    return call(SettingsCall,R21CoordinatorStockSettings,&R21CoordinatorSettings)&&
        call(CountCalls[0],R21CoordinatorStockSettings,&R22CoordinatorCountFromRsi)&&
        call(CountCalls[1],R21CoordinatorStockSettings,&R22CoordinatorCountFromRsi)&&
        call(CountCalls[2],R21CoordinatorStockSettings,&R22CoordinatorCountFromRdi)&&
        call(CountCalls[3],R21CoordinatorStockSettings,&R22CoordinatorCountFromRdi)&&
        call(ActorCalls[0],R21CoordinatorStockSettings,&R22CoordinatorActorFromRsi)&&
        call(ActorCalls[1],R21CoordinatorStockSettings,&R22CoordinatorActorFromRdi)&&
        (!withPractice||(call(RowCalls[0],reinterpret_cast<void*>(stockEligible),&R22CoordinatorRowFromEdi)&&
                         call(RowCalls[1],reinterpret_cast<void*>(stockEligible),&R22CoordinatorRowFromEbx)));
}
}
