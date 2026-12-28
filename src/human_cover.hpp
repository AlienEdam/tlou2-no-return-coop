#pragma once
#include "human_fire_native.hpp"

// Some humans pick cover by "the player": how far away, how high, and which way
// the cover faces. The game fills that point with the host's player even while
// the enemy fights the partner, so its cover protected it from the wrong side.
namespace standalone::human_cover {
using human_fire::Ptr;
using human_fire::Id;
namespace mem=native_join::native;
namespace ev=r21_enemy_evaluation;
inline constexpr Ptr Refresh=0x2d11b0,RefreshCall=0x4ec1bd,WorldPoint=0x133db30,BodyFrame=0x100;
// Stored points in the enemy's snapshot, and the bits that say they are filled.
inline constexpr Ptr Filled=0x590,TargetPoint=0x5a0,PlayerPoint=0x610;
inline constexpr unsigned HasTarget=1,HasPlayer=0x80;
using Point=std::array<float,4>;
using RefreshFn=void(__fastcall*)(Ptr,Ptr);
using WorldFn=void*(__fastcall*)(Ptr,void*);

inline bool Good(const Point& p){
    return std::all_of(p.begin(),p.begin()+3,[](float v){return std::isfinite(v)&&std::abs(v)<100000.f;});
}
struct Row {
    Id tick{},enemy{};int selected{};bool corrected{};
    Point believed{},p1{},p2{};
};
// One row a second for each fighting human, and one whenever its choice changes.
struct Journal {
    std::mutex lock;std::array<Row,512> rows{};std::array<Row,48> last{};Id total{},corrections{};
    void Add(const Row& r){
        std::lock_guard guard(lock);
        corrections+=r.corrected;
        auto* slot=&last[0];
        for(auto& s:last){if(s.enemy==r.enemy){slot=&s;break;}if(s.tick<slot->tick)slot=&s;}
        if(slot->enemy==r.enemy&&slot->selected==r.selected&&slot->corrected==r.corrected&&r.tick-slot->tick<1000)return;
        *slot=r;rows[total++%rows.size()]=r;
    }
    void Json(std::ostream& out){
        std::lock_guard guard(lock);
        const auto point=[&](const Point& p){out<<",["<<p[0]<<','<<p[1]<<','<<p[2]<<']';};
        out<<"{\"corrected\":"<<corrections<<",\"total\":"<<total<<",\"rows\":[";
        const Id first=total>rows.size()?total-rows.size():0;
        for(Id i=first;i<total;++i){
            const auto& r=rows[i%rows.size()];
            out<<(i==first?"":",")<<"["<<r.tick<<",\""<<r.enemy<<"\","<<r.selected<<','<<int(r.corrected);
            point(r.believed);point(r.p1);point(r.p2);out<<']';
        }
        out<<"]}";
    }
};
inline Journal journal;

inline bool Write(Ptr at,const Point& p){
    __try{std::memcpy(reinterpret_cast<void*>(at),&p,sizeof(p));return true;}
    __except(NR_FREEZE_FILTER(295, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Where(WorldFn world,Ptr body,Point& out){
    alignas(32) std::array<float,8> place{};
    __try{world(body+BodyFrame,place.data());}
    __except(NR_FREEZE_FILTER(296, EXCEPTION_EXECUTE_HANDLER)){return false;}
    std::memcpy(out.data(),place.data(),sizeof(out));return Good(out);
}
// The snapshot is already filled by the game. Change its player point only when
// this enemy's own selected target is proved to be the partner.
inline bool Correct(Ptr base,Ptr snapshot,const ev::Subject& who,WorldFn world,Row& row){
    unsigned filled{};
    if(!snapshot||!mem::Read(snapshot+Filled,filled))return false;
    human_fire::Decision d{};
    const auto contacts=human_fire::Snapshot(base,who,d);
    row.selected=d.selected;
    if(filled&HasTarget)mem::Read(snapshot+TargetPoint,row.believed);
    if(filled&HasPlayer)mem::Read(snapshot+PlayerPoint,row.p1);
    if(!Where(world,who.partner.body,row.p2))return false;
    if(!(filled&HasPlayer)||d.selected!=2||d.contactTarget!=2||!human_fire::StillSelected(base,who,contacts))return false;
    return row.corrected=Write(snapshot+PlayerPoint,row.p2);
}
inline void __fastcall Hook(Ptr npc,Ptr snapshot){
    reinterpret_cast<RefreshFn>(mem::game+Refresh)(npc,snapshot);
    const auto error=GetLastError();
    human_fire::Frame f{};runner_approach::Subject life{};Row row{};row.tick=GetTickCount64();
    if(human_fire::Scope(f,npc,row.tick,f.who,life)){
        row.enemy=f.who.enemy.id;
        Correct(mem::game,snapshot,f.who,reinterpret_cast<WorldFn>(mem::game+WorldPoint),row);
        if(row.selected==1||row.selected==2)journal.Add(row);
    }
    SetLastError(error);
}
inline bool Prepare(Ptr base){
    return base&&MH_CreateCallHook(reinterpret_cast<void*>(base+RefreshCall),reinterpret_cast<void*>(base+Refresh),
                                   reinterpret_cast<void*>(&Hook))==MH_OK;
}
}
