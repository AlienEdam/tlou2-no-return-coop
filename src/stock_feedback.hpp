#pragma once
#include "hit_types.hpp"

namespace standalone::r18_stock_feedback {
using Id=std::uint64_t;
using Key=nr_runner::Key;
inline constexpr Id SettleMs=220,LifeMs=480,PollMs=24,MaxUnobservedMs=140;
struct Hit {
    Key key{};Id source{};unsigned generation{};Id serial{},at{},observed{};bool settled{};
};
enum class Decision { Wait, Protected, AlreadyReacting, Lost, Ready };
inline Decision Classify(const Hit& hit,Id now,bool sameActors,bool paired,bool reacting=false){
    if(!hit.key||!sameActors||now<hit.at||now-hit.at>LifeMs)return Decision::Lost;
    if(paired)return Decision::Protected;
    if(reacting)return Decision::AlreadyReacting;
    const auto prior=hit.observed?hit.observed:hit.at;
    if(now<prior||now-prior>MaxUnobservedMs)return Decision::Lost;
    return now-hit.at>=SettleMs?Decision::Ready:Decision::Wait;
}
class Queue {
    std::array<Hit,24> hits_{};
    mutable std::mutex lock_;
    std::atomic<unsigned> pending_{};
    unsigned cursor_{};
public:
    std::atomic<Id> posted{},protectedHits{},alreadyReacting{},lost{},ready{},overflow{};
    bool Has()const{return pending_.load(std::memory_order_acquire)!=0;}
    bool Post(Key key,Id source,unsigned generation,Id serial,Id now){
        if(!key||!source||source==key.id||!generation||!serial||!now)return false;
        std::lock_guard guard(lock_);
        Hit* free=nullptr;Hit* retired=nullptr;
        for(auto& h:hits_){
            if(h.key&&(now<h.at||now-h.at>(h.settled?hits::LifeMs:LifeMs))){
                if(!h.settled){--pending_;++lost;}
                h={};
            }
            if(h.key&&h.serial==serial&&h.key.host==key.host&&h.key.peer==key.peer&&h.key.run==key.run&&h.key.encounter==key.encounter)return false;
            if(!free&&!h.key)free=&h;
            if(h.settled&&(!retired||h.at<retired->at))retired=&h;
        }
        if(!free)free=retired;
        if(!free){++overflow;return false;}
        *free={key,source,generation,serial,now,0};++pending_;++posted;return true;
    }
    Hit Next(Id now){
        if(!Has())return {};
        std::lock_guard guard(lock_);
        for(unsigned n=0;n<hits_.size();++n){
            const auto& h=hits_[cursor_];cursor_=(cursor_+1)%static_cast<unsigned>(hits_.size());
            if(h.key&&!h.settled&&(!h.observed||now<h.observed||now-h.observed>=PollMs))return h;
        }
        return {};
    }
    bool Observe(const Hit& hit,Id now,Decision decision){
        if(!hit.key||!hit.serial)return false;
        std::lock_guard guard(lock_);
        for(auto& h:hits_)if(!h.settled&&h.key==hit.key&&h.serial==hit.serial&&h.source==hit.source&&h.generation==hit.generation&&h.at==hit.at&&h.observed==hit.observed){
            if(decision==Decision::Wait){h.observed=now;return false;}
            h.settled=true;--pending_;
            if(decision==Decision::Protected)++protectedHits;
            else if(decision==Decision::AlreadyReacting)++alreadyReacting;
            else if(decision==Decision::Lost)++lost;
            else ++ready;
            return decision==Decision::Ready;
        }
        return false;
    }
    void Clear(){if(Has()){std::lock_guard guard(lock_);hits_={};pending_=0;cursor_=0;}}
};
inline Queue queue;
}
