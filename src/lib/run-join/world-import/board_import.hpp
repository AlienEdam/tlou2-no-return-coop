#pragma once
#include "import_plan.hpp"
#include <span>

namespace world_import {
enum class BoardResult : unsigned {NotRequested,AlreadyMatched,Applied,Refused,RolledBack,RollbackFailed};
enum class BoardReason : unsigned {None,Context,Board,Settings,Length,Dictionary,Capacity,ModifierStorage,Setter,Readback};
struct BoardOutcome {
    BoardResult state{BoardResult::Refused};
    BoardReason reason{};
    std::uint32_t route{NoRoute};
    unsigned arrays{},writes{},restores{};
};
struct BoardChange {
    std::uint32_t route{};
    std::uint64_t key{};
    Box before{},after{};
};
struct BoardWork {
    Graph before{},expected{},observed{};
    std::array<Collection,MaxRoute> dictionaries{};
    std::array<BoardChange,MaxRoute*11> changes{};
    std::size_t count{};
};

inline Box BoardValue(const Encounter& e,std::uint64_t key) {
    for(std::size_t i=0;i<e.fields;++i)if(e.values[i].key==key)return e.values[i].box;
    return {};
}
inline bool BoardIdentity(const Collection& a,const Collection& b) {
    auto same=a;
    same.count=b.count;
    return SameCollection(same,b);
}
inline bool SetExpected(Encounter& e,std::uint64_t key,const Box& value) {
    auto end=e.values.begin()+e.fields;
    auto at=std::lower_bound(e.values.begin(),end,key,[](const Property& p,std::uint64_t k){return p.key<k;});
    if(at!=end && at->key==key) {
        if(value.tag)at->box=value;
        else {std::move(at+1,end,at);e.values[--e.fields]={};}
    } else if(value.tag) {
        if(e.fields>=e.values.size())return false;
        std::move_backward(at,end,end+1);
        *at={key,value};
        ++e.fields;
    }
    return true;
}
template<class Reader>
bool CurrentBoardValue(Reader& read,std::uint64_t game,const Encounter& e,const Collection& original,std::uint64_t key,Box& out) {
    Collection now;
    if(Resolve(read,game,e.name,true,now)!=Error::None || !BoardIdentity(now,original) || now.count>MaxFields)return false;
    std::array<Property,MaxFields> props{};
    if(!read(now.data,props.data(),now.count*sizeof(Property)) || !Stable(read,now,true))return false;
    out={};
    for(std::size_t i=0;i<now.count;++i)if(props[i].key==key){out=props[i].box;break;}
    return true;
}

// The receiver keeps its own encounter names, hero rewards and structure.
// Modifiers use a new game-owned collection, so reverting a dictionary restores
// its previous list without modifying any existing array or releasing its data.
template<class Reader,class Setter,class NewModifiers,class Guard>
BoardOutcome ImportBoard(Reader& read,Setter& set,NewModifiers& create,Guard& guard,std::uint64_t game,
    std::uint64_t structure,const Settings& live,const Target& target,BoardWork& work,
    const Graph* firstRouteSource=nullptr) {
    BoardOutcome out;
    auto refuse=[&](BoardReason reason){out.reason=reason;return out;};
    if(!guard())return refuse(BoardReason::Context);
    if(!Valid(target))return refuse(BoardReason::Board);
    if(live!=target.settings)return refuse(BoardReason::Settings);
    // A local first-route edit must never import a stale copy of the rest of
    // the board. Bind its plan to the exact source, including personal fields.
    if(firstRouteSource)work.before=*firstRouteSource;
    if(Capture(read,game,structure,work.before)!=Error::None ||
       (firstRouteSource && work.before!=*firstRouteSource))return refuse(BoardReason::Board);
    work.observed=work.before;
    if(Capture(read,game,structure,work.observed)!=Error::None || work.observed!=work.before)return refuse(BoardReason::Board);
    if(Matches(work.before,target)){out.state=BoardResult::AlreadyMatched;return out;}
    if(work.before.count!=target.count)return refuse(BoardReason::Length);

    for(std::uint32_t i=0;i<work.before.count;++i) {
        out.route=i;
        const auto& e=work.before.encounters[i];
        const auto& want=target.encounters[i];
        auto& c=work.dictionaries[i];
        c={};
        if(Resolve(read,game,e.name,true,c)!=Error::None || c.count!=e.fields)return refuse(BoardReason::Dictionary);
        for(std::size_t f=1;f<e.fields;++f)if(e.values[f-1].key>=e.values[f].key)return refuse(BoardReason::Dictionary);
        for(std::size_t j=0;j<i;++j) {
            const auto& other=work.dictionaries[j];
            if(other.process==c.process || other.entry==c.entry || other.node==c.node
                || (other.data<c.data+c.count*sizeof(Property) && c.data<other.data+other.count*sizeof(Property)))
                return refuse(BoardReason::Dictionary);
        }
        const auto needed=9u+static_cast<unsigned>((want.present&(1U<<Buddy))!=0)+static_cast<unsigned>(want.modifierCount!=0)
            +static_cast<unsigned>(BoardValue(e,Keys[Manual]).tag!=0);
        if(needed>c.capacity || needed>MaxFields)return refuse(BoardReason::Capacity);
    }

    work.expected=work.before;
    work.count=0;
    for(std::uint32_t i=0;i<work.before.count;++i) {
        // Even an empty native skulls array on a later route must survive.
        if(firstRouteSource && i!=0)continue;
        out.route=i;
        const auto& e=work.before.encounters[i];
        const auto& want=target.encounters[i];
        auto& expected=work.expected.encounters[i];
        const auto add=[&](unsigned field,Box before,Box after) {
            if(before==after)return true;
            if(work.count==work.changes.size() || !SetExpected(expected,Keys[field],after))return false;
            work.changes[work.count++]={i,Keys[field],before,after};
            return true;
        };
        const auto buddy=BoardValue(e,Keys[Buddy]);
        const auto skulls=BoardValue(e,Keys[Skulls]);
        const bool hasBuddy=(want.present&(1U<<Buddy))!=0;
        // Remove absent fields before adding missing ones, so insertion cannot grow the dictionary.
        if(!hasBuddy && !add(Buddy,buddy,{}))return refuse(BoardReason::Board);
        if(!want.modifierCount && !add(Skulls,skulls,{}))return refuse(BoardReason::Board);
        for(unsigned k=0;k<9;++k) {
            auto value=BoardValue(e,Keys[k]);
            auto changed=value;
            if(Canonical(Tags[k],value.payload)!=want.values[k])changed.payload=want.values[k];
            if(!add(k,value,changed))return refuse(BoardReason::Board);
        }
        if(hasBuddy) {
            auto value=buddy;
            value.payload=want.values[Buddy];value.tag=7;
            if(!add(Buddy,buddy,value))return refuse(BoardReason::Board);
        }
        if(want.modifierCount && (e.modifierCount!=want.modifierCount || e.modifiers!=want.modifiers)) {
            std::uint64_t name{};
            if(!guard() || !create(std::span(want.modifiers).first(want.modifierCount),name) || !name)
                return refuse(BoardReason::ModifierStorage);
            ++out.arrays;
            auto value=skulls;
            value.payload=name;value.tag=7;
            if(!add(Skulls,skulls,value))return refuse(BoardReason::Board);
        }
        expected.modifierCount=want.modifierCount;
        expected.modifiers=want.modifiers;
    }
    out.route=NoRoute;
    if(!Matches(work.expected,target) || !guard()
        || Capture(read,game,structure,work.observed)!=Error::None || work.observed!=work.before)return refuse(BoardReason::Readback);

    std::size_t attempted{};
    for(std::size_t i=0;i<work.count;++i) {
        const auto& change=work.changes[i];
        const auto& e=work.before.encounters[change.route];
        const auto& c=work.dictionaries[change.route];
        out.route=change.route;
        Box current{};
        if(!guard() || !CurrentBoardValue(read,game,e,c,change.key,current) || current!=change.before) {
            out.reason=BoardReason::Dictionary;break;
        }
        ++attempted;++out.writes;
        if(!set(c.process,change.key,change.after,change.before.tag!=0)) {
            out.reason=BoardReason::Setter;break;
        }
        if(!CurrentBoardValue(read,game,e,c,change.key,current) || current!=change.after) {
            out.reason=BoardReason::Readback;break;
        }
    }
    if(out.reason==BoardReason::None) {
        if(guard() && Capture(read,game,structure,work.observed)==Error::None
            && work.observed==work.expected && Matches(work.observed,target)) {
            out.route=NoRoute;out.state=BoardResult::Applied;return out;
        }
        out.reason=BoardReason::Readback;
    }
    if(!attempted)return out;
    bool restored=true;
    while(attempted) {
        const auto& change=work.changes[--attempted];
        const auto& e=work.before.encounters[change.route];
        const auto& c=work.dictionaries[change.route];
        Box current{};
        if(!CurrentBoardValue(read,game,e,c,change.key,current)){restored=false;continue;}
        if(current==change.before)continue;
        if(current!=change.after){restored=false;continue;}
        ++out.restores;
        if(!set(c.process,change.key,change.before,current.tag!=0)
            || !CurrentBoardValue(read,game,e,c,change.key,current) || current!=change.before)restored=false;
    }
    if(Capture(read,game,structure,work.observed)!=Error::None || work.observed!=work.before)restored=false;
    out.state=restored?BoardResult::RolledBack:BoardResult::RollbackFailed;
    return out;
}
}
