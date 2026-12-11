#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace standalone::partner_clips {
using Id = std::uint64_t;
inline std::atomic<bool> resolve{};
enum class Route { Body, Face, Role };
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
struct Observation { Key key{}; bool missing{}, recovered{}, modifierSkipped{}, baseRequired{}, overlayCopied{}; };
struct Row { Key key{}; Id first{}, last{}, count{}, held{}, recovered{}, published{}, modifierSkipped{}, baseRequired{}, overlayCopied{}; };
struct Journal {
    std::mutex lock;
    std::array<Row,128> rows{};
    unsigned used{};
    std::atomic<Id> dropped{};
    void Add(const Observation* keys,unsigned count,Id tick,bool held,bool published) {
        std::lock_guard guard(lock);
        for(unsigned i=0;i<count;++i){
            auto last=rows.begin()+used;
            auto row=std::find_if(rows.begin(),last,[&](const Row& r){return r.key==keys[i].key;});
            if(row==last){
                if(used==rows.size()){++dropped;continue;}
                ++used;row->key=keys[i].key;row->first=tick;
            }
            row->key.ownerRig=keys[i].key.ownerRig;
            row->key.lookup=keys[i].key.lookup;
            row->key.move=keys[i].key.move;
            row->key.action=keys[i].key.action;
            row->published+=published&&keys[i].missing;
            row->modifierSkipped+=keys[i].modifierSkipped;
            row->baseRequired+=keys[i].baseRequired;
            row->overlayCopied+=keys[i].overlayCopied;
            row->first=(std::min)(row->first,tick);
            row->last=(std::max)(row->last,tick);
            row->count+=keys[i].missing;row->held+=held&&keys[i].missing;row->recovered+=keys[i].recovered;
        }
    }
};
inline Journal journal;
struct Draw {
    std::array<Observation,224> keys; // A 1280-word sample has at most 212 clip producers.
    unsigned count{};
    Id move{},action{},tick{};
    bool held{},published{};
    Observation* Missing(Id clip,std::uint32_t source,std::uint32_t receiver,Route route,bool recovered=false) {
        if(!clip)return nullptr;
        const Key k{clip,move,action,source,receiver,route};
        auto end=keys.begin()+count;
        auto row=std::find_if(keys.begin(),end,[&](const Observation& value){return value.key==k;});
        if(row==end){
            if(count==keys.size()){++journal.dropped;return nullptr;}
            row->key=k;++count;
        }
        row->missing|=!recovered;row->recovered|=recovered;return &*row;
    }
    ~Draw(){if(count)journal.Add(keys.data(),count,tick,held,published);}
};
std::string Status();
}
