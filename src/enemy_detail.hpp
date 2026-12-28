#pragma once
#include "player_throw_impact.hpp"
#include "row_log.hpp"

// The game animates a set number of enemies, the ones nearest its own player.
// It hides the rest and stops their animation (NpcManager::UpdateAnimLods). With
// a partner that count is easily passed, and an enemy far from the host can stand
// in front of the partner: the host then has no movement to send, and the
// partner sees it freeze. While both players are in an encounter, the answer to
// "may this enemy be hidden?" is no. The game then gives it its lowest visible
// level, the same as it does for an enemy with a role in the fight.
namespace standalone::enemy_detail {
using Ptr=std::uintptr_t;
using Id=std::uint64_t;
namespace ident=r15_audio::identity;
inline constexpr Ptr MayHide=0x4f7d20,MayHideCall=0x4b948f;
using MayHideFn=bool(__fastcall*)(Ptr);
struct Row {Id first{},last{},enemy{},times{};};
// One row for each stretch in which the game would have hidden an enemy.
struct Journal {
    RowLog<Row,128> log;std::atomic<Id> kept{};
    void Add(Id now,Id enemy){
        ++kept;
        log.Write([&](auto& d){
            const Id oldest=d.total>d.rows.size()?d.total-d.rows.size():0;
            for(Id i=d.total;i-->oldest;){
                auto& r=d.rows[i%d.rows.size()];
                if(r.enemy!=enemy)continue;
                if(now-r.last>500)break;
                r.last=now;++r.times;return;
            }
            log.Push(d,{now,now,enemy,1});
        });
    }
    void Json(std::ostream& out){
        out<<"{\"kept\":"<<kept.load()<<',';
        log.Json(out,[&](const Row& r){out<<'['<<r.first<<','<<r.last<<",\""<<r.enemy<<"\","<<r.times<<']';});
        out<<'}';
    }
};
inline Journal journal;
inline MayHideFn stock{};

inline bool TogetherInEncounter(Id now){
    const auto ctx=player_shots::channel.Current(now);
    return ctx.Fresh(now)&&ctx.scene==native_join::Scene::Encounter&&bool(player_shots::channel.Bodies(now));
}
inline bool __fastcall Hook(Ptr npc){
    if(!stock(npc))return false;
    const auto error=GetLastError();const Id now=GetTickCount64();
    const bool keep=TogetherInEncounter(now);
    if(keep)journal.Add(now,ident::BodyOf(npc).id);
    SetLastError(error);return !keep;
}
inline bool Prepare(Ptr base){
    // retail::human_fire::Pins, already matched, cover the function and its call.
    if(!base)return false;
    stock=reinterpret_cast<MayHideFn>(base+MayHide);
    return MH_CreateCallHook(reinterpret_cast<void*>(base+MayHideCall),reinterpret_cast<void*>(stock),
                             reinterpret_cast<void*>(&Hook))==MH_OK;
}
}
