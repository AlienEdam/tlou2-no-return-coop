#pragma once
#include "impact_trace.hpp"
#include "enemy_evaluation.hpp"
#include "tw_player_paired.hpp"
#include "player_pose_math.hpp"
#include <mutex>
#include <optional>
#include <sstream>

namespace standalone::melee_camera_events {
namespace mem=native_join::native;
using Id=std::uint64_t;
using Direction=std::array<float,3>;
enum class Site : unsigned {Set,Reset,Direct0,Direct1,Direct2,Direct3,LookLock,Count};
enum class Seat : unsigned {Physical,Partner,Unknown,Count};
inline constexpr std::array SiteNames{"set","reset","direct-c248e2","direct-cb83c0","direct-ce95b4","direct-ec8ca9","look-lock"};
inline constexpr std::array SeatNames{"physical","partner","unknown"};
inline constexpr auto CameraHandles=0x92b6c10u, LocatorTypeBit=0x92b6ad8u;

// The retail indexed camera getter copies a BoundFrame from the camera component at +0x70.
// Its second 16 bytes are the world quaternion. Mirror the getter's validity reads only.
inline std::optional<Direction> PhysicalLook(mem::Handle physical){
    const auto player=mem::Resolve(physical);
    unsigned index{},bit{};
    if(!player||!mem::Read(player+0x5528,index)||index>1)return {};
    const auto slot=mem::game+CameraHandles+index*sizeof(mem::Handle);
    mem::Handle handle{},again{};
    if(!mem::Read(slot,handle))return {};
    const auto camera=mem::Resolve(handle);
    std::uintptr_t component{},type{},current{};
    std::uint8_t ready{},active{};
    Id mask{};
    player_math::Quaternion rotation{};
    if(!camera||!mem::Read(camera+0x88,component)||!component||
       !mem::Read(component+0x61,ready)||!ready||!mem::Read(component+0x62,active)||!active||
       !mem::Read(component+8,type)||!type||!mem::Read(mem::game+LocatorTypeBit,bit)||
       !mem::Read(type+0x28+sizeof(mask)*(bit/64),mask)||!(mask&(Id{1}<<(bit%64)))||
       !mem::Read(component+0x80,rotation)||!player_math::Unit(rotation)||
       !mem::Read(camera+0x88,current)||current!=component||!mem::Read(slot,again)||again!=handle||
       mem::Resolve(again)!=camera||mem::Seat(0)!=physical)return {};
    const auto forward=player_math::Rotate(rotation,{0,0,1,0});
    const auto length=std::sqrt(forward[0]*forward[0]+forward[1]*forward[1]+forward[2]*forward[2]);
    return Direction{forward[0]/length,forward[1]/length,forward[2]/length};
}
struct Participants {Id attacker{},defender{};};
inline Participants CurrentParticipants(std::uintptr_t requester){
    if(!requester)return {};
    const auto action=tw_player_paired::detail::Observe(mem::game,requester,true);
    if(action.state==tw_player_paired::State::Unverified||!action.action.live)return {};
    std::array<mem::Handle,2> roles{};
    if(!mem::Read(action.action.live+0x1108,roles))return {};
    const auto a=mem::Resolve(roles[0]),d=mem::Resolve(roles[1]);
    if(requester!=a&&requester!=d)return {};
    return {guest_combat::Identify(a).id,guest_combat::Identify(d).id};
}
struct Event {
    Id tick{},afterTick{},serial{},physicalActor{},requester{},target{};
    std::uint32_t physicalGeneration{};
    Participants pair{};
    std::optional<Direction> before,after;
    Site site{};Seat seat{Seat::Unknown};
    bool skipped{},paired{},host{};
    Id failedEncounter{};
};
struct Decision {
    Event event;mem::Handle physical;
    camera_history::Details detail{};
    Id manager{},selector{},action{},eventRow{},definition{},callback{},third{};
    unsigned tested{};
    void Request(void* camera,const char* caller,unsigned line,const void* choice,const void* blend,const void* start){
        manager=reinterpret_cast<Id>(camera);detail.line=line;
        const auto source=reinterpret_cast<Id>(caller);
        if(source>mem::game&&source-mem::game<0x4000000)detail.source=source-mem::game;
        detail.descriptor=reinterpret_cast<Id>(choice);detail.blend=reinterpret_cast<Id>(blend);
        detail.start=reinterpret_cast<Id>(start);
    }
};
inline Decision Begin(Site site,std::uintptr_t requester,Participants pair){
    Decision decision{};
    auto& e=decision.event;e.site=site;e.tick=GetTickCount64();e.pair=pair;
    decision.physical=mem::Seat(0);
    const auto physical=mem::Resolve(decision.physical);
    const auto partner=mem::Player(1);
    e.paired=enemies::worldActive.load()&&native_join::shared.actorAllowed.load();
    e.host=guest_combat::activeHost.load();
    e.physicalActor=guest_combat::Identify(physical).id;e.physicalGeneration=decision.physical.generation;
    e.requester=guest_combat::Identify(requester).id;
    if(e.requester&&physical!=partner){
        if(requester==physical)e.seat=Seat::Physical;
        else if(requester==partner)e.seat=Seat::Partner;
    }
    if(e.requester&&e.requester==pair.attacker)e.target=pair.defender;
    else if(e.requester&&e.requester==pair.defender)e.target=pair.attacker;
    e.before=PhysicalLook(decision.physical);
    return decision;
}
inline Decision Begin(Site site,std::uintptr_t requester){
    return Begin(site,requester,CurrentParticipants(requester));
}
inline Decision Script(Id owner,Participants pair){
    std::uintptr_t requester{};
    if(owner==r21_enemy_evaluation::PlayerId)requester=mem::Player(0);
    if(owner==r21_enemy_evaluation::PartnerId)requester=mem::Player(1);
    auto d=Begin(Site::LookLock,requester,pair);
    // Preserve the callback's own identity even when its actor has no current local seat.
    if(owner&&d.event.requester!=owner){
        d.event.requester=owner;d.event.seat=Seat::Unknown;
        d.event.target=owner==pair.attacker?pair.defender:owner==pair.defender?pair.attacker:0;
    }
    return d;
}
inline constexpr unsigned PerBucket=8;
class Journal {
    struct Bucket {std::array<Event,PerBucket> rows{};Id count{};};
    static constexpr auto GeneralBuckets=SiteNames.size()*SeatNames.size()*2;
    // Retain the failure premise through the later generic requests on the way to the hideout.
    using Buckets=std::array<Bucket,GeneralBuckets+2>;
    mutable std::mutex lock_;
    Buckets buckets_{};
    Id total_{};
    static void LookJson(std::ostream& out,const std::optional<Direction>& look){
        if(look)out<<'['<<(*look)[0]<<','<<(*look)[1]<<','<<(*look)[2]<<']';
        else out<<"null";
    }
public:
    void Add(Event e){
        const auto group=e.failedEncounter?GeneralBuckets:(static_cast<unsigned>(e.site)*SeatNames.size()+static_cast<unsigned>(e.seat))*2;
        const auto i=group+(e.target?1:0);
        std::lock_guard guard(lock_);
        auto& b=buckets_[i];e.serial=++total_;b.rows[b.count++%PerBucket]=e;
    }
    std::string Json()const{
        // Formatting runs on the status worker after releasing the journal lock.
        Buckets snapshot;Id total;
        {std::lock_guard guard(lock_);snapshot=buckets_;total=total_;}
        std::ostringstream out;out<<"{\"total\":"<<total<<",\"perBucket\":"<<PerBucket<<",\"events\":[";
        bool comma=false;
        for(const auto& b:snapshot){
            for(Id i=b.count>(Id)PerBucket?b.count-PerBucket:0;i<b.count;++i){
                const auto& e=b.rows[i%PerBucket];
                if(comma)out<<',';comma=true;
                const auto id=[&](Id value){if(value)out<<value;else out<<"null";};
                out<<"{\"serial\":"<<e.serial<<",\"tick\":"<<e.tick<<",\"afterTick\":"<<e.afterTick
                   <<",\"site\":\""<<SiteNames[static_cast<unsigned>(e.site)]<<"\",\"decision\":\""<<(e.skipped?"skipped":"stock")
                   <<"\",\"localPlayer\":\""<<(e.paired?(e.host?"P1":"P2"):"unknown")<<"\",\"role\":\""
                   <<SeatNames[static_cast<unsigned>(e.seat)]<<"\",\"physicalActor\":";id(e.physicalActor);
                out<<",\"physicalGeneration\":";id(e.physicalGeneration);out<<",\"requester\":";id(e.requester);
                out<<",\"target\":";id(e.target);out<<",\"attacker\":";id(e.pair.attacker);out<<",\"defender\":";id(e.pair.defender);
                if(e.failedEncounter)out<<",\"reason\":\"failed run partner active camera\",\"failedEncounter\":"<<e.failedEncounter;
                else if(e.skipped&&e.seat==Seat::Partner&&e.site!=Site::LookLock)out<<",\"reason\":\"displayed partner camera\"";
                out<<",\"lookBefore\":";LookJson(out,e.before);out<<",\"lookAfter\":";LookJson(out,e.after);out<<'}';
            }
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
inline void Finish(Decision& decision,bool skipped,bool returned=false,impact::Row* deferredCamera=nullptr){
    const auto error=GetLastError();
    auto& e=decision.event;e.after=PhysicalLook(decision.physical);e.afterTick=GetTickCount64();e.skipped=skipped;
    journal.Add(e);
    const auto site=e.site==Site::Set?impact::Site::Set:e.site==Site::Reset?impact::Site::Reset:
        e.site==Site::LookLock?impact::Site::Lock:impact::Site::Direct;
    constexpr std::array<Id,7> callers{0xeb828b,0xeb82e1,0xc248e2,0xcb83c0,0xce95b4,0xec8ca9,0x135693d};
    auto row=impact::Begin(site,callers[unsigned(e.site)]);row.seat=unsigned(e.seat==Seat::Unknown?0:e.seat==Seat::Physical?1:2);
    row.cast.ids[0]=e.pair.attacker;row.cast.ids[1]=e.pair.defender;
    row.known=!skipped&&(site==impact::Site::Reset||site==impact::Site::Set||site==impact::Site::Direct);
    row.result=returned;
    row.subject=e.requester;row.skipped=skipped;row.target=e.target;
    row.reason=e.seat==Seat::Physical?impact::Reason::Local:skipped?impact::Reason::Partner:impact::Reason::Unknown;
    if(camera_history::On()){
        auto copy=row;
        if(decision.manager){
            copy.manager=decision.manager;copy.selector=decision.selector;
            if(copy.seat==1||copy.seat==2)copy.index=copy.indices[copy.seat-1];
        }
        if(decision.action){
            if(copy.cast.action!=decision.action){
                const auto seats=copy.cast.seats;const auto lives=copy.cast.lives;
                copy.cast={};copy.cast.seats=seats;copy.cast.lives=lives;
                copy.cast.ids={e.pair.attacker,e.pair.defender,decision.third};
            }
            copy.cast.action=decision.action;copy.cast.row=decision.eventRow;copy.cast.definition=decision.definition;
            copy.function=decision.callback;copy.role=impact::Role(decision.tested);
        }
        copy.known=!skipped;copy.result=decision.detail.returned;
        if(deferredCamera)*deferredCamera=copy;
        else camera_history::Capture(copy,e.seat==Seat::Partner,false,site==impact::Site::Reset,decision.detail);
    }
    impact::Save(row,e.seat==Seat::Partner,false,site==impact::Site::Reset,{},true);SetLastError(error);
}
}
