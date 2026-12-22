// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "trace_text.hpp"
#include "combat_history.hpp"
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <initializer_list>
#include <sstream>
#include <type_traits>
#include <windows.h>

namespace standalone::combat_observation {
using Id=std::uint64_t;
using combat_history::enabled;
inline std::atomic<unsigned> installed{};
inline std::atomic<Id> stockMask{},watchBusy{},watchReplaced{},watchMissed{};
enum Lane { Knee, Control, Jobs, Bite, Sound, Contact, Limb, Stun, Stock, Count };
constexpr std::array names{"knee","control","jobs","bite","sound","contact","limb","stun","stock"};
// Only literal schemas and value operands. No borrowed descriptors, handles
// to follow later, VM queries, heap allocation, or waits on a producer.
inline Id Tag(Id p){
    if(!p)return 0;
    p^=p>>30;p*=0xbf58476d1ce4e5b9ULL;p^=p>>27;p*=0x94d049bb133111ebULL;
    return p^(p>>31);
}
using combat_history::Value;
struct Row {
    Id ticket{},tick{},order{};
    const char* event{};
    const char* fields{};
    std::array<Id,20> values{};
    unsigned size{};
};
struct Slot {std::atomic_flag busy{};Row row{};};
inline std::atomic<Id> sequence{};
inline constexpr unsigned Capacity=1024;
struct Ring {
    std::atomic<Id> total{},lost{};
    std::array<Slot,Capacity> cells{};
    void Add(const char* event,const char* fields,std::initializer_list<Value> values){
        const auto ticket=++total;
        auto& cell=cells[ticket%Capacity];
        if(values.size()>cell.row.values.size()||cell.busy.test_and_set(std::memory_order_acquire)){++lost;return;}
        auto& r=cell.row;
        if(ticket>r.ticket){
            r.ticket=ticket;r.order=++sequence;r.tick=GetTickCount64();
            r.event=event;r.fields=fields;r.size=0;
            for(auto value:values)r.values[r.size++]=value.n;
        }else ++lost;
        cell.busy.clear(std::memory_order_release);
    }
    bool Copy(Id ticket,Row& out){
        auto& cell=cells[ticket%Capacity];
        if(cell.busy.test_and_set(std::memory_order_acquire))return false;
        const bool fresh=cell.row.ticket==ticket;
        if(fresh)out=cell.row;
        cell.busy.clear(std::memory_order_release);
        return fresh;
    }
};
inline std::array<Ring,Count> rings;
static_assert(sizeof(rings)<2048u*1024);
inline void Note(Lane lane,const char* event,const char* fields,std::initializer_list<Value> values){
    if((lane==Bite&&!trace_options::bite)||(lane==Knee&&!trace_options::knee))return;
    if(enabled.load(std::memory_order_relaxed))rings[lane].Add(event,fields,values);
    if(lane==Bite||lane==Sound||lane==Contact)
        history_log::Keep(lane==Bite?history_log::Bite:lane==Sound?history_log::Sound:history_log::Action,event,fields,values);
}
// Animation and movement already pass their resolved life. Watch only the
// recently evaluated guest bullet, including the first jobs after withdrawal.
struct Watch {std::atomic<Id> key{},frame{};};
inline std::array<Watch,64> watched;
inline void Job(Id scope,Id actor,Id id,unsigned generation,Id handle,Id frame,bool held){
    if(!enabled.load(std::memory_order_relaxed))return;
    const auto& w=watched[id%watched.size()];
    const auto at=w.frame.load(std::memory_order_relaxed);
    if(at&&frame>=at&&frame-at<=32&&w.key.load()==(Tag(scope)^Tag(id)^Tag(generation)))
        Note(Jobs,"guest check","scope actorTag id generation slotTag frame held",
            {scope,Tag(actor),id,generation,Tag(handle),frame,held});
}
inline constexpr unsigned MaxBytes=6u*1024*1024;
inline std::string Json(){
    TraceText out;
    out<<"{\"schema\":1,\"enabled\":"<<enabled.load()<<",\"capacityPerLane\":"<<Capacity<<",\"namedHookMask\":"<<installed.load()
       <<",\"stockHookMask\":\""<<stockMask.load()<<"\",\"watchBusy\":"<<watchBusy.load()
       <<",\"watchReplaced\":"<<watchReplaced.load()<<",\"watchMissed\":"<<watchMissed.load();
    for(unsigned i=0;i<Count;++i){
        auto& ring=rings[i];const Id last=ring.total.load();
        out<<",\""<<names[i]<<"\":{\"total\":"<<last<<",\"lost\":"<<ring.lost.load()
           <<",\"wrapped\":"<<(last>Capacity?last-Capacity:0)<<",\"rows\":[";
        unsigned copied{},missed{};
        for(Id t=last>Capacity?last-Capacity+1:1;t<=last;++t){
            Row r{};if(!ring.Copy(t,r)){++missed;continue;}
            out<<(copied++?",":"")<<'['<<r.order<<','<<r.tick<<",\""<<r.event<<"\",\""<<r.fields<<"\"";
            for(unsigned j=0;j<r.size;++j)out<<",\""<<r.values[j]<<'"';
            out<<']';
        }
        out<<"],\"unavailable\":"<<missed<<'}';
    }
    out<<'}';
    if(out.text.size()>MaxBytes)return "{\"schema\":1,\"overflow\":true}";
    return std::move(out.text);
}
} // namespace standalone::combat_observation
namespace standalone {namespace obs=combat_observation;}
