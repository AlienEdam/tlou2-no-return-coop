#pragma once
#include "human_continuity.hpp"
#include "ordinary_frame.hpp"
#include <windows.h>
#include <bit>
#include <algorithm>
#include <span>
#include <string_view>

// Companion to the binding journal. Each record is one writer's observation.
// Local equality tokens are never dereferenced or placed in a packet.
namespace standalone::infected_history {
using continuity::Id;
enum Kind : Id { Lost, Enroll, Body, Job, Selection, Reset, Permit, Receipt, Store, Roster, Script, Matcher, Render, Limit, Cache, Follow, Recheck, Attempt, Offer, Unbound, Feed };
inline std::atomic<bool> enabled{true};
inline std::atomic<unsigned> guests{};
inline std::atomic<Id> issued{},drops{},order{};
inline Id Start(){return enabled.load(std::memory_order_relaxed)?++order:0;}
inline const Id session=GetTickCount64();
inline Id Token(Id p){
    const Id salt=(reinterpret_cast<Id>(&issued)^session)|1;
    return std::rotl(p*salt,23);
}
inline Id Pair(unsigned lo,unsigned hi){return lo|(Id(hi)<<32);}
struct Row {
    Id serial{},kind{},frame{},tick{},life{},fields[18]{},seal{};
    Id Hash()const{
        auto words=std::bit_cast<std::array<Id,24>>(*this);Id h=14695981039346656037ULL;
        for(unsigned i=0;i<23;++i)h=(h^words[i])*1099511628211ULL;
        return h;
    }
};
static_assert(sizeof(Row)==192);
struct Cell {std::atomic_flag busy{};Row row{};};
inline std::array<Cell,32768> ring{};
inline constexpr Id maxRows=(256ull<<20)/sizeof(Row);
inline void Put(Kind kind,Id life,std::initializer_list<Id> fields){
    if(!enabled.load(std::memory_order_relaxed)||fields.size()>18)return;
    const auto serial=++issued;
    if(serial>=maxRows){++drops;return;}
    auto& c=ring[serial%ring.size()];
    if(c.busy.test_and_set()){++drops;return;}
    if(c.row.serial<serial){
        LARGE_INTEGER tick{};QueryPerformanceCounter(&tick);
        c.row={serial,kind,ordinary_transition::Frame(),Id(tick.QuadPart),life};
        std::copy(fields.begin(),fields.end(),c.row.fields);
    }
    c.busy.clear();
}
// Only the status writer seals records, coalesces overwritten ranges and writes.
struct Writer {
    Id saved{};bool failed{};
    template<class Sink> void Drain(Sink sink){
        const auto end=(std::min)(issued.load(),maxRows);
        while(!failed&&saved<end){
            std::array<Row,128> batch;unsigned n{};
            while(n<batch.size()&&saved<end){
                auto& r=batch[n++];r.serial=++saved;
                if(saved==maxRows)r.kind=Limit;
                else if(end-saved>=ring.size())r.serial=saved=end-ring.size();
                else if(auto& c=ring[saved%ring.size()];!c.busy.test_and_set()){
                    if(c.row.serial==saved)r=c.row;
                    c.busy.clear();
                }
                if(!r.kind)++drops;
                r.seal=r.Hash();
            }
            if(!sink(std::string_view(reinterpret_cast<const char*>(batch.data()),n*sizeof(Row)))){failed=true;drops+=n;}
        }
    }
};
struct Binding {std::atomic<Id> epoch{},life{},post{},stamp{};};
inline std::array<Binding,32> receivers{};
inline Id Life(unsigned i){return i<receivers.size()&&receivers[i].epoch?receivers[i].life.load():0;}
inline void Changed(unsigned i,Id revision,Id pose,continuity::Reset why,Id parent=0,Id last=0,Id queue=0,Id prior=0){
    if(auto life=Life(i);life&&enabled){
        auto& r=receivers[i];auto old=r.stamp.load();
        const Id stamp=(revision<<4)|why;
        if((old>>4)<revision&&!r.stamp.compare_exchange_strong(old,stamp))++drops;
        Put(Reset,life,{i,r.epoch,revision-1,revision,pose,why,parent,last,queue,prior,r.post});
    }
}
struct Observation {
    continuity::Decision decision{};
    Id id{},stamp{},post{},gate{},until{},pose{},route{},source{},failure{},effect{};
    void Begin(unsigned i){
        if(!id&&enabled)id=Start();
        if(i<receivers.size()){stamp=receivers[i].stamp;post=receivers[i].post;}
    }
    bool Test(bool ok,Id code){if(!ok&&!failure)failure=code;return ok;}
};
}
