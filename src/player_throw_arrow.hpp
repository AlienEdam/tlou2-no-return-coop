// Adapted from Twelve Weeks tools/ext/expbow2013.c, GPL-3.0-only.
#pragma once
#include "player_throw_impact.hpp"
#include <bit>
#include <mutex>
#include <ostream>

namespace standalone::player_throw_arrow {
namespace shot=player_shots;
namespace impact=player_throw_impact;
namespace ident=r15_audio::identity;
using Id=shot::Id;
using Ptr=std::uintptr_t;
using Pin=tw_player_inputs::detail::Pin;
using Native=Id*(__fastcall*)(Id*,Id,const Id*,void*);
inline constexpr Pin Script{"spawn-explosion script record",0x428b40,0x469,0x32d17c1276158860ULL};
inline constexpr Id Player=0x4580fab03b7eb9c0ULL,DefaultRadius=0xbf800000u;
inline Native original{};
inline std::atomic<Id> nextNumber{},ownerSpawns{},peerSpawns{},covered{},failed{};

inline bool Bow(Id item){
    // Retail weapon art used by player archers, plus Twelve Weeks' bow-explosive.
    constexpr auto hashed=[](std::string_view s){
        Id v=14695981039346656037ULL;for(const auto c:s)v=(v^static_cast<unsigned char>(c))*1099511628211ULL;return v;
    };
    constexpr std::array bows{hashed("bow-ellie"),hashed("bow-joel"),hashed("bow-lev"),hashed("crossbow"),
        hashed("bow-scar"),hashed("bow-scar-explosive"),hashed("bow-explosive"),hashed("t2r-launcher")};
    return !item||std::find(bows.begin(),bows.end(),item)!=bows.end();
}
// The game asks this filter about every body a shot meets. For a player's shot it
// skips friendly NPCs, so a companion never stops an arrow. The partner is a player
// body, which the game does not know as a companion.
inline constexpr Pin Contact{"shot contact filter",0x1150e90,0xff,0x3107a1235e9334b9ULL};
inline constexpr Ptr ArrowFilter=0x2db2d90,FromPlayer=8,HitBody=0x38;
using Accept=bool(__fastcall*)(Ptr,Ptr);
inline Accept originalAccept{};
inline std::atomic<Ptr> image{};
enum class What {Passed,Met,Burst};
struct Touch {Id tick{},body{};What what{};shot::Vec point{};};
// The last things this player's arrows met, and where they burst.
struct Journal {
    std::mutex lock;std::array<Touch,64> rows{};Id total{},passed{};
    void Add(const Touch& t){
        std::lock_guard guard(lock);
        if(t.what==What::Passed)++passed;
        // A flying arrow asks again every frame. One row per body is enough.
        if(total&&t.what!=What::Burst){
            const auto& last=rows[(total-1)%rows.size()];
            if(last.what==t.what&&last.body==t.body&&t.tick-last.tick<500)return;
        }
        rows[total++%rows.size()]=t;
    }
    void Json(std::ostream& out){
        std::lock_guard guard(lock);
        constexpr std::array names{"passed partner","met body","burst"};
        out<<"{\"passedPartner\":"<<passed<<",\"total\":"<<total<<",\"rows\":[";
        const Id first=total>rows.size()?total-rows.size():0;
        for(Id i=first;i<total;++i){
            const auto& t=rows[i%rows.size()];
            out<<(i==first?"":",")<<"["<<t.tick<<",\""<<names[static_cast<unsigned>(t.what)]<<"\",\""<<t.body<<"\","
               <<t.point[0]<<','<<t.point[1]<<','<<t.point[2]<<']';
        }
        out<<"]}";
    }
};
inline Journal journal;
// Only this player's arrows, and only while both bodies are bound.
inline bool PassesPartner(Ptr filter,Ptr hit,Id now){
    Ptr table{};std::uint8_t player{};
    if(!filter||!hit||!image||!ident::Read(filter,table)||table!=image.load()+ArrowFilter||
       !ident::Read(filter+FromPlayer,player)||player!=1)return false;
    const auto body=ident::Handle(hit+HitBody);
    if(!body||!shot::channel.Current(now).Fresh(now))return false;
    const auto bodies=shot::channel.Bodies(now);
    const bool partner=bodies&&body==bodies.remote;
    journal.Add({now,body.id,partner?What::Passed:What::Met});
    return partner;
}
inline bool __fastcall AcceptHook(Ptr filter,Ptr hit){
    if(!originalAccept(filter,hit))return false;
    const auto saved=GetLastError();const bool pass=PassesPartner(filter,hit,GetTickCount64());
    SetLastError(saved);return !pass;
}
enum class Seat {Unknown,Local,Peer};
inline Seat Owner(Id key,const shot::BodyPair& bodies){
    if(!bodies||!key)return Seat::Unknown;
    if(key==bodies.remote.id)return Seat::Peer;
    return key==Player||key==bodies.local.id?Seat::Local:Seat::Unknown;
}
inline bool Shape(const std::array<Id,9>& a){
    return a[0]&&a[1]==shot::ArrowExplosion&&!a[2]&&!a[3]&&static_cast<std::uint32_t>(a[4])==DefaultRadius&&
        Bow(a[5])&&a[6]&&!a[7]&&!a[8];
}
inline shot::Event Event(Id number,Id bow,const shot::Vec& position){
    shot::Event e;e.kind=shot::Kind::ArrowBurst;e.cue=shot::ArrowExplosion;e.joint=bow;e.objectId=number;e.distance=-1.f;e.start=position;return e;
}
using Args=std::array<Id,9>;
inline Args Arguments(const shot::Event& e,Id owner,const std::array<float,4>& point){
    return {reinterpret_cast<Ptr>(point.data()),e.cue,0,0,DefaultRadius,e.joint,owner,0,0};
}
inline Id* __fastcall Hook(Id* out,Id count,const Id* argv,void* vm){
    const auto prior=GetLastError();
    if(!original)return out;
    const auto pass=[&]{SetLastError(prior);return original(out,count,argv,vm);};
    Args a{};shot::Vec position{};
    if(!out||!vm||count!=a.size()||!shot::channel.Enabled()||!ident::Read(reinterpret_cast<Ptr>(argv),a)||
       !Shape(a)||!ident::Read(static_cast<Ptr>(a[0]),position)||!shot::Bounded(position,100000.f))return pass();
    const auto now=GetTickCount64();const auto ctx=shot::channel.Current(now);const auto bodies=shot::channel.Bodies(now);
    const auto seat=Owner(a[6],bodies);
    if(!ctx.Fresh(now)||ctx.scene!=native_join::Scene::Encounter||!ident::Resolve(bodies.local)||!ident::Resolve(bodies.remote)||
       seat==Seat::Unknown)return pass();
    if(seat==Seat::Peer){++covered;*out=0;SetLastError(prior);return out;}
    const auto e=Event(++nextNumber,a[5],position);
    journal.Add({now,bodies.local.id,What::Burst,position});
    impact::ScriptExplosionScope attribution(ctx,bodies.local,e.cue,e.objectId,now,e.joint);
    auto* result=pass();const auto after=GetLastError();
    if(result==out&&*out&&*out!=UINT64_MAX&&attribution.Created()&&shot::channel.Publish(ctx,e,GetTickCount64()))++ownerSpawns;
    SetLastError(after);return result;
}
inline bool Install(Ptr base){
    if(!base||!tw_player_inputs::detail::Matches(base,Script)||!tw_player_inputs::detail::Matches(base,Contact))return false;
    image=base;
    if(!originalAccept&&MH_CreateHook(reinterpret_cast<void*>(base+Contact.rva),reinterpret_cast<void*>(&AcceptHook),
                                      reinterpret_cast<void**>(&originalAccept))!=MH_OK)return false;
    return original||MH_CreateHook(reinterpret_cast<void*>(base+Script.rva),reinterpret_cast<void*>(&Hook),reinterpret_cast<void**>(&original))==MH_OK;
}
inline bool Invoke(const Args& a,void* vm){
    Id out{};__try{return original(&out,a.size(),a.data(),vm)==&out&&out&&out!=UINT64_MAX;}
    __except(NR_FREEZE_FILTER(133, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline shot::Presentation Present(const shot::Event& e,const shot::BodyPair& bodies,void* vm,Id now){
    using Result=shot::Presentation;
    if(e.kind!=shot::Kind::ArrowBurst||!shot::Valid(e)||!Bow(e.joint))return Result::Dropped;
    const auto ctx=shot::channel.Current(now);
    if(!vm||!original||!ctx.Fresh(now)||ctx.scene!=native_join::Scene::Encounter||
       shot::channel.Bodies(now)!=bodies||!ident::Resolve(bodies.local)||!ident::Resolve(bodies.remote))return Result::Pending;
    alignas(16) const std::array<float,4> point{e.start[0],e.start[1],e.start[2],1.f};
    const auto args=Arguments(e,bodies.remote.id,point);
    impact::ScriptExplosionScope attribution(ctx,bodies.remote,e.cue,e.objectId,now,e.joint);
    const auto saved=GetLastError();const auto spawned=Invoke(args,vm)&&attribution.Created();SetLastError(saved);
    if(spawned){++peerSpawns;return Result::Played;}++failed;return Result::Dropped;
}
}
