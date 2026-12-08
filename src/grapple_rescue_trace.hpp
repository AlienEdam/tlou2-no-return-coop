#pragma once
#include "grapple_rescue.hpp"
#include "melee_trace.hpp"
#include "ordinary_transition.hpp"
#include <sstream>

namespace standalone::grapple_rescue {
inline std::atomic<Id> soloTargetPresses{},noStockSearch{},noStockPredicate{};
inline std::atomic<Id> rearApproachReservations{},ownerRearApproachSearches{};
inline std::atomic<Id> ownerPreparedHelperEmpties{};
struct SearchRole {
    Id actor{};
    unsigned generation{};
    bool prepared{},matches{},emptyHandle{};
};
struct HelperCopy {
    bool selfVerified{},handleRead{},emptyHandle{};
    unsigned generation{};
};
struct SearchWitness {
    std::array<SearchRole,2> before{},after{};
    std::optional<std::array<SearchRole,2>> prepared;
    std::optional<HelperCopy> helperCopy;
    const char* preparationRefusal{};
    unsigned candidates{},named{},enabled{},vmCalls{};
    Id predicate{},vmHelper{},vmInfected{};
    bool found{};
    std::optional<bool> rearApproach{};
};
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
    std::optional<SearchWitness> search{};
};
class Journal {
    std::mutex mutex_;
    std::array<TraceRow,192> rows_{};
    Id count_{};
public:
    void Note(const char* event,Id scope,const Attempt& id,Id value=0,
              std::array<Id,3> actors={},std::array<unsigned,3> gens={},const RescueDraws* draws=nullptr,
              const char* reason=nullptr,const SearchWitness* search=nullptr){
        std::lock_guard lock(mutex_);
        rows_[count_++%rows_.size()]={melee_trace::Now(),ordinary_transition::Frame(),scope,id,event,value,actors,gens,
                                      draws?*draws:RescueDraws{},draws!=nullptr,reason,search?std::optional{*search}:std::nullopt};
    }
    std::string Json(){
        std::ostringstream s;std::lock_guard lock(mutex_);s<<"{\"total\":"<<count_
            <<",\"reservedSinglePerformerTarget\":"<<soloTargetPresses.load()<<",\"startWithoutSearch\":"<<noStockSearch.load()
            <<",\"searchWithoutPredicate\":"<<noStockPredicate.load()<<",\"rearApproachReservations\":"<<rearApproachReservations.load()
            <<",\"ownerRearApproachSearches\":"<<ownerRearApproachSearches.load()
            <<",\"ownerPreparedHelperEmpties\":"<<ownerPreparedHelperEmpties.load()<<",\"events\":[";
        const Id first=count_>(Id)rows_.size()?count_-rows_.size():0;
        for(Id i=first;i<count_;++i){
            const auto& r=rows_[i%rows_.size()];const auto& g=r.id.grab;
            if(i!=first)s<<',';s<<"{\"event\":\""<<r.event<<"\",\"qpc\":"<<r.tick<<",\"frame\":"<<r.frame
                <<",\"scope\":"<<r.scope<<",\"victimHost\":"<<g.victimHost<<",\"grab\":"<<g.token<<",\"press\":"<<r.id.press
                <<",\"target\":["<<g.target.spawner<<','<<g.target.occurrence<<','<<g.target.host<<','<<g.target.guest
                <<"],\"variant\":\""<<(g.variant==Variant::Wall?"wall":"open")<<"\",\"value\":"<<r.value;
            if(r.reason)s<<",\"reason\":\""<<r.reason<<'\"';
            if(r.search){
                const auto& w=*r.search;
                s<<",\"stockSearch\":{\"candidates\":"<<w.candidates<<",\"named\":"<<w.named<<",\"enabled\":"<<w.enabled
                 <<",\"namedVmCalls\":"<<w.vmCalls<<",\"predicate\":"<<w.predicate<<",\"vmHelper\":"<<w.vmHelper
                 <<",\"vmInfected\":"<<w.vmInfected<<",\"found\":"<<w.found;
                if(w.rearApproach)s<<",\"ownerRearApproach\":"<<*w.rearApproach;
                if(w.preparationRefusal)s<<",\"preparationRefusal\":\""<<w.preparationRefusal<<'"';
                if(w.helperCopy){
                    const auto& copy=*w.helperCopy;
                    s<<",\"helperCopy\":{\"selfVerified\":"<<copy.selfVerified<<",\"handleRead\":"<<copy.handleRead
                     <<",\"emptyHandle\":"<<copy.emptyHandle<<",\"generation\":"<<copy.generation<<'}';
                }
                const auto roles=[&](const char* key,const auto& pair){
                    s<<",\""<<key<<"\":[";
                    for(unsigned n=0;n<pair.size();++n){
                        const auto& role=pair[n];if(n)s<<',';
                        s<<"{\"actor\":"<<role.actor<<",\"generation\":"<<role.generation
                         <<",\"prepared\":"<<role.prepared<<",\"matches\":"<<role.matches<<",\"emptyHandle\":"<<role.emptyHandle<<'}';
                    }
                    s<<']';
                };
                roles("before",w.before);
                if(w.prepared)roles("prepared",*w.prepared);
                roles("after",w.after);s<<'}';
            }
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
