#pragma once
// No AI buddy in co-op encounters (user decision, 2026-11-04). The generator runs
// normally; at the run-info callback every `buddy` field of the fresh run is
// removed, leaving encounters like the ones that never had a buddy. Blocking the
// buddy pool does not do this: run-gen--score-buddies still writes a field holding
// null. See ../native-encounter-log/SCRIPT-FINDINGS.md.
//
// Native path, audited on disk: 1bd9540 given a tag-0 box calls 1bd92f0, which runs
// the release helper 1bd8180 (nothing for simple tags) and the erase helper 316130
// (shifts later entries down, lowers the count; never reallocates). So storage and
// capacity stay the same, and putting a field back cannot resize the dictionary.
//
// Defense (Holdout) needs its buddy, so a run containing one refuses the whole
// removal before any engine call. Nothing else in the dictionaries is written.
#include "../native-world-import/import_plan.hpp"

namespace run_settings {
using namespace world_import;
inline constexpr std::int32_t DefenseMode=2; // encounter--game-mode-to-string: Assault Survival Defense Siege Boss
enum class RemovalState : unsigned {Refused,Removed,RolledBack,RollbackFailed};
enum class RemovalReason : unsigned {None,Context,SourceGraph,Resolve,Slot,Defense,Alias,Changed,Setter,Readback};
struct RemovalResult {
    RemovalState state{RemovalState::Refused};RemovalReason reason{RemovalReason::None};
    std::uint32_t route{NoRoute}; // route entry that refused or failed, for diagnostics
    unsigned planned{},removeCalls{},restoreCalls{};
    bool everythingElsePreserved{};
};
struct BuddyField {std::uint32_t route{},field{};std::uint64_t name{};Box box{};};
struct RemovalWork {
    Graph before{},scratch{},expected{};
    std::array<Collection,MaxRoute> dictionaries{};
    std::uint32_t count{};
    std::array<BuddyField,MaxRoute> fields{};
};

// Detached planning over a captured graph: no reads, no engine calls.
inline RemovalReason PlanRemoval(const Graph& before,RemovalWork& work,std::uint32_t& route) {
    work.count=0;work.expected=before;route=NoRoute;
    for(std::uint32_t i=0;i<before.count;++i) {
        route=i;
        const auto& e=before.encounters[i];
        // The native store is an unsigned-SID lower-bound search.
        for(std::size_t f=1;f<e.fields;++f)if(e.values[f-1].key>=e.values[f].key)return RemovalReason::Slot;
        Node have;
        if(!NodeFrom(e,have))return RemovalReason::SourceGraph;
        if(!(have.present&(1U<<Buddy)))continue;
        if(static_cast<std::int32_t>(have.values[1])==DefenseMode)return RemovalReason::Defense;
        std::uint32_t field=0;
        while(e.values[field].key!=Keys[Buddy])++field;
        work.fields[work.count++]={i,field,e.name,e.values[field].box};
        auto& out=work.expected.encounters[i];
        for(std::uint32_t f=field;f+1<out.fields;++f)out.values[f]=out.values[f+1];
        out.values[--out.fields]={};
    }
    route=NoRoute;
    return RemovalReason::None;
}
// Everything about the live dictionary except its count, which removal changes.
inline bool SameLive(const Collection& a,const Collection& b) {
    return a.process==b.process && a.data==b.data && a.capacity==b.capacity
        && a.entry==b.entry && a.node==b.node && a.generation==b.generation && a.handle==b.handle;
}
// The dictionary is the same live object and holds exactly this encounter's fields.
template<class Reader>
bool Holds(Reader& read,std::uint64_t game,const BuddyField& op,const Collection& original,const Encounter& e) {
    Collection now;
    if(Resolve(read,game,op.name,true,now)!=Error::None || !SameLive(now,original) || now.count!=e.fields)return false;
    std::array<Property,MaxFields> values{};
    if(!read(now.data,values.data(),e.fields*sizeof(Property)))return false;
    for(std::size_t f=0;f<e.fields;++f)if(values[f]!=e.values[f])return false;
    return Stable(read,now,true);
}

// set(process,key,box,existed) calls the engine setter on the audited native script
// thread and reports whether it returned the same process and the expected
// existed flag. A tag-0 box removes; any other tag stores.
template<class Reader,class Setter,class Guard>
RemovalResult RemoveBuddies(Reader& read,Setter& set,Guard& guard,std::uint64_t game,std::uint64_t structure,RemovalWork& work) {
    RemovalResult result;
    if(!guard()){result.reason=RemovalReason::Context;return result;}
    if(Capture(read,game,structure,work.before)!=Error::None
        || Capture(read,game,structure,work.scratch)!=Error::None || work.before!=work.scratch) {
        result.reason=RemovalReason::SourceGraph;return result;
    }
    result.reason=PlanRemoval(work.before,work,result.route);
    if(result.reason!=RemovalReason::None)return result;
    result.planned=work.count;
    // No two route entries may share native dictionary storage, or removing one
    // encounter's field would also change another.
    for(std::uint32_t i=0;i<work.before.count;++i) {
        auto& c=work.dictionaries[i];c={};result.route=i;
        if(Resolve(read,game,work.before.encounters[i].name,true,c)!=Error::None
            || c.count!=work.before.encounters[i].fields){result.reason=RemovalReason::Resolve;return result;}
        for(std::uint32_t j=0;j<i;++j) {
            const auto& o=work.dictionaries[j];
            if(o.process==c.process || o.entry==c.entry || o.node==c.node
                || (o.data<c.data+c.count*sizeof(Property) && c.data<o.data+o.count*sizeof(Property))) {
                result.reason=RemovalReason::Alias;return result;
            }
        }
    }
    result.route=NoRoute;
    // Preflight the entire plan again before the first engine setter invocation.
    if(!guard() || Capture(read,game,structure,work.scratch)!=Error::None || work.scratch!=work.before) {
        result.reason=RemovalReason::Changed;return result;
    }
    const auto key=Keys[Buddy];
    std::uint32_t attempted{};
    for(std::uint32_t i=0;i<work.count;++i) {
        const auto& op=work.fields[i];
        const auto& c=work.dictionaries[op.route];
        if(!guard() || !Holds(read,game,op,c,work.before.encounters[op.route])) {
            result.reason=RemovalReason::Changed;result.route=op.route;break;
        }
        // A failed call may already have removed it, so it counts as attempted.
        ++attempted;++result.removeCalls;
        if(!set(c.process,key,Box{},true)){result.reason=RemovalReason::Setter;result.route=op.route;break;}
        if(!Holds(read,game,op,c,work.expected.encounters[op.route])){result.reason=RemovalReason::Readback;result.route=op.route;break;}
    }
    if(result.reason==RemovalReason::None) {
        if(guard() && Capture(read,game,structure,work.scratch)==Error::None && work.scratch==work.expected) {
            result.state=RemovalState::Removed;result.everythingElsePreserved=true;return result;
        }
        result.reason=RemovalReason::Readback;
    }
    if(!attempted)return result;
    // Put back only fields whose dictionary is still the same live object holding
    // exactly the state we left. Never overwrite unrelated changes or a recycled
    // container when attempting recovery.
    bool restored=true;
    while(attempted) {
        const auto& op=work.fields[--attempted];
        const auto& c=work.dictionaries[op.route];
        if(!guard()){restored=false;continue;}
        if(Holds(read,game,op,c,work.before.encounters[op.route]))continue;
        if(!Holds(read,game,op,c,work.expected.encounters[op.route])){restored=false;continue;}
        ++result.restoreCalls;
        if(!set(c.process,key,op.box,false) || !Holds(read,game,op,c,work.before.encounters[op.route]))restored=false;
    }
    if(!guard() || Capture(read,game,structure,work.scratch)!=Error::None || work.scratch!=work.before)restored=false;
    result.state=restored?RemovalState::RolledBack:RemovalState::RollbackFailed;
    result.everythingElsePreserved=restored;
    return result;
}
}
