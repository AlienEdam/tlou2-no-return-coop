#pragma once
#include "grapple_rescue.hpp"
#include "melee_trace.hpp"
#include "ordinary_transition.hpp"
#include <sstream>

namespace standalone::grapple_rescue {
inline std::atomic<Id> soloTargetPresses{},noStockSearch{},noStockPredicate{};
struct TraceRow {
    Id tick{},frame{},scope{};
    Attempt id{};
    const char* event{};
    Id value{};
    std::array<Id,3> actors{};
    std::array<unsigned,3> generations{};
    RescueDraws draws{};
    bool measured{};
    const char* reason{};
};
class Journal {
    std::mutex mutex_;
    std::array<TraceRow,192> rows_{};
    Id count_{};
public:
    void Note(const char* event,Id scope,const Attempt& id,Id value=0,
              std::array<Id,3> actors={},std::array<unsigned,3> gens={},const RescueDraws* draws=nullptr,
              const char* reason=nullptr){
        std::lock_guard lock(mutex_);
        rows_[count_++%rows_.size()]={melee_trace::Now(),ordinary_transition::Frame(),scope,id,event,value,actors,gens,
                                      draws?*draws:RescueDraws{},draws!=nullptr,reason};
    }
    std::string Json(){
        std::ostringstream s;std::lock_guard lock(mutex_);s<<"{\"total\":"<<count_
            <<",\"reservedSinglePerformerTarget\":"<<soloTargetPresses.load()<<",\"startWithoutSearch\":"<<noStockSearch.load()
            <<",\"searchWithoutPredicate\":"<<noStockPredicate.load()<<",\"events\":[";
        const Id first=count_>(Id)rows_.size()?count_-rows_.size():0;
        for(Id i=first;i<count_;++i){
            const auto& r=rows_[i%rows_.size()];const auto& g=r.id.grab;
            if(i!=first)s<<',';s<<"{\"event\":\""<<r.event<<"\",\"qpc\":"<<r.tick<<",\"frame\":"<<r.frame
                <<",\"scope\":"<<r.scope<<",\"victimHost\":"<<g.victimHost<<",\"grab\":"<<g.token<<",\"press\":"<<r.id.press
                <<",\"target\":["<<g.target.spawner<<','<<g.target.occurrence<<','<<g.target.host<<','<<g.target.guest
                <<"],\"variant\":\""<<(g.variant==Variant::Wall?"wall":"open")<<"\",\"value\":"<<r.value;
            if(r.reason)s<<",\"reason\":\""<<r.reason<<'\"';
            if(r.actors[0])s<<",\"actors\":["<<r.actors[0]<<','<<r.actors[1]<<','<<r.actors[2]<<"],\"generations\":["
                           <<r.generations[0]<<','<<r.generations[1]<<','<<r.generations[2]<<']';
            if(r.measured){s<<",\"helperVictimInfected\":[";
                for(unsigned j=0;j<3;++j){if(j)s<<',';const auto& d=r.draws[j];s<<'['<<d.clip<<','<<d.phase;
                    for(unsigned k=0;k<3;++k)s<<','<<d.world.position[k];for(float q:d.world.rotation)s<<','<<q;s<<']';}
                s<<']';}
            s<<'}';
        }
        s<<"]}";return s.str();
    }
};
inline Journal journal;
inline void NoteRefusal(Id scope,const Message& message){
    journal.Note("rescue refused",scope,message.id,0,{}, {},nullptr,Name(message.decision?message.decision->refusal:Refusal::Legacy));
}
}
