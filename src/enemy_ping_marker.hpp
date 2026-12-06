#pragma once
#include "enemy_ping.hpp"

namespace standalone::enemy_ping {
template<class Child> class VisibleChildren {
    struct Entry {Child child{};bool active{},touched{};};
    std::array<Entry,Capacity> entries_{};
    std::array<unsigned,Capacity> occupied_{};
    unsigned count_{};
    bool KeptElsewhere(unsigned slot,const Child& child) const{
        for(unsigned i=0;i<count_;++i){const unsigned other=occupied_[i];
            if(other!=slot&&entries_[other].touched&&entries_[other].child==child)return true;}
        return false;
    }
public:
    bool Any() const{return count_!=0;}
    template<class Hide> void Keep(unsigned slot,const Child& child,Hide hide){
        if(slot>=Capacity)return;
        auto& entry=entries_[slot];
        if(!entry.active){occupied_[count_++]=slot;entry.active=true;}
        else if(entry.child!=child&&!KeptElsewhere(slot,entry.child))hide(entry.child);
        entry.child=child;entry.touched=true;
    }
    template<class Hide> void Finish(Hide hide,bool all=false){
        unsigned i=0;
        while(i<count_){
            const auto slot=occupied_[i];auto& entry=entries_[slot];
            if(!all&&entry.touched){++i;continue;}
            if(all||!KeptElsewhere(slot,entry.child))hide(entry.child);
            entry={};occupied_[i]=occupied_[--count_];
        }
        for(i=0;i<count_;++i)entries_[occupied_[i]].touched=false;
    }
};

// Only the VM thread touches this cache. The roster continues to attest the
// exact room, enemy occurrence, faction and death state on EVERY display frame.
// The expensive SID-to-actor lookup runs on first presentation of a mark.
template<class Actor> class MarkerAnchors {
    using Ptr=std::uintptr_t;
    struct Anchor {
        Target target{};Id sid{};std::uint32_t book{};Id until{},retry{};
        Actor actor{};Ptr body{};
    };
    std::array<Anchor,Capacity> slots_{};
    bool touched_{};
public:
    void Clear(){if(touched_){slots_={};touched_=false;}}
    template<class Bind,class Current,class Show>
    bool Present(const Visual& mark,Id now,unsigned age,Bind bind,Current current,Show show){
        if(!mark.target||!mark.serial||mark.body.state!=Availability::Live||!mark.body.id||
           !mark.body.book||mark.body.slot>=slots_.size()||age>=LifetimeMs)return false;
        auto& row=slots_[mark.body.slot];touched_=true;
        if(row.target!=mark.target||row.sid!=mark.body.id||row.book!=mark.body.book||now>=row.until){
            row={};row.target=mark.target;row.sid=mark.body.id;row.book=mark.body.book;
        }
        row.until=std::max(row.until,now+(LifetimeMs-std::min(age,mark.youngestAge)));
        if(!row.body){
            if(now<row.retry)return false;
            row.retry=now+50;
            const auto [who,object]=bind(row.sid);
            if(!object||who.id!=row.sid||!current(who,object))return false;
            row.actor=who;row.body=object;
        }
        // A retired handle never rebinds a still-active mark to a new occupant.
        return current(row.actor,row.body)&&show(row.actor,Opacity(age));
    }
};
}
