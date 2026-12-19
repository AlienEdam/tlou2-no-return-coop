#pragma once
#include "ordinary_frame.hpp"
#include <windows.h>
#include <atomic>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace standalone::rescue_alignment {
using U=std::uint64_t;
inline std::atomic<bool> enabled{true};
struct Row {
    U utc{},tick{},frame{},scope{},grab{},press{},sequence{},clip{},age{},detail{};
    unsigned role{3},flags{};
    float phase{-1},xyzq[7]{};
    char event[32]{},reason[64]{};
    template<size_t N> static void Text(char (&to)[N],const char* s){
        if(s)for(size_t i=0;i+1<N&&s[i];++i)to[i]=s[i];
    }
    Row(const char* name="",unsigned who=3,const char* why=nullptr):role(who){
        Text(event,name);Text(reason,why);
    }
    void Pose(const float* p,const float* q){
        float norm{};
        for(int i=0;i<3;++i)if(!std::isfinite(p[i]))return;
        for(int i=0;i<4;++i)norm+=q[i]*q[i];
        if(!(norm>.5f&&norm<1.5f))return;
        std::memcpy(xyzq,p,12);std::memcpy(xyzq+3,q,16);flags|=1;
    }
    template<class T> void Pose(const T& p){Pose(p.position.data(),p.rotation.data());}
};
static_assert(sizeof(Row)==216);
struct Scene {
    U scope{},grab{},spawner{},occurrence{},seen{};
    bool victim{},host{};
    std::array<U,3> body{},entity{};
};
struct ErrorGuard {
    DWORD value=GetLastError();
    ~ErrorGuard(){SetLastError(value);}
};
inline constexpr U HistoryMs=1600, TailMs=400;
struct Journal {
    SRWLOCK lock=SRWLOCK_INIT;
    static constexpr unsigned Capacity=32768,History=4096;
    struct Batch {Row rows[Capacity];unsigned size{};};
    Batch batches[2];
    Row history[History];
    Scene scene{};
    std::array<std::atomic<U>,3> bodies{},rigs{};
    U Match(U value,bool rig=false)const{
        if(!value||!watching.load(std::memory_order_relaxed))return 0;
        for(unsigned i=0;i<3;++i)if((rig?rigs:bodies)[i].load(std::memory_order_relaxed)==value)
            return bodies[i].load(std::memory_order_relaxed);
        return 0;
    }
    U press{},until{},first{},count{},intro{};
    unsigned index{};
    std::atomic<U> watching{},busy{},full{},expired{},failed{},written{},overrun{};
    std::atomic<bool> capped{};
    struct Guard {
        SRWLOCK* p;
        explicit Guard(SRWLOCK& s):p(TryAcquireSRWLockExclusive(&s)?&s:nullptr){}
        ~Guard(){if(p)ReleaseSRWLockExclusive(p);}
    };
    void Bind(const Scene& s){
        if(!enabled)return;
        Guard guard(lock);
        if(!guard.p){++busy;return;}
        if(s.scope!=scene.scope||s.grab!=scene.grab||s.spawner!=scene.spawner||s.occurrence!=scene.occurrence){
            press=until=count=first=intro=0;
        }
        for(unsigned i=0;i<3;++i){
            if(scene.body[i]!=s.body[i])rigs[i]=0;
            bodies[i]=s.body[i];
        }
        scene=s;watching=s.grab;
    }
    void Target(U scope,U grab,U occurrence,U spawner,const Row& source){
        if(!watching||!enabled)return;
        Row r=source;r.scope=scope;r.grab=grab;
        Add(r,0,false,false,0,spawner,occurrence);
    }
    void Append(const Row& r){
        auto& b=batches[index];
        if(capped){++expired;return;}
        if(b.size==Capacity){++full;return;}
        b.rows[b.size++]=r;
    }
    // All producers use a single try. No pointer in a row survives its call.
    void Add(Row r,U actor=0,bool entity=false,bool trigger=false,U life=0,U spawner=0,U occurrence=0){
        if(!enabled||!watching.load(std::memory_order_relaxed))return;
        ErrorGuard error;
        Guard guard(lock);
        if(!guard.p){++busy;return;}
        if(!scene.grab||(r.scope&&scene.scope!=r.scope)||(r.grab&&scene.grab!=r.grab))return;
        if(spawner&&(scene.spawner!=spawner||scene.occurrence!=occurrence))return;
        if(actor){
            const auto& ids=entity?scene.entity:scene.body;
            unsigned i{};
            while(i<3&&ids[i]!=actor)++i;
            if(i==3)return;
            r.role=i;
        }
        FILETIME stamp{};GetSystemTimePreciseAsFileTime(&stamp);
        r.utc=(U(stamp.dwHighDateTime)<<32)|stamp.dwLowDateTime;
        r.frame=ordinary_transition::Frame();r.tick=GetTickCount64();
        if(r.tick>scene.seen+HistoryMs&&r.tick>until){watching=0;return;}
        r.scope=scene.scope;r.grab=scene.grab;
        r.flags|=(scene.victim?2u:0u)|(scene.host?4u:0u);
        if(trigger&&r.press&&(!press||r.tick>until||press==r.press||r.detail==2||r.detail==5||r.detail==6)){
            if(press!=r.press||r.tick>until){
                press=r.press;intro=0;
                for(U i=first;i<count;++i){
                    auto& old=history[i%History];
                    if(old.tick+HistoryMs<r.tick)continue;
                    old.press=press;old.flags|=8;Append(old);
                }
                first=count=0;
            }
            if((r.detail==5||r.detail==6)&&r.clip)intro=r.clip;
            until=r.tick+life;
        }
        if(press&&r.tick<=until){
            if(!r.press)r.press=press;
            Append(r);
        }else if(!r.press){
            if(count-first==History){
                if(history[first%History].tick+HistoryMs>=r.tick)++overrun;
                ++first;
            }
            history[count++%History]=r;
        }
    }
    Batch* Take(){
        Guard guard(lock);
        if(!guard.p||!batches[index].size)return nullptr;
        auto* out=&batches[index];index^=1;batches[index].size=0;
        return out;
    }
    U Lost()const{return busy+full+expired+failed+overrun;}
    std::string Json()const{
        return "{\"enabled\":"+std::to_string(int(enabled.load()))+",\"written\":"+std::to_string(written)+
            ",\"lost\":"+std::to_string(Lost())+",\"busy\":"+std::to_string(busy)+",\"full\":"+std::to_string(full)+
            ",\"historyOverflow\":"+std::to_string(overrun)+",\"writeFailed\":"+std::to_string(failed)+
            ",\"afterCap\":"+std::to_string(expired)+",\"capped\":"+std::to_string(int(capped.load()))+"}";
    }
};
inline Journal journal;
inline bool Watching(){return enabled.load(std::memory_order_relaxed)&&journal.watching.load(std::memory_order_relaxed);}
template<class T> void Value(const char* event,U body,const T& pose,bool ok=true,U seq=0,U age=0,U info=0){
    if(!body||!Watching()||!journal.Match(body))return;
    Row r(event,3,ok?"accepted":"refused");r.Pose(pose);r.sequence=seq;r.age=age;r.detail=info;
    journal.Add(r,body);
}
inline void Raw(const char* event,U body,const float* p,U info=0){
    if(!body||!Watching()||!journal.Match(body))return;
    Row r(event);r.Pose(p,p+4);r.detail=info;journal.Add(r,body);
}
}
