#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace standalone::partner_clips {
using Id = std::uint64_t;
inline std::atomic<bool> resolve{};
enum class Route { Body, Face, Role, Other };
struct Key {
    Id clip{}, move{}, action{};
    std::uint32_t source{}, receiver{};
    Route route{};
    std::uint32_t ownerRig{};
    const char* lookup{"unobserved"};
    bool operator==(const Key& other) const {
        return clip==other.clip && source==other.source && receiver==other.receiver && route==other.route;
    }
};
struct Observation { Key key{}; bool missing{}, recovered{}, modifierSkipped{}, baseRequired{}, overlayCopied{}; unsigned folded{}; };
struct Row { Key key{}; Id first{}, last{}, count{}, held{}, recovered{}, published{}, modifierSkipped{}, baseRequired{}, overlayCopied{}, folded{}; };
// A contended slot spills to the next available slot. The status reader
// combines duplicate identities left by simultaneous draws.
struct Journal {
    struct Slot {
        std::mutex lock;
        bool occupied{};
        Row row{};
    };
    std::array<Slot,128> slots{};
    std::atomic<Id> dropped{};
    static std::size_t Home(const Key& k){
        const Id hash=k.clip^(k.clip>>32)^k.source^(Id(k.receiver)*31)^Id(k.route);
        return hash%128;
    }
    void Add(const Observation* observations,unsigned count,Id tick,bool held,bool published){
        for(unsigned i=0;i<count;++i){
            const auto& obs=observations[i];
            const auto home=Home(obs.key);
            bool stored=false;
            for(std::size_t n=0;n<slots.size();++n){
                auto& slot=slots[(home+n)%slots.size()];
                std::unique_lock guard(slot.lock,std::try_to_lock);
                if(!guard || (slot.occupied && !(slot.row.key==obs.key)))continue;
                auto& row=slot.row;
                if(!slot.occupied || tick>=row.last)row.key=obs.key;
                row.first=slot.occupied?(std::min)(row.first,tick):tick;
                row.last=(std::max)(row.last,tick);
                row.count+=obs.missing;
                row.held+=held&&obs.missing;
                row.published+=published&&obs.missing;
                row.recovered+=obs.recovered;
                row.modifierSkipped+=obs.modifierSkipped;
                row.baseRequired+=obs.baseRequired;
                row.overlayCopied+=obs.overlayCopied;
                row.folded+=obs.folded;
                slot.occupied=stored=true;
                break;
            }
            if(!stored)++dropped;
        }
    }
    std::vector<Row> Snapshot(){
        std::vector<Row> rows;
        rows.reserve(slots.size());
        for(auto& slot:slots){
            Row part;
            {
                std::lock_guard guard(slot.lock);
                if(!slot.occupied)continue;
                part=slot.row;
            }
            auto it=std::find_if(rows.begin(),rows.end(),[&](const Row& row){return row.key==part.key;});
            if(it==rows.end()){rows.push_back(part);continue;}
            if(part.last>=it->last)it->key=part.key;
            it->first=(std::min)(it->first,part.first);
            it->last=(std::max)(it->last,part.last);
            it->count+=part.count;
            it->held+=part.held;
            it->published+=part.published;
            it->recovered+=part.recovered;
            it->modifierSkipped+=part.modifierSkipped;
            it->baseRequired+=part.baseRequired;
            it->overlayCopied+=part.overlayCopied;
            it->folded+=part.folded;
        }
        return rows;
    }
};
inline Journal journal;
struct Draw {
    std::array<Observation,16> keys;
    Observation other;
    unsigned count{};
    Id move{},action{},tick{};
    bool held{},published{};
    Observation* Missing(Id clip,std::uint32_t source,std::uint32_t receiver,Route route,bool recovered=false) {
        if(!clip)return nullptr;
        const Key k{clip,move,action,source,receiver,route};
        auto end=keys.begin()+count;
        auto row=std::find_if(keys.begin(),end,[&](const Observation& value){return value.key==k;});
        if(row==end){
            if(count==keys.size()){
                other.key.route=Route::Other;
                other.key.move=move;other.key.action=action;
                other.missing|=!recovered;other.recovered|=recovered;
                ++other.folded;
                return &other;
            }
            row->key=k;++count;
        }
        row->missing|=!recovered;row->recovered|=recovered;return &*row;
    }
    ~Draw(){
        if(count)journal.Add(keys.data(),count,tick,held,published);
        if(other.folded)journal.Add(&other,1,tick,held,published);
    }
};
std::string Status();
}
