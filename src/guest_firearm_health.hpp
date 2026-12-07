#pragma once
#include "guest_hit_owners.hpp"
#include <array>
#include <atomic>
#include <mutex>

namespace standalone::guest_combat::firearm_health {
using Ptr=std::uintptr_t;
using Change=hits::HealthChange;
struct Sample;
struct Group {
    Sample* first{};
    Sample* writer{};
    float initial{},cursor{};
    std::array<Change,16> claimed{};
    unsigned used{};
    bool shared{},untrusted{};
};
inline std::mutex lock;
inline std::array<Group,32> groups;
inline std::atomic<unsigned> occupied{};

// Only concurrently executing native gun contacts for the same HP component share a ledger.
// A group keeps real HP endpoints so an observer can never be charged the same loss twice.
struct Sample {
    Group* group{};Sample* next{};Sample* alias{};
    Ptr image{},body{},component{},fiber{},event{};Actor actor{};hits::Scope scope{};
    bool reconciled{},combined{},disjoint{};float entered{};
    Change attributed{},remainder{};

    bool Read(float& hp)const{
        Ptr checked{};return ReadHealth(image,actor,body,component,checked,hp);
    }
    bool Same(const Sample& other)const{
        return scope==other.scope&&actor==other.actor&&body==other.body&&component==other.component;
    }
    void Credit(float before,float after){
        if(after>=before)return;
        if(!attributed.Valid())attributed={before,after};
        else if(attributed.after==before)attributed.after=after;
        else disjoint=true;
    }
    static void Advance(Group& g,float hp){
        if(hp>g.cursor){g.untrusted=true;return;}
        if(g.writer)g.writer->Credit(g.cursor,hp);
        g.cursor=hp;
    }
    void Enter(Ptr base,const Actor& victim,Ptr address,Ptr hp,hits::Scope room,Ptr sourceEvent){
        if(!base||!address||!hp||!room)return;
        image=base;actor=victim;body=address;component=hp;scope=room;event=sourceEvent;
        fiber=IsThreadAFiber()?reinterpret_cast<Ptr>(GetCurrentFiber()):((static_cast<Ptr>(GetCurrentThreadId())<<1)|1);
        std::lock_guard hold(lock);
        Group* unused{};
        for(auto& g:groups){
            if(!g.first){if(!unused)unused=&g;continue;}
            if(Same(*g.first)){
                for(auto* outer=g.first;outer;outer=outer->next)
                    if(sourceEvent&&outer->fiber==fiber&&outer->event==event){alias=outer;return;}
                group=&g;break;
            }
        }
        if(!group)group=unused;
        if(!group){reconciled=true;return;}
        float at{};
        if(!Read(at)){if(group->first)group->untrusted=true;group=nullptr;reconciled=true;return;}
        entered=at;
        if(group->first){
            Advance(*group,at);
            for(const auto* other=group->first;other;other=other->next)if(fiber!=other->fiber)group->shared=true;
        }else{group->initial=group->cursor=at;++occupied;}
        next=group->first;group->first=this;
    }
    void Mark(){
        if(alias){alias->Mark();return;}
        if(!group)return;
        std::lock_guard hold(lock);float hp{};
        if(!Read(hp)){group->untrusted=true;return;}
        Advance(*group,hp);group->writer=this;
    }
    void EndWrite(Ptr hpComponent){
        if(alias){alias->EndWrite(hpComponent);return;}
        if(!group||hpComponent!=component)return;
        std::lock_guard hold(lock);
        if(group->writer!=this)return;
        float hp{};if(Read(hp))Advance(*group,hp);else group->untrusted=true;
        group->writer=nullptr;
    }
    // The returned interval is either exactly witnessed or the sole remaining physical loss.
    // A gap with no identified writer never supplies a shot-specific animation descriptor.
    void Leave(bool returned){
        if(alias){alias=nullptr;return;}
        if(!group)return;
        std::lock_guard hold(lock);
        auto& g=*group;float end{};
        if(!returned||!Read(end))g.untrusted=true;
        else Advance(g,end);
        if(g.writer==this)g.writer=nullptr;
        auto** link=&g.first;
        while(*link&&*link!=this)link=&(*link)->next;
        if(*link)*link=next;
        reconciled=g.shared||g.untrusted;
        if(!reconciled&&g.first&&returned&&entered>end){
            if(g.used<g.claimed.size())g.claimed[g.used++]={entered,end};
            else g.untrusted=true;
        }
        if(reconciled){
            Change exact=attributed;attributed={};
            if(!g.untrusted&&!disjoint&&exact.Valid()&&g.used<g.claimed.size()){
                bool free=true;
                for(unsigned i=0;i<g.used;++i)
                    if((std::min)(exact.before,g.claimed[i].before)>(std::max)(exact.after,g.claimed[i].after))free=false;
                if(free){g.claimed[g.used++]=exact;attributed=exact;}
            }
            if(!g.first&&!g.untrusted&&end<g.initial){
                // Trim already-issued intervals from both ends. A noncontiguous remainder
                // cannot be represented by one native wound and is deliberately left unclaimed.
                Change left{g.initial,end};
                for(unsigned pass=0;pass<g.used;++pass)for(unsigned i=0;i<g.used;++i){
                    const auto used=g.claimed[i];
                    if(left.before==used.before)left.before=used.after;
                    if(left.after==used.after)left.after=used.before;
                }
                bool free=left.Valid();
                for(unsigned i=0;i<g.used;++i)
                    if((std::min)(left.before,g.claimed[i].before)>(std::max)(left.after,g.claimed[i].after))free=false;
                if(free){
                    if(attributed.Valid())remainder=left;
                    else{attributed=left;combined=true;}
                }
            }
        }
        if(!g.first){g={};--occupied;}
        next=nullptr;group=nullptr;
    }
};

// A competing game-authored write can make an otherwise plausible owner interval ambiguous.
inline void Foreign(Ptr component,const Sample* local){
    if(!component||!occupied.load(std::memory_order_relaxed))return;
    std::lock_guard hold(lock);
    if(local&&local->alias)local=local->alias;
    for(auto& g:groups)if(g.first&&g.first->component==component&&(!local||local->group!=&g)){
        g.untrusted=true;g.writer=nullptr;
    }
}
}
