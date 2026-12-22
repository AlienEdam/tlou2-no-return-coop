// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "trace_text.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <sstream>
#include <type_traits>

namespace standalone::continuous_fire {
using Id=std::uint64_t;
inline std::atomic<bool> enabled{true};
inline std::atomic<Id> order{},through{};
inline bool On(){return enabled.load(std::memory_order_relaxed);}
inline bool Watching(Id now){return On()&&now<through.load(std::memory_order_relaxed);}
inline void Watch(Id now){
    if(!On())return;
    auto end=through.load(std::memory_order_relaxed);
    while(end<now+6000&&!through.compare_exchange_strong(end,now+6000,std::memory_order_relaxed)){}
}

// Labels and field lists are literals. Never retain a native pointer, packet or
// caller's storage. Each ticket owns its slot for the process lifetime.
struct Row {
    Id order{},tick{};
    const char* event{};
    const char* fields{};
    unsigned count{};
    std::array<Id,16> values{};
};
static_assert(std::is_trivially_copyable_v<Row> && std::atomic<Id>::is_always_lock_free);
struct Slot {
    std::atomic<Id> stamp{};
    Row data{};
    bool Get(Id n,Row& row)const{
        if(!n||stamp.load(std::memory_order_acquire)!=n)return false;
        row=data;return true;
    }
};
// Status replaces the previous file. Keep the entire prefix, never reuse a
// published slot, and mark the first omitted tick instead of silently rotating.
template<unsigned N> struct Journal {
    std::atomic<Id> total{},firstLost{};
    std::array<Slot,N> slots{};
    template<class... T> void Add(Id now,const char* event,const char* fields,T... value){
        static_assert(sizeof...(value)<=16);
        if(!On())return;
        Row row{++order,now,event,fields,sizeof...(value),{static_cast<Id>(value)...}};
        const auto n=++total;
        if(n>N){
            if(n==N+1)firstLost.store(now,std::memory_order_release);
            return;
        }
        auto& slot=slots[n%N];
        slot.data=row;
        slot.stamp.store(n,std::memory_order_release);
    }
    bool Write(auto& out)const{
        const auto end=total.load();
        const auto lost=end>N?end-N:0;
        out<<"{\"capacity\":"<<N<<",\"total\":"<<end<<",\"wrapped\":0,\"lost\":"<<lost
           <<",\"firstLostMs\":"<<(lost?firstLost.load(std::memory_order_acquire):0)<<",\"rows\":[";
        unsigned absent{};bool comma{};
        for(Id i=1;i<=end&&i<=N;++i){
            Row row{};
            if(!slots[i%N].Get(i,row)){++absent;continue;}
            if(comma)out<<',';
            comma=true;
            out<<'['<<row.order<<','<<row.tick<<",\""<<row.event<<"\",\""<<row.fields<<"\",[";
            for(unsigned j=0;j<row.count;++j){if(j)out<<',';out<<row.values[j];}
            out<<"]]";
        }
        out<<"],\"unavailable\":"<<absent<<'}';
        return lost||absent;
    }
};
inline Journal<1024> scopes;
inline Journal<2048> inputs,owner,physical,damage,gear;
inline Journal<4096> network,effects;
// At 32 actors these budgets cover over two minutes of steady roster
// heartbeats and 125 ms clip samples, independently of gear and effect load.
inline Journal<8192> health;
inline Journal<32768> animation;
inline std::string Status(Id now=GetTickCount64()){
    TraceText out;
    const auto until=through.load();
    bool incomplete{};
    out<<"{\"schema\":2,\"enabled\":"<<On()<<",\"row\":\"order ms event fields values\",\"tailMs\":6000"
       <<",\"snapshotMs\":"<<now<<",\"watchUntilMs\":"<<until<<",\"tailPending\":"<<(now<until);
    const auto emit=[&](const char* name,const auto& log){out<<",\""<<name<<"\":";incomplete|=log.Write(out);};
    emit("scopes",scopes);emit("inputs",inputs);emit("owner",owner);emit("physical",physical);
    emit("gear",gear);
    emit("network",network);emit("effects",effects);emit("damage",damage);emit("health",health);emit("animation",animation);
    out<<",\"incomplete\":"<<(incomplete||now<until)<<'}';return std::move(out.text);
}

// Keep watching even if the signed stream never arrives. Stable gear needs
// only a heartbeat. A changed result, binding or selection is immediate.
struct Gear {
    Id start,node,sub,look,generation,wanted,seen,valid,switching,attached,result;
    bool operator==(const Gear&)const=default;
};
inline void Equipment(Id now,Gear sample){
    if(!On())return;
    Watch(now);
    static thread_local Gear prior{};
    static thread_local Id at{};
    if(sample==prior&&now>=at&&now-at<1000)return;
    at=now;prior=sample;
    gear.Add(now,"partner gear","start node sub look generation wanted seen valid switching attached result",
        sample.start,sample.node,sample.sub,sample.look,sample.generation,sample.wanted,sample.seen,
        sample.valid,sample.switching,sample.attached,sample.result);
}

// The input sampler already checked the local VM context and seat. Its firing
// query is independent of the more selective weapon check in the effect pump.
inline void Input(Id now,Id frame,unsigned generation,bool fire){
    if(!On())return;
    static thread_local unsigned prior{};
    static thread_local bool held{};
    static thread_local Id last{};
    if(generation!=prior||fire!=held||now-last>=5000){
        inputs.Add(now,"player-is-firing","frame generation fire",frame,generation,fire);
        prior=generation;held=fire;last=now;
    }
}
template<class Context> inline void Wire(Id now,const char* stage,const Context& c,Id stream,unsigned style,Id serial,Id age){
    if(!On())return;
    network.Add(now,stage,"hostBoot guestBoot ownerHost start node sub look stream serial on age",
        c.link.hostBoot,c.link.joinBoot,c.link.host,c.place.start,c.place.node,c.place.sub,c.localLook,stream,serial,style,age);
}
template<class Context,class Event> inline void Wire(Id now,const char* stage,const Context& c,const Event& e,Id serial,Id age){
    Wire(now,stage,c,e.objectId,e.style,serial,age);
}
} // namespace standalone::continuous_fire
