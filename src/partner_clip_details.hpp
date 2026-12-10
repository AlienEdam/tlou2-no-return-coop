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
    bool operator==(const Key&) const = default;
};
struct Row { Key key{}; Id first{}, last{}, count{}, held{}; };
struct Journal {
    std::mutex lock;
    std::array<Row,128> rows{};
    unsigned used{};
    std::atomic<Id> dropped{};
    void Add(const Key* keys,unsigned count,Id tick,bool held) {
        std::unique_lock guard(lock,std::try_to_lock);
        if(!guard){dropped+=count;return;}
        for(unsigned i=0;i<count;++i){
            auto last=rows.begin()+used;
            auto row=std::find_if(rows.begin(),last,[&](const Row& r){return r.key==keys[i];});
            if(row==last){
                if(used==rows.size()){++dropped;continue;}
                ++used;row->key=keys[i];row->first=tick;
            }
            row->first=(std::min)(row->first,tick);
            row->last=(std::max)(row->last,tick);++row->count;row->held+=held;
        }
    }
};
inline Journal journal;
struct Draw {
    std::array<Key,16> keys;
    unsigned count{};
    Id move{},action{},tick{};
    bool held{};
    void Missing(Id clip,std::uint32_t source,std::uint32_t receiver,Route route) {
        if(!clip)return;
        const Key k{clip,move,action,source,receiver,route};
        if(std::find(keys.begin(),keys.begin()+count,k)!=keys.begin()+count)return;
        if(count==keys.size()){++journal.dropped;return;}
        keys[count++]=k;
    }
    ~Draw(){if(count)journal.Add(keys.data(),count,tick,held);}
};
std::string Status();
}
