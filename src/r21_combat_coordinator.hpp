#pragma once
#include "run-join/native-encounter-start/pins.hpp"
#include <atomic>
#include <limits>

namespace standalone::r21_combat_coordinator {
using Tick=std::uint64_t;
inline constexpr Tick PeerLostMs=5000;
inline constexpr std::uintptr_t ManagerRva=0x682640,ConstructorRva=0x689040;
inline constexpr std::uintptr_t SettingsCall=0x689266,SettingsGetter=0x1270a80,ModeOffset=0x4566;
inline constexpr std::uintptr_t WidthOffset=0x11788,GameInfoTable=0x2b35728,CountRva=0x3ab4f0,ActorRva=0x3ab1c0;
inline constexpr std::uintptr_t ManagerGlobal=0x95e27c0,ConcreteTable=0x2bd4728;
inline constexpr std::uintptr_t EligibleRva=0x68a3f0;
inline constexpr std::array<std::uintptr_t,4> CountCalls{0x68dbea,0x68dc94,0x69189a,0x691944};
inline constexpr std::array<std::uintptr_t,2> ActorCalls{0x68dc14,0x6918c4};
inline constexpr std::array<std::uintptr_t,2> RowCalls{0x68dc68,0x691918};
inline constexpr std::array<encounter_start_pin::Target,10> Pins{{
    {"AI coordinator manager object allocator",ManagerRva,0xa5,0x0a88a5a27fd45f36ULL},
    {"AI coordinator constructor and both per-player allocations",ConstructorRva,0x304,0xf7cdf4a3cae4b535ULL},
    {"game settings singleton lookup",SettingsGetter,14,0xa5a5ddf8cfb071fcULL},
    {"first coordinator participant loop",0x68da90,0x27d,0xad4c850147983047ULL},
    {"second coordinator participant loop",0x691880,0xf3,0x7f064ec1bbe57d1bULL},
    {"native participant eligibility",EligibleRva,0x363,0x84f0c4b99f1b2551ULL},
    {"game info stock player count",CountRva,6,0x31b5d0af35a4361fULL},
    {"game info indexed actor entry",ActorRva,11,0x0e262819d5b49f88ULL},
    {"indexed player lookup and generation check",0xda9320,0x90,0x4461a0d8ec816f5eULL},
    {"AI coordinator manager list allocation",0x212b3f0,0x6d,0xbfa88154463e749dULL}
}};
template<class Match> bool Verify(Match match){
    for(const auto& pin:Pins)if(!match(pin))return false;
    return true;
}

enum class Phase:unsigned { BeforePair,Host,Guest,AfterPair };
struct State {Phase phase{Phase::BeforePair};bool encounter{};std::uint32_t start{};};
// Width is reserved when this standalone profile is loaded. Only *enumerating*
// the second real player requires an authenticated, current host encounter.
class Admission {
    std::atomic<Tick> word_{};
    std::atomic<Tick> revision_{};
    std::atomic<std::uint32_t> start_{};
    Tick hostBoot_{},guestBoot_{};     // Published only by the network worker.
    unsigned lastFlags_{};
public:
    void Clear(){
        // Clearing an untouched startup state must preserve its distinction from leave.
        if(!lastFlags_)return;
        word_.store(1,std::memory_order_release);
        revision_.fetch_add(1,std::memory_order_release);
        start_.store(0,std::memory_order_release);
        hostBoot_=guestBoot_=0;lastFlags_=0;
    }
    void Observe(bool host,bool authenticated,Tick hostBoot,Tick guestBoot,Tick seen,Tick now,std::uint32_t start=0){
        if(!authenticated||!hostBoot||!guestBoot||hostBoot==guestBoot||!seen||now<seen||now-seen>=PeerLostMs||
           seen>std::numeric_limits<Tick>::max()/8-PeerLostMs){Clear();return;}
        const unsigned flags=(host?2u:4u)|(start?1u:0u);
        if(hostBoot_!=hostBoot||guestBoot_!=guestBoot||lastFlags_!=flags||start_.load(std::memory_order_relaxed)!=start){
            word_.store(1,std::memory_order_release);
            revision_.fetch_add(1,std::memory_order_release);
            start_.store(start,std::memory_order_release);
            hostBoot_=hostBoot;guestBoot_=guestBoot;lastFlags_=flags;
        }
        word_.store((seen+PeerLostMs)*8+flags,std::memory_order_release);
    }
    Tick Revision()const{return revision_.load(std::memory_order_acquire);}
    State At(Tick now)const{
        const auto word=word_.load(std::memory_order_acquire);
        if(!word)return {};
        const auto deadline=word/8;
        if(!deadline||!now||now>=deadline)return {Phase::AfterPair,false};
        const auto seen=deadline-PeerLostMs;
        if(now<seen&&seen-now>1)return {Phase::AfterPair,false};
        const auto start=(word&1)?start_.load(std::memory_order_acquire):0;
        return {((word&6)==2)?Phase::Host:Phase::Guest,start!=0,start};
    }
};
inline Admission admission;

struct NativeSeat {std::uintptr_t actor{},handle{};std::uint32_t generation{};bool operator==(const NativeSeat&)const=default;};
struct Seats {NativeSeat owner{},partner{};bool operator==(const Seats&)const=default;};
inline unsigned AllocatedWidth(unsigned width,std::uintptr_t records,std::uintptr_t players){
    return records&&players?width:0;
}
inline bool TwoSeats(const Seats& s){
    return s.owner.actor&&s.owner.handle&&s.owner.generation&&s.partner.actor&&s.partner.handle&&s.partner.generation&&
           s.owner.actor!=s.partner.actor&&s.owner.handle!=s.partner.handle;
}
enum class Cursor:unsigned { Stock,Width,Missing,Accessor,Changed,Two,Ownership };
template<class RealPartner,class Current>
Cursor DecideCursor(State room,unsigned width,const Seats& players,bool owned,RealPartner nativePartner,Current stillCurrent){
    if(room.phase!=Phase::Host||!room.encounter||!room.start)return Cursor::Stock;
    if(width!=2&&width!=64)return Cursor::Width;
    if(!TwoSeats(players))return Cursor::Missing;
    if(!owned)return Cursor::Ownership;
    if(nativePartner()!=players.partner.actor)return Cursor::Accessor;
    return stillCurrent()?Cursor::Two:Cursor::Changed;
}
const void* CountObject(Cursor decision,const void* realInfo);
struct Invocation {
    std::uintptr_t coordinator{},frame{},fiber{};
    unsigned loop{};
    bool operator==(const Invocation&)const=default;
};
struct Grant {
    Invocation invocation{};Seats seats{};
    std::uintptr_t info{};
    Tick revision{},issued{};
    std::uint32_t start{};
};
class NextRow {
    Grant next_{};
public:
    void Clear(){next_={};}
    void Issue(const Grant& g){next_=g;}
    Grant Take(const Invocation& invocation){
        if(!next_.invocation.frame||next_.invocation!=invocation)return {};
        const auto value=next_;Clear();return value;
    }
};
inline bool GrantCurrent(const Grant& g,State state,Tick revision,const Seats& seats,bool owned,Tick now){
    return g.invocation.frame&&g.start&&g.revision&&g.issued&&now>=g.issued&&now-g.issued<100&&
           state.phase==Phase::Host&&state.start==g.start&&revision==g.revision&&owned&&TwoSeats(seats)&&seats==g.seats;
}
template<class Resolve,class Current>
std::uintptr_t CheckedActor(const Grant& grant,Resolve native,Current current){
    if(!current())return 0;
    const auto actual=native();
    return actual&&actual==grant.seats.partner.actor&&current()?actual:0;
}
struct RowEvidence {bool firstWithPartner{},secondIsPartner{},secondEligible{};};
inline RowEvidence IdentifyRow(const Seats& seats,unsigned index,const NativeSeat& resolved,bool owned,bool accepted){
    if(!owned||!TwoSeats(seats)||index>1||!resolved.handle)return {};
    const auto& expected=index==0?seats.owner:seats.partner;
    const bool matches=expected.actor==resolved.actor&&expected.generation==resolved.generation;
    return {index==0&&matches,index==1&&matches,index==1&&matches&&accepted};
}
struct EnumerationCounts {Tick first{},second{},firstWithPartner{},secondIsPartner{},secondEligible{},widthOne{},widthTwo{},width64{};};
struct StartupRegistry {bool readable{},managerPresent{};unsigned declared{},inspected{},one{},two{},extended{},unresolved{};};
template<class Read> StartupRegistry ReadStartup(std::uintptr_t base,Read read){
    StartupRegistry report{};
    std::uintptr_t manager{},list{},last{};
    if(!read(base+ManagerGlobal,manager))return report;
    if(!manager){report.readable=read(base+ManagerGlobal,last)&&!last;return report;}
    report.managerPresent=true;
    if(!read(manager+0x18,report.declared)||!read(manager+0x10,list)||(report.declared&&!list))return report;
    const auto limit=report.declared<4?report.declared:4u;
    for(unsigned i=0;i<limit;++i){
        const auto entry=list+i*sizeof(std::uintptr_t);
        std::uintptr_t object{},vtable{},records{},players{},check{};
        unsigned width{};
        if(!read(entry,object)||!object||!read(object,vtable)||vtable!=base+ConcreteTable||
           !read(object+WidthOffset,width)||!read(object+0x11780,records)||!records||
           !read(object+0x11798,players)||!players||!read(entry,check)||check!=object){
            ++report.unresolved;continue;
        }
        ++report.inspected;
        if(width==1)++report.one;
        else if(width==2)++report.two;
        else if(width==64)++report.extended;
        else ++report.unresolved;
    }
    unsigned count{};std::uintptr_t currentList{};
    report.readable=read(base+ManagerGlobal,last)&&last==manager&&read(manager+0x10,currentList)&&currentList==list&&
                    read(manager+0x18,count)&&count==report.declared;
    if(!report.readable)return {false,true};
    return report;
}
struct SelectionCounts {
    Tick stockOne{},hostTwo{},stockAlternate{},beforePairTwo{},guestTwo{},afterPairTwo{};
    EnumerationCounts hostRows{},guestRows{};
    Tick cursorTwo{},cursorWidth{},cursorMissing{},cursorAccessor{},cursorChanged{},cursorUnknownGame{},cursorOwnership{};
    StartupRegistry startupRegistry{};
    Tick indexTwoValidated{},indexTwoRefused{};
};
SelectionCounts Counts();
bool Install(std::uintptr_t base,bool withPractice);
}
