#pragma once
#include "result_trace.hpp"
#include <windows.h>
#include <array>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <string>

namespace standalone::shield_trace {
using U=std::uint64_t;
using Point=std::array<float,3>;
enum Kind : unsigned { Room=1,Physical,Victim,Player,Writer,Gun,Stage,Owner,Received,Request,Returned,Commit,Contact,Selected,ConfirmedDeath,LossTable };
inline std::atomic<U> lostByKind[LossTable]{};
enum Answer : unsigned { Unknown,No,Yes };
// Fixed wire layout for the local evidence file only. No addresses or pointers.
struct Row {
    U tick{},scope{},frame{},actor{},peer{},a{},b{},c{},d{},e{},f{},g{};
    unsigned kind{},generation{},flags{},present{};
    std::array<Point,4> positions{};
    template<class V> void PointAt(unsigned i,const V& v){
        for(unsigned j=0;j<3;++j)if(!std::isfinite(v[j]))return;
        std::copy_n(v.begin(),3,positions[i].begin());present|=1u<<i;
    }
};
static_assert(sizeof(Row)==160);
inline std::atomic<bool> enabled{},verified{};
inline std::atomic<U> scope{},published{},filtered{},attempts{},dropped{},truncated{},written{},diskLost{},invalid{},gaps{};
inline std::atomic<U> contention{},full{},overflow{},detailUntil{};
inline void Lose(const Row& r){
    if(r.kind&&r.kind<LossTable&&r.kind!=Commit)++lostByKind[r.kind];
}
inline bool Detail(const Row& r){return r.kind==Writer||(r.kind==Returned&&!r.c);}
inline std::atomic<unsigned> ioError{},producers{};
inline void Text(char* dst,size_t N,const char* s){
    if(!s)return;
    size_t j=0;for(;j+1<N&&s[j];++j)dst[j]=s[j];
    if(s[j])++truncated;
}
// Producers never wait, allocate or call a sink. The consumer copies a batch
// under the same flag and releases it before doing any file work.
template<size_t N> struct Queue {
    std::array<Row,N> rows{};
    std::atomic_flag busy{};
    size_t head{},size{};unsigned order{};
    bool Push(const Row& r){
        if(busy.test_and_set(std::memory_order_acquire)){++contention;return false;}
        const bool ok=size<N-(Detail(r)?N/4:0);
        if(!ok)++full;
        if(ok){auto& dst=rows[(head+size++)%N];dst=r;dst.present|=++order<<4;}
        busy.clear(std::memory_order_release);return ok;
    }
    size_t Take(Row* out,size_t limit){
        if(busy.test_and_set(std::memory_order_acquire))return 0;
        const auto n=(std::min)(limit,size);
        for(size_t i=0;i<n;++i)out[i]=rows[(head+i)%N];
        head=(head+n)%N;size-=n;busy.clear(std::memory_order_release);
        return n;
    }
};
inline Queue<16384> queue;
inline bool Thin(const Row& r,U until){
    return Detail(r)&&r.tick>until&&(r.a*11400714819323198485ULL>>61);
}
inline void Put(Row& r,Kind kind,const char* label=nullptr,const char* reason=nullptr){
    if(result_trace::Closing())return;
    ++producers;
    struct Exit {~Exit(){--producers;}} exit;
    if(!enabled)return;
    if(!r.scope)r.scope=scope.load();
    if(!r.scope)return;
    if(!r.tick)r.tick=GetTickCount64();
    r.kind=kind;
    if(label){auto p=reinterpret_cast<char*>(&r.positions);Text(p,20,label);Text(p+20,28,reason);}
    ++attempts;
    if(kind==Stage||(kind==Physical&&(r.flags&3)==Yes))detailUntil=r.tick+8000;
    if(Thin(r,detailUntil)){++filtered;return;}
    if(ioError.load()){Lose(r);++diskLost;}
    else if(!queue.Push(r)){Lose(r);++dropped;}
}
inline std::atomic<U> marked{},markedUntil{};
template<class Actor> inline void Mark(Kind kind,const Actor& who,U now,unsigned cause=0,U serial=0,float before=0,float after=0){
    if(!enabled||!who.id)return;
    const auto error=GetLastError();
    Row r{};r.actor=who.id;r.generation=who.handle.generation;r.tick=now;r.a=serial;r.flags=cause;
    marked=who.id;markedUntil=now+2000;
    r.positions[0]={before,after,0};Put(r,kind);SetLastError(error);
}
// Only the host can publish an applied hit with native death readback.
template<class Target> inline void Death(const Target& target,U serial,unsigned generation,unsigned cause,U version){
    if(!enabled||!serial||!generation||!version||version!=scope)return;
    const auto saved=GetLastError();
    Row r{};r.scope=version;r.actor=target.hostId;r.peer=target.guestId;r.generation=generation;
    r.a=serial;r.f=target.spawner;r.g=target.occurrence;r.flags=cause;
    Put(r,ConfirmedDeath);SetLastError(saved);
}
inline std::string Stats(){
    return "{\"on\":"+std::to_string(enabled.load())+",\"verified\":"+std::to_string(verified.load())+
        ",\"submitted\":"+std::to_string(attempts.load())+",\"queueLost\":"+std::to_string(dropped.load())+
        ",\"contention\":"+std::to_string(contention)+",\"full\":"+std::to_string(full)+",\"historyOverflow\":"+std::to_string(overflow)+
        ",\"written\":"+std::to_string(written.load())+",\"filtered\":"+std::to_string(filtered.load())+",\"diskLost\":"+std::to_string(diskLost.load())+
        ",\"ioError\":"+std::to_string(ioError.load())+",\"textTruncated\":"+std::to_string(truncated.load())+
        ",\"unreadable\":"+std::to_string(invalid.load())+",\"missedTicks\":"+std::to_string(gaps.load())+"}";
}
template<class M> inline void Message(U version,U now,const M& m,const char* event,const char* why=nullptr,U arrival=0){
    if(!enabled.load()||(!m.hostId&&!m.guestId))return;
    Row r{};r.scope=version;r.tick=now;r.actor=m.hostId;r.peer=m.guestId;r.a=m.serial;r.b=m.episode;
    r.c=m.phase.index;r.d=m.name;r.e=arrival;r.f=m.spawner;r.g=m.ordinal;r.flags=m.ended;
    Put(r,Stage,event,why);
}
inline void Locator(Kind kind,U now,U seq,U received,const Point& xyz,bool cached,U stream){
    if(!enabled.load()||!scope.load())return;
    Row r{};r.tick=now;r.a=seq;r.b=received;r.c=stream;r.flags=cached;r.PointAt(0,xyz);Put(r,kind);
}
}
