#pragma once
#include "infected_archetype.hpp"
#include <array>
#include <atomic>
#include <sstream>

namespace standalone::infected_motion_counts {
using Id=std::uint64_t;
enum class Event : unsigned {Relocation,Glide,SignedBirth};
class Counts {
    using Row=std::array<std::atomic<Id>,3>;
    std::array<Row,7> counts{};
    std::atomic<Id> activeMs{};
    // Only the serialized encounter callback advances the observation clock.
    Id previous{},scope{};
public:
    void Time(Id liveScope,Id now){
        if(liveScope&&scope==liveScope&&previous&&now>=previous)activeMs+=now-previous;
        scope=liveScope;previous=now;
    }
    void Note(infected_archetype::Kind kind,Event event,bool human=false){
        const auto i=static_cast<unsigned>(kind);
        const auto slot=human?6u:(i>0&&i<6?i:0u);
        counts[slot][static_cast<unsigned>(event)].fetch_add(1,std::memory_order_relaxed);
    }
    std::string Json()const{
        constexpr const char* names[]{"untyped","runner","stalker","clicker","shambler","bloater","human"};
        std::ostringstream out;
        out<<"{\"guestActiveMs\":"<<activeMs.load()<<",\"byArchetype\":{";
        for(unsigned i=0;i<counts.size();++i){
            if(i)out<<',';
            out<<'\"'<<names[i]<<"\":{\"relocations\":"<<counts[i][0].load()
               <<",\"glides\":"<<counts[i][1].load()<<",\"signedBirths\":"<<counts[i][2].load()<<'}';
        }
        out<<"}}";return out.str();
    }
};
inline Counts counts;
}
