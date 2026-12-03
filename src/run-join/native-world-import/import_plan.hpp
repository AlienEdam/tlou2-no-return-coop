#pragma once
// Generalized existing-slot native world import (successor of the three-buddy
// trial in ../native-import-trial). The plan comes from a validated portable host
// world and two coherent captures of this PC's requested fresh structure. Every
// change is an EXISTING simple scalar in an encounter dictionary. Route or array
// resizing, key insertion/removal, modifier writes, settings differences, aliased
// dictionaries, unsorted keys and unknown types refuse the whole plan before the
// first engine setter. upgrade-manual, local names and box metadata/tail bytes
// are never written. The caller supplies the engine setter on the audited native
// script thread; this header makes no engine calls of its own.
#include "world_target.hpp"

namespace world_import {
// Tag 7 (StringId64) was applied live on process 80492. Tags 2 and 3 take the
// same native path, statically: 1bd9540 copies any new tag below 0xd as a plain
// box (14ce230, then 2c4380 overwrites the existing entry), and 1bd8180 releases
// the old value only when its descriptor tag (word +0x14, matched by 14cf760;
// the unregistered fallback holds 0) is 0xd or above. Not yet exercised live,
// so integer writes stay off unless the caller's policy enables them.
constexpr bool SimpleTag(unsigned tag) {return tag==2 || tag==3 || tag==7;}
struct Policy {bool integerTags{};};
inline constexpr std::size_t MaxOperations=MaxRoute*10;
inline constexpr std::uint32_t NoRoute=0xffffffffU;
enum class State : unsigned {Refused,Applied,RolledBack,RollbackFailed};
// 0-7 keep the trial's meanings.
enum class Reason : unsigned {None,Context,SourceGraph,Resolve,Slot,Changed,Setter,Readback,
    Target,Settings,Route,Presence,Modifiers,Alias,Type};
struct Operation {
    std::uint32_t route{},field{};
    std::uint64_t key{},name{},address{};
    Collection collection{};
    Box before{},after{};
};
struct Result {
    State state{State::Refused};Reason reason{Reason::None};
    std::uint32_t route{NoRoute}; // route entry that refused or failed, for diagnostics
    unsigned planned{},integerWrites{},setterCalls{},rollbackCalls{};
    bool personalAndOtherFieldsPreserved{};
};
struct Workspace {
    Graph before{},scratch{},expected{};
    std::array<Collection,MaxRoute> dictionaries{};
    std::uint32_t count{};
    std::array<Operation,MaxOperations> operations{};
};

// Detached planning over captured graphs only: no reads, no engine calls.
inline Reason PlanWorld(const Graph& before,const Target& target,const Policy& policy,Workspace& work,std::uint32_t& route) {
    work.count=0;work.expected=before;route=NoRoute;
    if(!Valid(target))return Reason::Target;
    if(!before.count || before.count!=target.count)return Reason::Route;
    for(std::uint32_t i=0;i<before.count;++i) {
        route=i;
        const auto& e=before.encounters[i];const auto& want=target.encounters[i];
        // The native store is an unsigned-SID lower-bound search.
        for(std::size_t f=1;f<e.fields;++f)if(e.values[f-1].key>=e.values[f].key)return Reason::Slot;
        Node have;
        if(!NodeFrom(e,have))return Reason::SourceGraph;
        if(have.present!=want.present)return Reason::Presence;
        if(have.modifierCount!=want.modifierCount || have.modifiers!=want.modifiers)return Reason::Modifiers;
        for(std::uint32_t f=0;f<e.fields;++f) {
            const auto& p=e.values[f];std::size_t k=0;
            for(;Keys[k]!=p.key;++k){}
            if(k==Skulls || k==Manual || have.values[k]==want.values[k])continue;
            if(!SimpleTag(p.box.tag) || (p.box.tag!=7 && !policy.integerTags))return Reason::Type;
            if(work.count==MaxOperations)return Reason::Target;
            auto& op=work.operations[work.count++];op={};
            op.route=i;op.field=f;op.key=p.key;op.name=e.name;op.before=p.box;
            op.after=p.box;op.after.payload=want.values[k];
            work.expected.encounters[i].values[f].box=op.after;
        }
    }
    route=NoRoute;
    // Complete detached preflight: the whole plan must yield the host world.
    return Matches(work.expected,target)?Reason::None:Reason::Target;
}

inline bool SameCollection(const Collection& a,const Collection& b) {
    return a.process==b.process && a.data==b.data && a.count==b.count && a.capacity==b.capacity
        && a.entry==b.entry && a.node==b.node && a.generation==b.generation && a.handle==b.handle;
}
template<class Reader> bool SameSlot(Reader& read,std::uint64_t game,const Operation& op,Box& box) {
    Collection now;
    if(Resolve(read,game,op.name,true,now)!=Error::None || !SameCollection(now,op.collection))return false;
    std::uint64_t key{};
    return Read(read,op.address-8,key) && key==op.key && Read(read,op.address,box) && Stable(read,now,true);
}

template<class Reader,class Setter,class Guard>
Result Apply(Reader& read,Setter& set,Guard& guard,std::uint64_t game,std::uint64_t structure,
    const Settings& live,const Target& target,const Policy& policy,Workspace& work) {
    Result result;
    if(!guard()){result.reason=Reason::Context;return result;}
    if(!Valid(target)){result.reason=Reason::Target;return result;}
    // Settings application is not implemented: this PC must already have
    // generated the host's mode, seed, template and effective difficulty.
    if(live!=target.settings){result.reason=Reason::Settings;return result;}
    if(Capture(read,game,structure,work.before)!=Error::None
        || Capture(read,game,structure,work.scratch)!=Error::None || work.before!=work.scratch) {
        result.reason=Reason::SourceGraph;return result;
    }
    result.reason=PlanWorld(work.before,target,policy,work,result.route);
    if(result.reason!=Reason::None)return result;
    result.planned=work.count;
    // No two route entries may share native dictionary storage, or a write for
    // one encounter would also change another.
    for(std::uint32_t i=0;i<work.before.count;++i) {
        auto& c=work.dictionaries[i];c={};result.route=i;
        if(Resolve(read,game,work.before.encounters[i].name,true,c)!=Error::None
            || c.count!=work.before.encounters[i].fields){result.reason=Reason::Resolve;return result;}
        for(std::uint32_t j=0;j<i;++j) {
            const auto& o=work.dictionaries[j];
            if(o.process==c.process || o.entry==c.entry || o.node==c.node
                || (o.data<c.data+c.count*sizeof(Property) && c.data<o.data+o.count*sizeof(Property))) {
                result.reason=Reason::Alias;return result;
            }
        }
    }
    result.route=NoRoute;
    for(std::uint32_t i=0;i<work.count;++i) {
        auto& op=work.operations[i];
        op.collection=work.dictionaries[op.route];op.address=op.collection.data+op.field*sizeof(Property)+8;
        Box current{};
        if(!SameSlot(read,game,op,current) || current!=op.before){result.reason=Reason::Changed;result.route=op.route;return result;}
    }
    // Preflight the entire plan again before the first engine setter invocation.
    if(!guard() || Capture(read,game,structure,work.scratch)!=Error::None || work.scratch!=work.before) {
        result.reason=Reason::Changed;return result;
    }
    std::uint32_t attempted{};
    for(std::uint32_t i=0;i<work.count;++i) {
        const auto& op=work.operations[i];Box current{};
        if(!guard() || !SameSlot(read,game,op,current) || current!=op.before){result.reason=Reason::Changed;result.route=op.route;break;}
        // A failed call may already have written, so it counts as attempted.
        ++attempted;++result.setterCalls;
        if(op.after.tag!=7)++result.integerWrites;
        if(!set(op.collection.process,op.key,op.after)){result.reason=Reason::Setter;result.route=op.route;break;}
        if(!SameSlot(read,game,op,current) || current!=op.after){result.reason=Reason::Readback;result.route=op.route;break;}
    }
    if(result.reason==Reason::None) {
        if(guard() && Capture(read,game,structure,work.scratch)==Error::None && work.scratch==work.expected
            && Matches(work.scratch,target)) {
            result.state=State::Applied;result.personalAndOtherFieldsPreserved=true;return result;
        }
        result.reason=Reason::Readback;
    }
    if(!attempted)return result;
    // Restore only slots still bound to the same live native collection and
    // containing exactly our before/after box. Never overwrite unrelated data
    // or a recycled container when attempting recovery.
    bool restored=true;
    while(attempted) {
        const auto& op=work.operations[--attempted];Box current{};
        if(!guard() || !SameSlot(read,game,op,current)){restored=false;continue;}
        if(current==op.before)continue;
        if(current!=op.after){restored=false;continue;}
        ++result.rollbackCalls;
        if(!set(op.collection.process,op.key,op.before)
            || !SameSlot(read,game,op,current) || current!=op.before)restored=false;
    }
    if(!guard() || Capture(read,game,structure,work.scratch)!=Error::None || work.scratch!=work.before)restored=false;
    result.state=restored?State::RolledBack:State::RollbackFailed;
    result.personalAndOtherFieldsPreserved=restored;
    return result;
}
}
