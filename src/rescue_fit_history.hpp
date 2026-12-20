#pragma once
#include "combat_notes.hpp"
#include "search_capture.hpp"
#include "rescue_condition.hpp"
#include "grapple_rescue.hpp"

namespace standalone::rescue_fit {
using interactions::U;
namespace fit=rescue_condition;
namespace gr=grapple_rescue;
struct Rating {
    U tick{},ticket{},move{};
    rescue_reference::Seed key{};
    fit::Observation observation{};
};
inline interactions::History<Rating,96> ratings;
struct Decision {
    U scope{},tick{},sequence{},grab{},press{},hostId{},guestId{};
    bool host{},victimHost{},remote{};
    const char* reason{};
};
inline interactions::History<Decision,96> decisions;
inline void Outcome(U scope,U tick,const gr::Attempt& id,bool host,U sequence,bool remote,const char* reason){
    if(!interactions::enabled||!id.press||id.grab.variant!=gr::Variant::Wall)return;
    const auto& g=id.grab;
    decisions.Put({scope,tick,sequence,g.token,id.press,g.target.host,g.target.guest,host,g.victimHost,remote,reason});
}
inline void Predicate(const rescue_reference::Row& row,const fit::Observation& obs){
    if(interactions::enabled&&row.seed.wall&&row.seed.press)
        ratings.Put({row.tick,row.ticket,row.move,row.seed,obs});
}
// A worker can finish on another fiber. Read only the completed ticket, and
// release the search mutex before inspecting the cast or publishing anything.
inline void Finish(search_capture::Key ticket,const rescue_reference::Seed& seed){
    namespace sc=search_capture;
    const bool wall=interactions::enabled&&seed.wall;
    if(!ticket||(!wall&&seed.victimHost))return;
    melee_trace::ErrorState preserve;
    U move{};
    std::vector<rescue_reference::Row> references;
    std::vector<fit::Observation> ratingsCopy;
    {
        std::unique_lock guard(sc::mutex,std::try_to_lock);
        if(!guard){++ratings.lost;return;}
        const auto it=std::find_if(sc::completed.begin(),sc::completed.end(),[&](const auto& s){return s.key==ticket;});
        if(it==sc::completed.end()||it->ambiguous){++ratings.lost;return;}
        move=it->press.move;
        references=std::move(it->references);
        if(wall)for(const auto& obs:it->ratings)if(obs.move==move&&obs.predicate)ratingsCopy.push_back(obs);
    }
    rescue_reference::Row row{};row.seed=seed;row.ticket=ticket.serial;row.move=move;
    row.tick=GetTickCount64();
    for(const auto& obs:ratingsCopy)Predicate(row,obs);
    if(seed.victimHost)return;
    // The guest reference still includes the original VM operands. Its native
    // cast is a post-decision observation, never a predicate-time assertion.
    if(references.empty())references.push_back(row);
    for(auto& ref:references){
        ref.Sample(unsigned(ref.pc));
        rescue_reference::searches.Add(ref);
    }
}
inline void Write(std::ostream& out,const Rating& r){
    const auto& k=r.key;
    out<<"{\"scope\":"<<k.scope<<",\"host\":"<<k.host<<",\"victimHost\":"<<k.victimHost
       <<",\"tick\":"<<r.tick<<",\"ticket\":"<<r.ticket<<",\"grab\":"<<k.token<<",\"press\":"<<k.press
       <<",\"hostId\":"<<k.hostId<<",\"guestId\":"<<k.guestId<<",\"generation\":"<<k.handles[2].generation
       <<",\"move\":"<<r.move<<",\"checks\":{";
    const auto& a=r.observation;
    auto call=[&](unsigned pc)->fit::Value{
        for(unsigned i=0;i<std::size(fit::Calls);++i)if(fit::Calls[i].pc==pc)return a.calls[i].result;
        return {};
    };
    // Raw values from executed checks only. A missing operand is not false.
    const std::array<fit::Value,16> values{a.attackData,a.defenderSymbol,a.physicalDead,a.approach,a.facing,
        a.actors[0].characterResult,a.actors[1].characterResult,a.actors[0].weaponResult,a.actors[1].weaponResult,
        call(255),a.distance,call(361),a.referenceResult,call(500),call(536),call(559)};
    for(unsigned i=0;i<values.size();++i){
        if(i)out<<',';
        out<<'"'<<fit::Names[i]<<"\":";
        if(a.rootMatched&&values[i])out<<*values[i];else out<<"null";
    }
    out<<"},\"predicate\":";fit::Json(out,a);out<<'}';
}
inline void Json(std::ostream& out){
    out<<"{\"localPredicates\":";ratings.Write(out,Write,1024*1024);
    out<<",\"outcomes\":";
    decisions.Write(out,[](auto& o,const Decision& d){
        o<<"{\"scope\":"<<d.scope<<",\"tick\":"<<d.tick<<",\"sequence\":"<<d.sequence<<",\"grab\":"<<d.grab
         <<",\"press\":"<<d.press<<",\"hostId\":"<<d.hostId<<",\"guestId\":"<<d.guestId<<",\"host\":"<<d.host
         <<",\"victimHost\":"<<d.victimHost<<",\"remoteDecision\":"<<d.remote<<",\"result\":\""<<d.reason<<"\"}";
    });
    out<<'}';
}
}
