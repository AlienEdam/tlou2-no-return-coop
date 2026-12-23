#pragma once
#include "encounter_score_layout.hpp"
#include "encounter_score_names.hpp"
#include <atomic>
#include <iomanip>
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
    Headers headers{};
    const char* skipped{};
    bool reserved{},pending{};
    // Screen top/bottom of each drawn row and of its label cell (layout readback).
    std::array<float,8> rowBox{},labelBox{};
    AccuracyRead read{};
    AccuracyCells accuracy{};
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
               e.reserved==prev.reserved&&e.pending==prev.pending&&e.skipped==prev.skipped&&
               e.shown==prev.shown&&e.reason==prev.reason&&e.values==prev.values&&e.headers==prev.headers&&
               e.read==prev.read&&e.accuracy==prev.accuracy&&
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
               <<",\"skippedWrite\":\""<<(e.skipped?e.skipped:"")<<"\",\"reserved\":"<<e.reserved
               <<",\"cleanupPending\":"<<e.pending
               <<",\"shown\":"<<e.shown<<",\"restored\":"<<e.restored<<",\"listHeight\":"<<e.listHeight
               <<",\"viewHeight\":"<<e.viewHeight<<",\"rowBox\":[";
            for(unsigned k=0;k<e.rowBox.size();++k)out<<(k?",":"")<<e.rowBox[k];
            out<<"],\"labelBox\":[";
            for(unsigned k=0;k<e.labelBox.size();++k)out<<(k?",":"")<<e.labelBox[k];
            out<<"]"<<",\"hideReason\":\""<<(e.reason?e.reason:"")<<"\",\"headers\":[";
            if(e.headers[0].text[0]){
                for(unsigned col=0;col<2;++col){
                    const auto& name=e.headers[col];
                    if(col)out<<',';
                    out<<"{\"text\":"<<std::quoted(name.text.data())<<",\"fallback\":\""
                       <<(name.fallback?name.fallback:"")<<"\"}";
                }
            }
            out<<"],\"nativeAccuracy\":{\"source\":\""<<(e.read.attempts?"ss-score-manager-1/score-data":"none")
               <<"\",\"count\":"<<(e.read.count==UnknownAccuracy?"null":std::to_string(e.read.count))
               <<",\"statistics\":"<<e.read.statistics<<",\"lastAttempt\":"<<e.read.last
               <<",\"attempts\":"<<e.read.attempts<<",\"refusals\":"<<e.read.refusals
               <<",\"lastRefusal\":\""<<(e.read.refusal?e.read.refusal:"")<<"\"},\"rows\":{";
            if(e.shown){
                const auto rows=Values(e.values,e.local,e.accuracy);
                for(unsigned j=0;j<Rows;++j){
                    if(j)out<<',';
                    out<<'"'<<Titles[j]<<"\":{\"you\":"<<std::quoted(rows[j][0])<<",\"partner\":"<<std::quoted(rows[j][1])<<"}";
                }
            }
            out<<"}";
            if(e.shown){
                out<<",\"shots\":[";
                for(unsigned seat=0;seat<2;++seat){
                    const auto& p=e.values.player[seat];
                    const auto percentage=e.values.accuracy[seat];
                    out<<(seat?",":"")<<"{\"seat\":"<<seat<<",\"fired\":"<<p.fired<<",\"hit\":"<<p.hit
                       <<",\"accuracy\":"<<(percentage==UnknownAccuracy?"null":std::to_string(percentage))<<"}";
                }
                out<<"]";
            }
            out<<"}";
        }
        out<<"]}";return out.str();
    }
};
inline Trace trace;
}
