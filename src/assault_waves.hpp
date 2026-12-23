#pragma once
#include "lib/run-join/encounter-start/start_core.hpp"
#include "wave_spawns.hpp"
#include <sstream>

namespace standalone::assault_waves {
using encounter_start::Sid;
using Id=std::uint64_t;
inline constexpr Id Start=Sid("assault-wave-start"),End=Sid("assault-wave-end");
inline constexpr Id UpdateWave=Sid("update-wave"),UpdateEnemies=Sid("update-enemies");
inline constexpr Id Widget=Sid("canvas.hudRoot.hud-assault1"),Mode=Sid("t2r-assault");
inline constexpr encounter_start_pin::Target SendEvent{"Retail script send-event",0x16528f0,0xc1,0x775fa70e4e3418f4ULL};
// The native event-arg-symbol getter uses the top script event on this game's fiber.
// Its first argument for npc-died is the NPC's local script ID on both retail emitter paths.
inline constexpr Id NpcDied=Sid("npc-died");
inline constexpr std::uintptr_t DefaultScriptFiber=0x9450850;
inline constexpr std::array DeathEventPins{
    encounter_start_pin::Target{"script event fiber selection",0x1d98340,0x69,0x5591b63fd18131e9ULL},
    encounter_start_pin::Target{"current event index",0x1d97bfc,0xf,0x07d4537aaabfbbe8ULL},
    encounter_start_pin::Target{"script event stack limit",0x1d97c8e,0x5,0x30a008430137487cULL},
    encounter_start_pin::Target{"script event handle and inline selection",0x1d97d06,0x63,0x6e9b115bc774f1b5ULL},
    encounter_start_pin::Target{"event argument bounds and payload",0x1651372,0x4b,0xff1c195cac2da09fULL},
    encounter_start_pin::Target{"script event name",0x1b8b241,0x10,0xf521120ed025d0caULL},
    encounter_start_pin::Target{"ordinary npc-died first argument",0x50575c,0x5a,0xb578be4e32dfca81ULL},
    encounter_start_pin::Target{"alternate npc-died first argument",0x505236,0x1a,0x7612613abddb795bULL}
};
inline bool Address(Id pointer,Id lastOffset){return pointer>=0x10000&&pointer<=UINTPTR_MAX-lastOffset;}

template<class Read> Id CurrentEvent(Id fiber,Read read){
    int top{};
    if(!Address(fiber,0x384)||!read(fiber+0x380,top)||top<0||top>=16)return 0;
    const Id frame=fiber+static_cast<unsigned>(top)*0x38;
    Id handle{},fallback{};
    std::uint32_t expected{};
    if(!read(frame+0x18,fallback)||!read(frame+0x20,handle)||!read(frame+0x28,expected))return 0;
    if(!handle||!expected)return fallback;
    Id process{};
    if(!Address(handle,0x10)||!read(handle+8,process))return 0;
    if(!process)return fallback;
    std::uint32_t actual{};
    if(!Address(process,0x230)||!read(process+0x94,actual))return 0;
    return actual==expected?process+0x100:fallback;
}
struct DeathActors {Id victim{},killer{};};
template<class Read> DeathActors CurrentDeath(Id fiber,Read read,bool readKiller){
    const Id event=CurrentEvent(fiber,read);
    Id name{};std::int16_t count{};encounter_start::Box victim{};
    if(!Address(event,0x130)||!read(event,name)||name!=NpcDied||!read(event+0x128,count)||
       count<1||count>16||!read(event+0x28,victim)||victim.tag!=7||!victim.payload)return {};
    DeathActors actors{victim.payload};
    if(readKiller&&count>=2){
        // Retail's brute and meatshield challenges compare event-arg-symbol(1) to player.
        std::array<encounter_start::Box,2> args{};
        if(read(event+0x28,args)&&args[0].tag==7&&args[0].payload==victim.payload&&args[1].tag==7)
            actors.killer=args[1].payload;
    }
    return CurrentEvent(fiber,read)==event?actors:DeathActors{};
}
template<class Read> Id DeathVictim(Id fiber,Read read){
    return CurrentDeath(fiber,read,false).victim;
}
enum class Kind { None,Start,Ordinal,Opening,Population,End,Release };
struct Event {
    Kind kind{};
    int value{},total{};
    Id npcDiedVictim{};
    bool operator==(const Event&) const=default;
};
inline const char* Name(Kind kind) {
    switch(kind){
    case Kind::Start:return "start";case Kind::End:return "end";case Kind::Ordinal:return "ordinal";
    case Kind::Opening:return "opening";case Kind::Population:return "population";case Kind::Release:return "release";default:return "unknown";
    }
}
inline Event Broadcast(Id event) {return {event==Start?Kind::Start:event==End?Kind::End:Kind::None};}
// Native send-event takes two raw StringIds, then pointers to boxed script arguments.
// Only the two stock Assault widget messages have the semantics recorded here.
using Boxes=std::array<encounter_start::Box,3>;
template<class Read> Event DecodeHud(std::span<const Id> args,Read read,Boxes* population=nullptr) {
    if(args.size()<2||args[1]!=Widget)return {};
    const bool ordinal=args[0]==UpdateWave;
    if(ordinal?args.size()!=4:(args[0]!=UpdateEnemies||args.size()!=5))return {};
    encounter_start::Box first{},last{};
    if(!args[2]||!args.back()||!read(args[2],first)||!read(args.back(),last)||
        first.tag!=encounter_start::IntTag||last.tag!=encounter_start::IntTag||first.payload>INT32_MAX)return {};
    const int value=static_cast<int>(first.payload);
    if(ordinal){
        if(!value||last.payload<first.payload||last.payload>INT32_MAX)return {};
        return {Kind::Ordinal,value,static_cast<int>(last.payload)};
    }
    encounter_start::Box opening{};
    if(!args[3]||!read(args[3],opening)||opening.tag!=encounter_start::BoolTag||opening.payload>1)return {};
    if(opening.payload==1){
        if(last.payload>INT32_MAX)return {};
        return {Kind::Opening,value,static_cast<int>(last.payload)};
    }
    if(last.payload!=UINT32_MAX&&last.payload!=UINT64_MAX)return {};
    if(population)*population={first,opening,last};
    return {Kind::Population,value,-1};
}
// The VM owns argv and its boxes. Replace only the first pointer during this call.
template<class Native> Id* ForwardCount(Native original,Id* out,const Id* argv,void* context,
                                       std::array<Id,5> args,encounter_start::Box first,int substitute){
    if(substitute>0){
        first.payload=static_cast<Id>(substitute);
        args[2]=reinterpret_cast<Id>(&first);
        argv=args.data();
    }
    return original(out,5,argv,context);
}
template<class Native> void SendZero(Native original,void* context,Boxes boxes){
    Id scratch{};
    const std::array<Id,5> args{UpdateEnemies,Widget,reinterpret_cast<Id>(&boxes[0]),
        reinterpret_cast<Id>(&boxes[1]),reinterpret_cast<Id>(&boxes[2])};
    original(&scratch,args.size(),args.data(),context);
}
struct Room {
    wave_spawns::Scope scope{};
    Id map{};
    bool host{};
    bool operator==(const Room&)const=default;
};
struct Row {Id serial{};Room room{};Event event{};Id tick{};int displayed{};Kind previous{},next{};int alive{-1},ordinal{};};
class Journal {
    static constexpr std::size_t Capacity=128;
    std::array<Row,Capacity> rows_{};
    Id count_{};
    std::mutex mutex_;
    Room guestRoom_{};
    Kind phase_{};
    int ordinal_{};
    int observedAlive_{-1};
public:
    bool MayBackfill(Id mode,Room room){
        if(!mode||!room.scope||!room.map||room.host)return false;
        if(mode!=Mode)return true;
        std::lock_guard lock(mutex_);
        return guestRoom_==room&&phase_==Kind::Opening;
    }
    void Add(Room room,Event event,Id tick=0,int substitute=0){
        if(!room.scope||!room.map||event.kind==Kind::None)return;
        std::lock_guard lock(mutex_);
        const Id serial=++count_;
        rows_[(serial-1)%Capacity]={serial,room,event,tick,substitute>0?substitute:event.value};
        if(room.host||event.kind==Kind::Release)return;
        if(room!=guestRoom_){guestRoom_=room;phase_=Kind::None;ordinal_=0;observedAlive_=-1;}
        const auto previous=phase_;
        const int previousOrdinal=ordinal_;
        if(event.kind==Kind::Start)observedAlive_=-1;
        if(event.kind==Kind::Opening||event.kind==Kind::Population)observedAlive_=event.value;
        switch(event.kind){
        case Kind::Start:case Kind::End:phase_=event.kind;ordinal_=0;break;
        case Kind::Ordinal:
            if(event.value!=ordinal_){ordinal_=event.value;phase_=Kind::Ordinal;}
            break;
        // The stock director reports opening population only after its own spawn request finishes.
        case Kind::Opening:if(phase_!=Kind::End)phase_=Kind::Opening;break;
        default:break;
        }
        if(previous!=phase_||previousOrdinal!=ordinal_){
            auto& row=rows_[(serial-1)%Capacity];
            row.previous=previous;row.next=phase_;row.alive=observedAlive_;
            row.ordinal=ordinal_?ordinal_:previousOrdinal;
        }
    }
    std::string Json(){
        std::array<Row,Capacity> rows;
        Id last;
        {std::lock_guard lock(mutex_);last=count_;rows=rows_;}
        std::ostringstream out;out<<"{\"total\":"<<last<<",\"history\":[";
        const Id first=last>Capacity?last-Capacity+1:1;
        for(Id serial=first;serial<=last;++serial){
            const auto& r=rows[(serial-1)%Capacity];const auto& room=r.room;
            if(serial!=first)out<<',';
            out<<"{\"serial\":"<<serial<<",\"hostBoot\":"<<room.scope.host<<",\"guestBoot\":"<<room.scope.guest
                <<",\"run\":"<<room.scope.run<<",\"encounter\":"<<room.scope.encounter<<",\"map\":"<<room.map
                <<",\"host\":"<<(room.host?"true":"false")<<",\"kind\":\""<<Name(r.event.kind)<<"\",\"tick\":"<<r.tick;
            if(r.event.kind==Kind::Ordinal||r.event.kind==Kind::Opening||r.event.kind==Kind::Population)
                out<<",\"value\":"<<r.event.value<<",\"total\":"<<r.event.total;
            if(r.event.kind==Kind::Opening||r.event.kind==Kind::Population||r.event.kind==Kind::Release)
                out<<",\"displayed\":"<<r.displayed;
            if(r.event.kind==Kind::Population&&r.event.npcDiedVictim)out<<",\"npcDiedVictim\":"<<r.event.npcDiedVictim;
            if(r.next!=Kind::None)
                out<<",\"guestPhaseFrom\":\""<<Name(r.previous)<<"\",\"guestPhaseTo\":\""<<Name(r.next)
                   <<"\",\"reason\":\""<<Name(r.event.kind)<<"\",\"ordinal\":"<<r.ordinal<<",\"alive\":"
                   <<(r.alive<0?"null":std::to_string(r.alive));
            out<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
}
