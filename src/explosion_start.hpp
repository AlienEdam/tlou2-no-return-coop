// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <ostream>

// The host owns a shambler's explosion, as it owns the acid cloud. In r828 play the
// guest's copy exploded on its own AI's choice, or started a signed explosion when the
// host's was nearly over. Both showed the animation without a cloud.
namespace standalone::explosion_start {
using Id=std::uint64_t;
// A signed explosion starts only close to the host's own start.
inline constexpr Id StartMs=400;
// The host repeats its current move every 100 ms, in a new episode when its target
// changes. A longer silence means that the host's enemy is no longer exploding.
inline constexpr Id GapMs=500;
enum class Path : unsigned {Ai,Script,Continuation,Signed};
inline constexpr const char* PathNames[]{"AI","script","continuation","signed"};

struct Report {
    Id scope{},spawner{},move{},first{},last{};
    unsigned ordinal{};
    bool Is(Id version,Id source,unsigned number)const{return scope==version&&spawner==source&&ordinal==number;}
    bool Recent(Id now)const{return move&&(now<last||now-last<=GapMs);}
};
// Fixed storage: at most a few shamblers live at once. The oldest row is reused.
class HostReports {
    std::array<Report,16> rows_{};
    mutable std::mutex lock_;
public:
    void Note(Id scope,Id spawner,unsigned ordinal,Id move,Id now){
        std::lock_guard guard(lock_);
        Report* row{};
        for(auto& r:rows_)if(r.Is(scope,spawner,ordinal)){row=&r;break;}
        if(!row){row=&rows_[0];for(auto& r:rows_)if(r.last<row->last)row=&r;*row={};}
        if(row->move!=move||!row->Recent(now))*row={scope,spawner,move,now,now,ordinal};
        else if(now>row->last)row->last=now;
    }
    Report Find(Id scope,Id spawner,unsigned ordinal)const{
        std::lock_guard guard(lock_);
        for(const auto& r:rows_)if(r.Is(scope,spawner,ordinal))return r;
        return {};
    }
};
// The copy may follow its charge into the explosion only while the host's enemy is still
// in one of the explosion moves. Every other start of its own is refused.
inline bool Allowed(Path path,const Report& host,Id move,Id now){
    if(!host.Recent(now))return false;
    if(path==Path::Continuation)return true;
    return path==Path::Signed&&host.move==move&&(now<host.first||now-host.first<=StartMs);
}

struct Row {Id at{},enemy{},move{},hostMove{},hostFirst{},hostLast{};Path path{};bool allowed{};};
class Journal {
    std::array<Row,32> rows_{};
    std::array<std::array<Id,2>,4> counts_{};
    Id next_{};
    std::mutex lock_;
public:
    void Note(const Row& row){
        std::lock_guard guard(lock_);
        // The AI asks again every frame. Keep one row for a run of the same answer.
        ++counts_[static_cast<unsigned>(row.path)][row.allowed];
        if(next_){
            const auto& last=rows_[(next_-1)%rows_.size()];
            if(last.enemy==row.enemy&&last.move==row.move&&last.path==row.path&&last.allowed==row.allowed&&row.at-last.at<1000)return;
        }
        rows_[next_++%rows_.size()]=row;
    }
    void Json(std::ostream& out){
        std::lock_guard guard(lock_);
        out<<"{\"counts\":{";
        for(unsigned i=0;i<counts_.size();++i)
            out<<(i?",":"")<<'"'<<PathNames[i]<<"\":{\"refused\":"<<counts_[i][0]<<",\"allowed\":"<<counts_[i][1]<<'}';
        out<<"},\"rows\":[";
        const Id size=next_<rows_.size()?next_:rows_.size();
        for(Id i=next_-size;i<next_;++i){
            const auto& r=rows_[i%rows_.size()];
            out<<(i==next_-size?"":",")<<"{\"tick\":"<<r.at<<",\"enemy\":\""<<r.enemy<<"\",\"move\":\""<<r.move
               <<"\",\"path\":\""<<PathNames[static_cast<unsigned>(r.path)]<<"\",\"allowed\":"<<(r.allowed?"true":"false")
               <<",\"hostMove\":\""<<r.hostMove<<"\",\"hostFirst\":"<<r.hostFirst<<",\"hostLast\":"<<r.hostLast<<'}';
        }
        out<<"]}";
    }
};
inline HostReports host;
inline Journal journal;
inline bool Ask(Path path,Id scope,Id spawner,unsigned ordinal,Id enemy,Id move,Id now){
    const auto report=host.Find(scope,spawner,ordinal);
    const bool allowed=Allowed(path,report,move,now);
    journal.Note({now,enemy,move,report.move,report.first,report.last,path,allowed});
    return allowed;
}
}
