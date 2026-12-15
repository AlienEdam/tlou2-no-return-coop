#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <sstream>

namespace standalone::inventory_trace {
using Id=std::uint64_t;
inline std::atomic<bool> enabled{true};
constexpr Id Brick=0xf9236d1e24832c9aULL,Bottle=0xe11aca4625d26fa9ULL;
struct Location {
    Id node{},sub{},start{};
    bool operator==(const Location&) const=default;
};
struct Owner {
    Location place{};
    unsigned generation{};
    Id hand{};
    bool handKnown{};
    const char* writer{"sample"};
    bool valid{};
    int brick{},bottle{},longUpgrade{-1},shortUpgrade{-1};
    std::array<bool,2> materialized{};
    std::array<Id,4> slots{};
    std::array<Id,96> weapons{};
    unsigned count{};
    bool operator==(const Owner&) const=default;
};
enum class Action {Birth,OpenRequest,StockOpen,Restore,Pickup,StockPickup,ObserverRetire,FullQuery,SupplyBoxSpawn};
struct Resource {
    Location place{};
    Action action{};
    Id body{},generation{},parent{},level{},spawner{},occurrence{},item{},interaction{},ticket{};
    std::array<unsigned,3> position{};
    unsigned family{},kind{};
    int amount{},result{};
    bool host{};
    bool operator==(const Resource&) const=default;
};
template<class T,unsigned Capacity> class Journal {
    struct Row {Id time{};T value{};};
    std::array<Row,Capacity> rows_{};
    Id written_{};
    mutable std::mutex mutex_;
    std::atomic<Id> missed_{};
public:
    void Add(Id time,const T& value,bool changesOnly){
        if(!enabled.load(std::memory_order_relaxed))return;
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){++missed_;return;}
        if(changesOnly&&written_&&rows_[(written_-1)%Capacity].value==value)return;
        rows_[written_%Capacity]={time,value};
        ++written_;
    }
    template<class Emit> void Write(std::ostream& out,Emit emit) const{
        std::array<Row,Capacity> copy;
        Id total{};
        {std::lock_guard lock(mutex_);copy=rows_;total=written_;}
        const auto first=total>Capacity?total-Capacity:0;
        out<<"{\"overwritten\":"<<first<<",\"contended\":"<<missed_.load()<<",\"rows\":[";
        for(auto i=first;i<total;++i){
            if(i!=first)out<<',';
            const auto& row=copy[i%Capacity];const auto& place=row.value.place;
            out<<"{\"ms\":"<<row.time<<",\"node\":\""<<place.node<<"\",\"sub\":\""<<place.sub
               <<"\",\"start\":"<<place.start;
            emit(out,row.value);out<<'}';
        }
        out<<"]}";
    }
};
inline Journal<Owner,64> owners;
inline Journal<Resource,128> births,actions,queries;
inline const char* Name(Action action){
    constexpr std::array names{"birth","openRequest","stockOpen","restore","pickupDecision","stockPickup","observerRetire","stockFullQuery","stockBoxSpawn"};
    return names[static_cast<unsigned>(action)];
}
inline void WriteResource(std::ostream& out,const Resource& r){
    out<<",\"action\":\""<<Name(r.action)<<"\",\"host\":"<<int(r.host)<<",\"body\":\""<<r.body
       <<"\",\"generation\":"<<r.generation<<",\"parent\":\""<<r.parent<<"\",\"level\":\""<<r.level
       <<"\",\"spawner\":\""<<r.spawner<<"\",\"occurrence\":"<<r.occurrence<<",\"item\":\""<<r.item
       <<"\",\"interaction\":\""<<r.interaction<<"\",\"family\":"<<r.family<<",\"kind\":"<<r.kind
       <<",\"positionBits\":["<<r.position[0]<<','<<r.position[1]<<','<<r.position[2]
       <<"],\"amount\":"<<r.amount<<",\"ticket\":"<<r.ticket<<",\"result\":"<<r.result;
}
inline std::string Status(){
    std::ostringstream out;
    out<<",\"inventoryTrace\":{\"enabled\":"<<(enabled.load()?"true":"false")<<",\"physical\":";
    owners.Write(out,[](auto& stream,const Owner& o){
        stream<<",\"generation\":"<<o.generation<<",\"valid\":"<<int(o.valid);
        stream<<",\"writer\":\""<<o.writer<<"\"";
        if(!o.valid)return;
        stream<<",\"handKnown\":"<<int(o.handKnown)<<",\"hand\":\""<<o.hand<<'"';
        stream<<",\"brick\":"<<o.brick<<",\"bottle\":"<<o.bottle<<",\"stockThrowableFull\":"<<int(o.brick!=0||o.bottle!=0)
              <<",\"brickLive\":"<<int(o.materialized[0])<<",\"bottleLive\":"<<int(o.materialized[1])
              <<",\"longUpgrade\":"<<o.longUpgrade<<",\"shortUpgrade\":"<<o.shortUpgrade<<",\"slots\":[";
        for(unsigned i=0;i<o.slots.size();++i)stream<<(i?",\"":"\"")<<o.slots[i]<<'"';
        stream<<"],\"ownedWeaponIds\":[";
        for(unsigned i=0;i<o.count;++i)stream<<(i?",\"":"\"")<<o.weapons[i]<<'"';
        stream<<']';
    });
    out<<",\"births\":";births.Write(out,WriteResource);
    out<<",\"actions\":";actions.Write(out,WriteResource);
    out<<",\"fullQueries\":";queries.Write(out,WriteResource);
    return out.str()+"}";
}
}
