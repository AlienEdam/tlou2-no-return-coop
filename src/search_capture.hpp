#pragma once
#include "freeze_telemetry.hpp"
#include "lib/join-run/native_memory.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "rescue_condition.hpp"
#include <mutex>
#include <sstream>
#include <vector>

namespace standalone::search_capture {
using W=std::uint64_t;
namespace mem=native_join::native;
inline bool rescue{},fitVm{};
inline bool Enabled(){return rescue||fitVm;}
struct Press {
    W press{},scope{},move{},seat{};
    std::array<W,3> actors{};
    std::array<unsigned,3> generations{};
    rescue_event::OwnerOffer ownerOffer{};
    rescue_reference::Seed reference{};
};
struct Key {W params{},serial{};bool operator==(const Key&)const=default;explicit operator bool()const{return serial!=0;}};
struct Leaf {
    W move{},predicate{};unsigned listed{},excluded{},typedMiss{},typedPass{},serial{},worker{},accepted{},declined{},vmYes{},vmNo{};
};
struct HelperSample {
    W row{},slot{},process{};unsigned generation{};
    bool handleRead{};
};
struct SearchSummary {
    Key key{};Press press{};freeze::Ticket parent{};
    W invocation{},callerFiber{},set{},explicitMove{},lookup{},selected{};
    const char* early{};const char* gatherSource="unobserved";
    int groups=-1,total=-1;
    unsigned leaves{},unreadable{},unlisted{};
    bool active{},found{},interrupted{},ambiguous{},referenceRecorded{};
    std::array<Leaf,64> entries{};
    unsigned rated{},lostRatings{};
    std::optional<HelperSample> beforePrepare,secondUse;
    Leaf* Entry(W move){
        if(!move)return nullptr;
        for(unsigned i=0;i<leaves;++i)if(entries[i].move==move)return &entries[i];
        if(leaves==entries.size()){++unlisted;return nullptr;}
        entries[leaves].move=move;return &entries[leaves++];
    }
};
struct Search : SearchSummary {
    std::vector<rescue_condition::Observation> ratings;
    void Save(const rescue_condition::Observation& observation){
        if(ratings.size()<128)ratings.push_back(observation);else ++lostRatings;
    }
};
inline Press (*identify)(W){};
inline std::mutex mutex;
inline std::array<Search,64> searches,completed;
inline W completedCount{};
inline W next{},lost{};inline std::atomic<unsigned> active{};
inline Key Begin(W params,Press press,freeze::Context parent){
    if(!params||(!press.press&&!fitVm))return {};
    std::lock_guard guard(mutex);
    for(auto& s:searches)if(s.active&&s.key.params==params){s.ambiguous=true;++lost;return {};}
    for(unsigned n=0;n<searches.size();++n){
        const auto seq=++next;auto& s=searches[seq%searches.size()];
        if(s.active)continue;
        s={};s.active=true;s.key={params,seq};s.press=press;s.parent=parent.ticket;s.invocation=parent.invocation;
        s.callerFiber=reinterpret_cast<W>(GetCurrentFiber());++active;return s.key;
    }
    ++lost;return {};
}
inline Key Lookup(W params){
    if(!active.load(std::memory_order_relaxed))return {};
    std::lock_guard guard(mutex);
    for(const auto& s:searches)if(s.active&&!s.ambiguous&&s.key.params==params)return s.key;
    return {};
}
template<class F> inline void Note(Key k,F change){
    if(!k)return;
    std::lock_guard guard(mutex);auto& s=searches[k.serial%searches.size()];
    if(s.active&&!s.ambiguous&&s.key==k)change(s);
}
inline void End(Key k,bool returned,bool found,W output){
    if(!k)return;
    W def{},move{};
    if(found&&output&&mem::Read(output,def)&&def)mem::Read(def,move);
    rescue_reference::Row row{};
    {
        std::lock_guard guard(mutex);auto& s=searches[k.serial%searches.size()];
        if(!s.active||s.key!=k)return;
        s.found=found;s.selected=move;s.interrupted=!returned;s.active=false;--active;
        if(!s.early&&!found)s.early=!returned?"interrupted":s.total==0?"empty gather":s.total>0?"no selection after gather":"unobserved";
        if(s.press.reference.sample&&!s.referenceRecorded){
            row.seed=s.press.reference;row.ticket=k.serial;row.move=s.press.move;
        }
        if(s.press.press)completed[completedCount++%completed.size()]=std::move(s);
        s={};
    }
    if(row.ticket){row.Sample(0);rescue_reference::searches.Add(row);}
}
inline void Early(W params,const char* reason){
    if(rescue)Note(Lookup(params),[&](Search& s){if(!s.early)s.early=reason;});
}
inline void Gather(W params,W list){
    const auto k=Lookup(params);if(!k||!rescue)return;
    W set{},setId{},lookup{},single{};
    const bool source=mem::Read(params+0x4a30,set)&&mem::Read(params+0x4a38,lookup)&&mem::Read(params+0x4a40,single);
    if(source&&set)mem::Read(set,setId);
    int groups{},total{};
    const bool ok=list&&mem::Read(list+0x300,groups)&&mem::Read(list+0x304,total)&&groups>=0&&groups<=64&&total>=0;
    Note(k,[&](Search& s){
        s.set=setId;s.lookup=lookup;s.explicitMove=single;
        if(source&&set)s.gatherSource="selected set";
        if(!ok){++s.unreadable;return;}
        s.groups=groups;s.total=total;int read{};
        for(int n=0;n<groups;++n){
            int count{};W values{};
            if(!mem::Read(list+0x200+4ull*n,count)||count<0||count>total-read||
               !mem::Read(list+8ull*n,values)||(!values&&count)){++s.unreadable;break;}
            for(int i=0;i<count;++i){
                W id{};
                if(read>=512){++s.unlisted;return;}
                if(!mem::Read(values+8ull*i,id)){++s.unreadable;return;}
                ++read;if(auto* e=s.Entry(id))++e->listed;
            }
        }
        if(read!=total)++s.unreadable;
    });
}
inline void Exclusions(W params,W header,unsigned countAt,unsigned idsAt,unsigned mask){
    const auto k=Lookup(params);if(!k||!rescue)return;
    unsigned count{};W items{};
    if(!header)return;
    if(!mem::Read(header+countAt,count)||count>512||(count&&!mem::Read(header+idsAt,items))){
        Note(k,[](auto& s){++s.unreadable;});return;
    }
    Note(k,[&](auto& s){
        for(unsigned i=0;i<count;++i){
            W id{};if(!mem::Read(items+8ull*i,id)){++s.unreadable;break;}
            for(unsigned j=0;j<s.leaves;++j)if(s.entries[j].move==id)s.entries[j].excluded|=mask;
        }
    });
}
struct Rating {Key key;W move{},common{},wire{},episode{},phase{};bool worker{};rescue_condition::Observation* candidate{};};
inline r21_enemy_evaluation::FiberValues<Rating> ratings;
inline r21_enemy_evaluation::FiberValues<Key> finds;
inline constexpr std::size_t StatusBytes=128*1024,StatusTickets=16,StatusCandidates=8;
inline std::string Json(){
    struct Slot {Key key;unsigned index;};
    std::array<Slot,128> slots{};
    unsigned count{},included{};W dropped{};
    const auto at=[](unsigned i)->const Search&{return i<completed.size()?completed[i]:searches[i-completed.size()];};
    {
        std::lock_guard guard(mutex);dropped=lost;
        for(unsigned i=0;i<slots.size();++i){
            const auto& row=at(i);
            if(row.key&&row.press.press&&(i<completed.size()||row.active))slots[count++]={row.key,i};
        }
    }
    std::sort(slots.begin(),slots.begin()+count,[](auto a,auto b){return a.key.serial>b.key.serial;});
    std::string status="{\"searches\":[";
    for(unsigned i=0;i<count&&i<StatusTickets;++i){
        Search s;std::size_t stored{};{
            std::lock_guard guard(mutex);const auto& row=at(slots[i].index);
            if(row.key!=slots[i].key)continue;
            static_cast<SearchSummary&>(s)=row;
            stored=row.ratings.size();
            s.ratings.assign(row.ratings.begin(),row.ratings.begin()+(std::min)(StatusCandidates,stored));
        }
        std::ostringstream out;
        out<<"{\"ticket\":"<<s.key.serial<<",\"params\":"<<s.key.params<<",\"press\":"<<s.press.press
           <<",\"seat\":"<<s.press.seat<<",\"scope\":"<<s.press.scope<<",\"requestedMove\":"<<s.press.move<<",\"actors\":[";
        for(unsigned j=0;j<3;++j){if(j)out<<',';out<<'['<<s.press.actors[j]<<','<<s.press.generations[j]<<']';}
        out<<"],\"earlyExit\":\""<<(s.early?s.early:"none")<<"\",\"source\":\""<<s.gatherSource<<"\",\"set\":"<<s.set
           <<",\"explicitMove\":"<<s.explicitMove<<",\"lookup\":"<<s.lookup<<",\"groups\":"<<s.groups<<",\"count\":"<<s.total
           <<",\"found\":"<<s.found<<",\"selected\":"<<s.selected<<",\"active\":"<<s.active<<",\"ambiguous\":"<<s.ambiguous
           <<",\"unreadable\":"<<s.unreadable<<",\"unlisted\":"<<s.unlisted<<",\"entries\":[";
        for(unsigned j=0;j<s.leaves;++j){const auto& e=s.entries[j];if(j)out<<',';
            out<<"{\"move\":"<<e.move<<",\"listed\":"<<e.listed<<",\"exclusions\":"<<e.excluded<<",\"typedMiss\":"<<e.typedMiss
               <<",\"typedPass\":"<<e.typedPass<<",\"caller\":"<<e.serial<<",\"worker\":"<<e.worker<<",\"predicate\":"<<e.predicate
               <<",\"scriptYes\":"<<e.vmYes<<",\"scriptNo\":"<<e.vmNo<<",\"accepted\":"<<e.accepted<<",\"declined\":"<<e.declined<<'}';
        }
        out<<']';
        const auto helper=[&](const char* name,const std::optional<HelperSample>& sample){
            out<<",\""<<name<<"\":";
            if(!sample){out<<"null";return;}
            out<<"{\"row\":"<<sample->row<<",\"handleRead\":"<<sample->handleRead<<",\"slot\":"<<sample->slot
               <<",\"generation\":"<<sample->generation<<",\"process\":"<<sample->process<<'}';
        };
        helper("helperBeforePreparation",s.beforePrepare);helper("helperAtSecondUse",s.secondUse);
        out<<",\"rated\":"<<s.rated<<",\"lostRatings\":"<<s.lostRatings<<",\"candidateResults\":[";
        std::string candidates,failures,firstFailure;
        unsigned failuresIncluded{},emitted{};
        // Budget the legacy single/object array and the per-ticket counters before accepting a candidate.
        const auto base=status.size()+static_cast<std::size_t>(out.tellp())+256;
        if(base>StatusBytes)break;
        for(const auto& candidate:s.ratings){
            std::ostringstream body;rescue_condition::Json(body,candidate);const auto full=body.str();
            const auto ref=candidate.failedPredicate?
                "{\"ordinal\":"+std::to_string(candidate.ordinal)+",\"move\":"+std::to_string(candidate.move)+
                ",\"failedConditionIndex\":"+std::to_string(failuresIncluded)+"}":full;
            auto used=base+candidates.size()+failures.size()+firstFailure.size()+ref.size()+2;
            if(candidate.failedPredicate)used+=full.size()*(failuresIncluded?1:2);
            if(used>StatusBytes)break;
            if(emitted++)candidates+=',';
            candidates+=ref;
            if(candidate.failedPredicate){
                if(failuresIncluded++)failures+=',';else firstFailure=full;
                failures+=full;
            }
        }
        out<<candidates<<"],\"failedCondition\":"<<(firstFailure.empty()?"null":firstFailure)
           <<",\"failedConditions\":["<<failures<<"],\"omittedCandidates\":"<<stored-emitted<<'}';
        auto row=out.str();
        // Leave room for the comma and the fixed-size trailer including both decimal counters.
        if(status.size()+row.size()+128>StatusBytes)break;
        if(included++)status+=',';
        status+=row;
    }
    status+="],\"unavailable\":"+std::to_string(dropped)+",\"omittedTickets\":"+std::to_string(count-included)+"}";
    return status;
}
}
