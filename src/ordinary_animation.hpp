#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <sstream>
#include <string_view>
#include <tuple>
#include <utility>

namespace standalone::ordinary_animation {
enum class Life {Pending, Bound, Local, Terminal, Removed};
inline constexpr std::array LifeNames{"pending","bound","playingLocally","terminal","removed"};
enum class Outcome {Stored, Deferred, Suppressed, Refused};
inline constexpr std::array OutcomeNames{"stored","deferred","suppressed","refused"};
struct State {Life life{Life::Pending};const char* cause{"awaiting first playback binding"};};
struct Slot {std::uint64_t spawner{};std::uint16_t ordinal{};State state{};};
using Key=std::pair<std::uint64_t,std::uint16_t>;
struct Decision {State state{};const char* detail{"invalid ordinary envelope"};bool suppressed{};};
struct Stamp {std::uint64_t tick{};std::uint32_t sequence{};};
struct Range {
    std::uint64_t count{};
    Stamp first{},last{};
    void Add(Stamp s){if(!count++)first=s;last=s;}
};
struct Row {
    Range arrivals{};
    std::array<Range,LifeNames.size()> states{};
    std::array<std::uint64_t,OutcomeNames.size()> outcomes{};
    std::map<std::tuple<Life,std::string_view,std::string_view>,Range> reasons{};
    Decision first{},last{};
};
// Keep all occurrences of the current receiving encounter, including ones with no combat slot.
// A teardown with no new ordinary envelopes leaves the last encounter available in status.
class Journal {
    mutable std::mutex lock_;
    std::uint64_t scope_{},count_{};
    std::map<Key,Row> rows_;
public:
    void Note(std::uint64_t scope,Key key,Stamp stamp,const Decision& decision,Outcome outcome){
        std::lock_guard guard(lock_);
        if(scope!=scope_){scope_=scope;rows_.clear();count_=0;}
        ++count_;
        auto& row=rows_[key];
        if(!row.arrivals.count)row.first=decision;
        row.last=decision;
        row.arrivals.Add(stamp);
        row.states[static_cast<unsigned>(decision.state.life)].Add(stamp);
        row.reasons[{decision.state.life,decision.state.cause,decision.detail}].Add(stamp);
        ++row.outcomes[static_cast<unsigned>(outcome)];
    }
    std::string Json()const{
        std::uint64_t scope,count;std::map<Key,Row> rows;
        {std::lock_guard guard(lock_);scope=scope_;count=count_;rows=rows_;}
        std::ostringstream out;
        const auto range=[&](const Range& r){
            out<<"\"count\":"<<r.count<<",\"firstSequence\":"<<r.first.sequence<<",\"firstTick\":"<<r.first.tick
               <<",\"lastSequence\":"<<r.last.sequence<<",\"lastTick\":"<<r.last.tick;
        };
        const auto decision=[&](const Decision& d){
            out<<"{\"state\":\""<<LifeNames[static_cast<unsigned>(d.state.life)]<<"\",\"cause\":\""<<d.state.cause
               <<"\",\"decision\":\""<<d.detail<<"\"}";
        };
        out<<"{\"scope\":"<<scope<<",\"arrived\":"<<count<<",\"byOccurrence\":[";
        bool comma=false;
        for(const auto& [key,row]:rows){
            if(comma)out<<',';comma=true;
            out<<"{\"spawner\":"<<key.first<<",\"occurrence\":"<<key.second<<',';range(row.arrivals);
            out<<",\"first\":";decision(row.first);out<<",\"last\":";decision(row.last);
            out<<",\"outcomes\":{";
            for(unsigned i=0;i<OutcomeNames.size();++i){if(i)out<<',';out<<'"'<<OutcomeNames[i]<<"\":"<<row.outcomes[i];}
            out<<"},\"states\":{";bool more=false;
            for(unsigned i=0;i<LifeNames.size();++i)if(row.states[i].count){
                if(more)out<<',';more=true;out<<'"'<<LifeNames[i]<<"\":{";range(row.states[i]);out<<'}';
            }
            out<<"},\"reasons\":[";more=false;
            for(const auto& [why,observed]:row.reasons){
                if(more)out<<',';more=true;
                const auto& [life,cause,detail]=why;
                out<<"{\"state\":\""<<LifeNames[static_cast<unsigned>(life)]<<"\",\"cause\":\""<<cause
                   <<"\",\"decision\":\""<<detail<<"\",";range(observed);out<<'}';
            }
            out<<"]}";
        }
        out<<"]}";return out.str();
    }
};
}
