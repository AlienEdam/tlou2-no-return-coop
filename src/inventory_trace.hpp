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
struct Instance {
    Id slot{};
    unsigned generation{};
    bool verified{};
    bool SameHandle(const Instance& other)const{return slot==other.slot&&generation==other.generation;}
    bool operator==(const Instance&) const=default;
};
struct WheelSlot {
    int index{-1};
    Id item{};
    bool operator==(const WheelSlot&) const=default;
};
struct StockCall {
    Id item{},body{},ticket{};
    unsigned generation{};
    bool operator==(const StockCall&) const=default;
};
struct Owner {
    Location place{};
    Id actorSlot{},inventory{};
    unsigned generation{};
    Id hand{};
    bool handKnown{};
    const char* writer{"sample"};
    bool valid{};
    int brick{},bottle{},longUpgrade{-1},shortUpgrade{-1};
    std::array<bool,2> materialized{};
    std::array<Instance,2> instances{};
    WheelSlot wheel{};
    StockCall call{};
    std::array<Id,4> slots{};
    std::array<Id,96> weapons{};
    unsigned count{};
    bool operator==(const Owner&) const=default;
};
inline bool Throwable(Id item){return item==Brick||item==Bottle;}

struct ThrowableStock {
    Location place{};
    unsigned generation{};
    bool valid{};
    int brick{},bottle{};
    std::array<bool,2> materialized{};
    const char* writer{};
    std::array<Instance,2> instances{};
    WheelSlot wheel{};
    StockCall call{};
    Id actorSlot{},inventory{};
    // Keep the writer of the quantity transition when a later hand or holster sample arrives.
    bool operator==(const ThrowableStock& other)const{
        return place==other.place&&generation==other.generation&&valid==other.valid&&
            brick==other.brick&&bottle==other.bottle&&materialized==other.materialized&&
            actorSlot==other.actorSlot&&inventory==other.inventory&&
            instances[0].SameHandle(other.instances[0])&&instances[1].SameHandle(other.instances[1]);
    }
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
// Keep totals for the item catalog plus recent seat generations. Workers
// never wait for the status writer. A missed sample is visible separately.
class SuppressedItems {
    struct Item {Id id{},count{};};
    struct Event {Id ms{},item{},slot{};unsigned generation{};bool added{};};
    struct Data {
        std::array<Item,256> items{};
        std::array<Event,64> recent{};
        Id total{},overflow{};
        unsigned used{};
    } data_;
    mutable std::mutex mutex_;
    std::atomic<Id> missed_{};
public:
    void Add(Id now,Id item,Id slot,unsigned generation,bool added){
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){++missed_;return;}
        auto& d=data_;
        d.recent[d.total++%d.recent.size()]={now,item,slot,generation,added};
        for(unsigned i=0;i<d.used;++i)if(d.items[i].id==item){++d.items[i].count;return;}
        if(d.used<d.items.size())d.items[d.used++]={item,1};
        else ++d.overflow;
    }
    void Write(std::ostream& out)const{
        Data d;
        {std::lock_guard lock(mutex_);d=data_;}
        out<<",\"suppressedPartnerItems\":{\"total\":"<<d.total<<",\"contended\":"<<missed_.load()
           <<",\"unlisted\":"<<d.overflow<<",\"byItem\":{";
        for(unsigned i=0;i<d.used;++i)out<<(i?",\"":"\"")<<d.items[i].id<<"\":"<<d.items[i].count;
        out<<"},\"recent\":[";
        const auto first=d.total>d.recent.size()?d.total-d.recent.size():0;
        for(auto i=first;i<d.total;++i){
            const auto& e=d.recent[i%d.recent.size()];
            out<<(i==first?"":",")<<"{\"ms\":"<<e.ms<<",\"item\":\""<<e.item<<"\",\"partnerSlot\":\""
               <<e.slot<<"\",\"generation\":"<<e.generation<<",\"newRow\":"<<int(e.added)<<'}';
        }
        out<<"]}";
    }
};
inline SuppressedItems suppressed;
inline Journal<Owner,64> owners;
inline Journal<Resource,128> births,actions,queries;
inline Journal<ThrowableStock,64> throwableStock;
inline Journal<Resource,64> throwableActions;
inline std::atomic<Id> fullQueryRoomBusy{};

inline void RecordOwner(Id time,const Owner& owner,bool changesOnly){
    owners.Add(time,owner,changesOnly);
    throwableStock.Add(time,{owner.place,owner.generation,owner.valid,owner.brick,owner.bottle,
        owner.materialized,owner.writer,owner.instances,owner.wheel,owner.call,owner.actorSlot,owner.inventory},true);
}
inline void RecordStockCall(Id now,const Owner& before,Owner& after,const char* writer,StockCall source){
    if(!before.valid||!after.valid||before==after)return;
    RecordOwner(now,before,true);
    if(before.actorSlot==after.actorSlot&&before.generation==after.generation&&
       before.inventory==after.inventory&&before.place==after.place){
        after.writer=writer;after.call=source;
    }
    RecordOwner(now,after,false);
}
inline void RecordResource(Id time,const Resource& row){
    (row.action==Action::Birth?births:actions).Add(time,row,false);
    if(Throwable(row.item)&&(row.action==Action::Pickup||row.action==Action::StockPickup||row.action==Action::ObserverRetire))
        throwableActions.Add(time,row,false);
}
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
template<class Row> void WriteQuantities(std::ostream& out,const Row& row){
    out<<",\"brick\":"<<row.brick<<",\"bottle\":"<<row.bottle
       <<",\"stockThrowableFull\":"<<int(row.brick!=0||row.bottle!=0)
       <<",\"brickLive\":"<<int(row.materialized[0])<<",\"bottleLive\":"<<int(row.materialized[1]);
}
template<class Row> void WriteThrowableDetails(std::ostream& out,const Row& row){
    out<<",\"physicalActorSlot\":\""<<row.actorSlot<<"\",\"physicalInventory\":\""<<row.inventory<<'"';
    out<<",\"throwableWheelIndex\":"<<row.wheel.index;
    if(row.wheel.index>=0)out<<",\"throwableWheelItem\":\""<<row.wheel.item<<'"';
    for(unsigned i=0;i<row.instances.size();++i){
        const auto& instance=row.instances[i];
        out<<(i?",\"bottleInstance\":{":",\"brickInstance\":{")<<"\"slot\":\""<<instance.slot
           <<"\",\"generation\":"<<instance.generation<<",\"verified\":"<<int(instance.verified)<<'}';
    }
    if(row.call.item)out<<",\"writerItem\":\""<<row.call.item<<'"';
    if(row.call.body)out<<",\"pickupBody\":\""<<row.call.body<<"\",\"pickupGeneration\":"<<row.call.generation
                        <<",\"pickupTicket\":"<<row.call.ticket;
}
inline std::string Status(){
    std::ostringstream out;
    out<<",\"inventoryTrace\":{\"enabled\":"<<(enabled.load()?"true":"false")<<",\"physical\":";
    owners.Write(out,[](auto& stream,const Owner& o){
        stream<<",\"generation\":"<<o.generation<<",\"valid\":"<<int(o.valid);
        stream<<",\"writer\":\""<<o.writer<<"\"";
        if(!o.valid)return;
        stream<<",\"handKnown\":"<<int(o.handKnown)<<",\"hand\":\""<<o.hand<<'"';
        WriteQuantities(stream,o);
        WriteThrowableDetails(stream,o);
        stream<<",\"longUpgrade\":"<<o.longUpgrade<<",\"shortUpgrade\":"<<o.shortUpgrade<<",\"slots\":[";
        for(unsigned i=0;i<o.slots.size();++i)stream<<(i?",\"":"\"")<<o.slots[i]<<'"';
        stream<<"],\"ownedWeaponIds\":[";
        for(unsigned i=0;i<o.count;++i)stream<<(i?",\"":"\"")<<o.weapons[i]<<'"';
        stream<<']';
    });
    out<<",\"births\":";births.Write(out,WriteResource);
    out<<",\"actions\":";actions.Write(out,WriteResource);
    out<<",\"fullQueries\":";queries.Write(out,WriteResource);
    out<<",\"throwableStock\":";
    throwableStock.Write(out,[](auto& stream,const ThrowableStock& row){
        stream<<",\"generation\":"<<row.generation<<",\"valid\":"<<int(row.valid)<<",\"writer\":\""<<row.writer<<'"';
        if(row.valid){WriteQuantities(stream,row);WriteThrowableDetails(stream,row);}
    });
    out<<",\"throwableActions\":";throwableActions.Write(out,WriteResource);
    suppressed.Write(out);
    out<<",\"fullQueryRoomBusy\":"<<fullQueryRoomBusy.load(std::memory_order_relaxed);
    return out.str()+"}";
}
}
