// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "impact_feedback.hpp"
#include <bit>
#include <ostream>

namespace standalone::rescue_camera_trace {
using Id=std::uint64_t;
struct Key {
    Id scope{},grab{},press{};
    bool victim{};
    bool operator==(const Key&)const=default;
};
struct Sample {
    Id serial{},tick{},frame{},us{},life{},seat{},target{},caller{},manager{};
    Key key{};
    const char* event{};
    Id controller{},action{},generation{},move{},pending{},source{},line{},table{},cameraLife{},selector{},next{};
    unsigned state{2},owner{},index{~0u};
    bool skipped{},known{},result{},matches{},stack{};
    std::array<float,4> values{};
    float blend{},phase{};
};
// Only the serialized script callback opens and closes windows. Camera workers
// never wait for it, for each other or for a status snapshot.
template<size_t N=12288> class History {
    struct Slot {std::atomic_flag busy{};Sample data{};};
    std::array<Slot,N> rows_{};
    std::atomic<Id> version_{},scope_{},grab_{},press_{},start_{},until_{},count_{},lost_{};
    std::atomic<bool> victim_{};
    Key active_{};
    bool ended_{};
    void Write(Sample row){
        row.serial=++count_;
        auto& slot=rows_[(row.serial-1)%N];
        if(slot.busy.test_and_set()){++lost_;return;}
        if(slot.data.serial<row.serial)slot.data=row;else ++lost_;
        slot.busy.clear();
    }
    void Edge(Id now,const char* event){
        Sample r{};r.key=active_;r.event=event;r.tick=now;Write(r);
    }
public:
    bool Live(Id tick)const{return tick&&tick<=until_.load(std::memory_order_relaxed);}
    void Begin(Key k,Id now){
        if(!k.scope||!k.grab||!k.press||k==active_)return;
        ++version_;
        if(active_.press&&!ended_)Edge(now,"superseded");
        active_=k;ended_=false;
        scope_=k.scope;grab_=k.grab;press_=k.press;victim_=k.victim;
        start_=now;until_=now+33000;
        Edge(now,"begin");++version_;
    }
    void End(Key k,Id now,const char* reason){
        if(!active_.press||active_!=k||ended_)return;
        ++version_;ended_=true;until_=now+3000;Edge(now,reason);++version_;
    }
    void Stop(Id now,const char* reason){End(active_,now,reason);}
    void Put(Id scope,Sample r){
        if(!Live(r.tick))return;
        const Id v=version_.load();
        r.key={scope_.load(),grab_.load(),press_.load(),victim_.load()};
        const bool current=r.key.scope==scope&&r.tick>=start_&&r.tick<=until_;
        if((v&1)||v!=version_){++lost_;return;}
        if(current)Write(r);
    }
    struct Snapshot {Id total{},lost{},gaps{};std::vector<Sample> rows;};
    Snapshot Read(){
        Snapshot s{};s.total=count_;s.lost=lost_;
        for(Id i=s.total>N?s.total-N:0;i<s.total;++i){
            auto& slot=rows_[i%N];
            if(slot.busy.test_and_set()){++s.gaps;continue;}
            auto r=slot.data;slot.busy.clear();
            if(r.serial==i+1)s.rows.push_back(r);else ++s.gaps;
        }
        return s;
    }
    void Json(std::ostream& out){
        const auto s=Read();
        out<<",\"rescueCamera\":{\"total\":"<<s.total<<",\"overwritten\":"<<(s.total>N?s.total-N:0)
           <<",\"writerDrops\":"<<s.lost<<",\"snapshotGaps\":"<<s.gaps
           <<",\"fields\":\"serial scope grab press victim event tick frame us seat life owner target caller manager index skipped known result meleeController state action generation move pending source line stack table cameraLife selector next matches blendBits phaseBits valuesBits\",\"rows\":[";
        bool comma=false;
        for(const auto& r:s.rows){
            if(comma)out<<',';comma=true;
            out<<'['<<r.serial<<','<<r.key.scope<<','<<r.key.grab<<','<<r.key.press<<','<<r.key.victim
               <<",\""<<r.event<<"\","<<r.tick<<','<<r.frame<<','<<r.us<<','<<r.seat<<','<<r.life<<','<<r.owner
               <<','<<r.target<<','<<r.caller<<','<<r.manager<<','<<r.index<<','<<r.skipped<<','<<r.known<<','<<r.result
               <<','<<r.controller<<','<<r.state<<','<<r.action<<','<<r.generation<<','<<r.move<<','<<r.pending
               <<','<<r.source<<','<<r.line<<','<<r.stack<<','<<r.table<<','<<r.cameraLife<<','<<r.selector
               <<','<<r.next<<','<<r.matches<<','<<std::bit_cast<unsigned>(r.blend)<<','<<std::bit_cast<unsigned>(r.phase)<<",[";
            for(unsigned i=0;i<4;++i)out<<(i?",":"")<<std::bit_cast<unsigned>(r.values[i]);
            out<<"]]";
        }
        out<<"]}";
    }
};
inline History<> history;
// Independent key space. A solo grab has no route, authority token or button press.
inline History<> solo;
inline void (*soloSample)(const Sample&){};
inline bool Watching(Id tick){return history.Live(tick)||solo.Live(tick);}
inline void Publish(Id scope,Sample s){
    history.Put(scope,s);
    if(solo.Live(s.tick)&&soloSample)soloSample(s);
}
inline bool Relevant(impact::Site site){
    using S=impact::Site;
    return site==S::Render||site==S::Set||site==S::Reset||site==S::Direct||
           site==S::Lock||site==S::Animated||site==S::Input;
}
}
