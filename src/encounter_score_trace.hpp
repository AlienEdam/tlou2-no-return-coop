#pragma once
#include "encounter_score_layout.hpp"
#include <atomic>
#include <sstream>

namespace standalone::scoreboard::section {
inline std::atomic<bool> enabled{true};
struct Event {
    Id tick{},token{};
    unsigned board{};
    Seat local{};
    bool created{},shown{},restored{};
    const char* reason{};
    float listHeight{},viewHeight{};
    Board values{};
};
// Only record transitions. Status reads a bounded snapshot, never native objects.
class Trace {
    std::mutex lock;
    std::array<Event,16> entries{};
    Id count{};
public:
    std::atomic<bool> enabled{true};
    void Record(const Event& e){
        if(!enabled)return;
        std::unique_lock guard(lock,std::try_to_lock);
        if(!guard)return;
        if(count){
            const auto& prev=entries[(count-1)%entries.size()];
            if(!e.created&&!e.restored&&e.token==prev.token&&e.board==prev.board&&e.local==prev.local&&
               e.shown==prev.shown&&e.reason==prev.reason&&e.values==prev.values&&
               Near(e.listHeight,prev.listHeight)&&Near(e.viewHeight,prev.viewHeight))return;
        }
        entries[count++%entries.size()]=e;
    }
    std::string Json(){
        decltype(entries) copy;
        Id n{};
        {std::lock_guard guard(lock);copy=entries;n=count;}
        std::ostringstream out;
        out<<"{\"enabled\":"<<enabled.load()<<",\"events\":[";
        const auto begin=n>copy.size()?n-copy.size():0;
        for(auto i=begin;i<n;++i){
            const auto& e=copy[i%copy.size()];
            if(i!=begin)out<<',';
            out<<"{\"tick\":"<<e.tick<<",\"token\":"<<e.token<<",\"board\":"<<e.board
               <<",\"you\":\""<<(e.local==Seat::Host?"host":"guest")<<"\",\"created\":"<<e.created
               <<",\"shown\":"<<e.shown<<",\"restored\":"<<e.restored<<",\"listHeight\":"<<e.listHeight
               <<",\"viewHeight\":"<<e.viewHeight<<",\"hideReason\":\""<<(e.reason?e.reason:"")<<"\",\"rows\":{";
            if(e.shown){
                const auto rows=Values(e.values,e.local);
                for(unsigned j=0;j<Rows;++j){
                    if(j)out<<',';
                    out<<'"'<<Titles[j]<<"\":{\"you\":\""<<rows[j][0]<<"\",\"partner\":\""<<rows[j][1]<<"\"}";
                }
            }
            out<<"}}";
        }
        out<<"]}";return out.str();
    }
};
inline Trace trace;
}
