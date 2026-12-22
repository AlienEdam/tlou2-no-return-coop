// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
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
    if(end<now+6000)through.compare_exchange_strong(end,now+6000,std::memory_order_relaxed);
}

// Labels and field lists are literals. Never retain a native pointer, packet or
// caller's storage. A busy slot loses a record, never stalls a producer.
struct Row {
    Id order{},tick{};
    const char* event{};
    const char* fields{};
    unsigned count{};
    std::array<Id,16> values{};
};
static_assert(std::is_trivially_copyable_v<Row> && std::atomic<Id>::is_always_lock_free);
using Words=std::array<Id,(sizeof(Row)+7)/8>;
struct Slot {
    std::atomic<Id> stamp{};
    std::array<std::atomic<Id>,std::tuple_size_v<Words>> data{};
    bool Put(Id n,const Row& row){
        Id old=stamp.load(std::memory_order_acquire);
        if((old&1)||old>=2*n||!stamp.compare_exchange_strong(old,2*n-1))return false;
        Words copy{};std::memcpy(copy.data(),&row,sizeof row);
        std::atomic_thread_fence(std::memory_order_release);
        for(unsigned i=0;i<copy.size();++i)data[i].store(copy[i],std::memory_order_relaxed);
        stamp.store(2*n,std::memory_order_release);return true;
    }
    bool Get(Id n,Row& row)const{
        if(stamp.load(std::memory_order_acquire)!=2*n)return false;
        Words copy{};
        for(unsigned i=0;i<copy.size();++i)copy[i]=data[i].load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if(stamp.load(std::memory_order_relaxed)!=2*n)return false;
        std::memcpy(&row,copy.data(),sizeof row);return true;
    }
};
template<unsigned N> struct Journal {
    std::atomic<Id> total{},lost{};
    std::array<Slot,N> slots{};
    template<class... T> void Add(Id now,const char* event,const char* fields,T... value){
        static_assert(sizeof...(value)<=16);
        if(!On())return;
        Row row{++order,now,event,fields,sizeof...(value),{static_cast<Id>(value)...}};
        const auto n=++total;
        if(!slots[n%N].Put(n,row))++lost;
    }
    void Write(std::ostream& out)const{
        const auto end=total.load();
        out<<"{\"capacity\":"<<N<<",\"total\":"<<end<<",\"wrapped\":"<<(end>N?end-N:0)
           <<",\"lost\":"<<lost.load()<<",\"rows\":[";
        unsigned absent{};bool comma{};
        for(Id i=end>N?end-N+1:1;i<=end;++i){
            Row row{};
            if(!slots[i%N].Get(i,row)){++absent;continue;}
            if(comma)out<<',';
            comma=true;
            out<<'['<<row.order<<','<<row.tick<<",\""<<row.event<<"\",\""<<row.fields<<"\",[";
            for(unsigned j=0;j<row.count;++j){if(j)out<<',';out<<row.values[j];}
            out<<"]]";
        }
        out<<"],\"unavailable\":"<<absent<<'}';
    }
};
inline Journal<256> scopes;
inline Journal<512> inputs,physical,damage;
inline Journal<1024> owner,network,effects,health;
inline Journal<2048> animation;
inline std::string Status(){
    std::ostringstream out;
    out<<"{\"schema\":1,\"enabled\":"<<On()<<",\"row\":\"order ms event fields values\",\"tailMs\":6000";
    const auto emit=[&](const char* name,const auto& log){out<<",\""<<name<<"\":";log.Write(out);};
    emit("scopes",scopes);emit("inputs",inputs);emit("owner",owner);emit("physical",physical);
    emit("network",network);emit("effects",effects);emit("damage",damage);emit("health",health);emit("animation",animation);
    out<<'}';return out.str();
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
template<class Context,class Event> inline void Wire(Id now,const char* stage,const Context& c,const Event& e,Id serial,unsigned age=0){
    if(!On())return;
    network.Add(now,stage,"hostBoot guestBoot ownerHost start node sub look stream serial on age",
        c.link.hostBoot,c.link.joinBoot,c.link.host,c.place.start,c.place.node,c.place.sub,c.localLook,e.objectId,serial,e.style,age);
}
} // namespace standalone::continuous_fire
