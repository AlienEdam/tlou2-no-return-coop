#pragma once
#include "r20_awareness_state.hpp"
#include <sstream>
#include <string_view>

namespace standalone::enemy_weapons {
using Id=std::uint64_t;
using Target=r20_awareness::Target;
enum class Decision { Idle, Request, Waiting, Matched };
inline bool Competes(Id owner,Id requested){return owner&&requested!=owner;}

struct Draw {
    Id origin{},wanted{},since{},last{};
    bool pending{},matched{};
    Decision Observe(Id binding,Id weapon,std::optional<Id> hands,Id now){
        if(!binding||!weapon){*this={};return Decision::Idle;}
        if(binding!=origin){*this={};origin=binding;}
        if(weapon!=wanted){wanted=weapon;pending=false;matched=false;since=0;}
        if(!hands)return Decision::Idle;
        if(*hands==wanted){
            const bool first=!matched;matched=true;pending=false;
            return first?Decision::Matched:Decision::Idle;
        }
        matched=false;
        if(!pending){pending=true;since=now;}
        if(last&&now>=last&&now-last<=300)return Decision::Waiting;
        last=now;return Decision::Request;
    }
};

template<class Lookup,class ReadId,class SameOwner>
std::optional<Id> StableHands(Lookup lookup,ReadId read,SameOwner current){
    std::uintptr_t object{},again{};Id sid{};
    if(!current()||!lookup(object))return {};
    if(object&&(!read(object,sid)||!sid))return {};
    if(!lookup(again)||again!=object||!current())return {};
    return sid;
}
template<class Ask,class Report> void FollowHands(Draw& draw,Id origin,Id weapon,std::optional<Id> hands,Id now,Ask ask,Report report){
    const auto choice=draw.Observe(origin,weapon,hands,now);
    if(choice==Decision::Matched){
        report("guest-hands-matched",draw.since?now-draw.since:0);draw.since=0;
    }else if(choice==Decision::Request){
        const auto accepted=ask();
        report(!accepted?"controller-unavailable":*accepted?"guest-draw-requested":"guest-draw-refused",now-draw.since);
    }
}

struct Note {
    Id hostBoot{},guestBoot{};unsigned run{},encounter{};Target target{};
    Id weapon{},held{},at{},wait{};const char* event{};Id repeats{1};
};
class Journal {
    std::mutex mutex_;std::array<Note,128> rows_{};Id count_{};
public:
    void Put(const nr_enemy::Link& link,Target target,Id weapon,Id held,Id now,Id wait,const char* event){
        std::lock_guard lock(mutex_);
        if(std::string_view(event)=="guest-choice-refused"){
            const auto kept=(std::min)(count_,static_cast<Id>(rows_.size()));
            for(Id back=1;back<=kept;++back){
                auto& prior=rows_[(count_-back)%rows_.size()];
                if(prior.target!=target)continue;
                if(prior.hostBoot==link.hostBoot&&prior.guestBoot==link.joinBoot&&prior.run==link.run&&
                   prior.encounter==link.encounter&&prior.weapon==weapon&&prior.held==held&&
                   std::string_view(prior.event)==event){++prior.repeats;return;}
                break;
            }
        }
        rows_[count_++%rows_.size()]={link.hostBoot,link.joinBoot,link.run,link.encounter,target,weapon,held,now,wait,event};
    }
    std::string Json(){
        std::array<Note,128> rows;Id end{};
        {std::lock_guard lock(mutex_);rows=rows_;end=count_;}
        std::ostringstream out;out<<"{\"total\":"<<end<<",\"events\":[";
        auto start=end>(Id)rows.size()?end-rows.size():0;
        for(Id i=start;i<end;++i){
            const auto& r=rows[i%rows.size()];if(i!=start)out<<',';
            out<<"{\"serial\":"<<i+1<<",\"hostBoot\":"<<r.hostBoot<<",\"guestBoot\":"<<r.guestBoot<<",\"run\":"<<r.run
               <<",\"encounter\":"<<r.encounter<<",\"spawner\":"<<r.target.spawner<<",\"occurrence\":"<<r.target.ordinal
               <<",\"hostId\":"<<r.target.hostId<<",\"guestId\":"<<r.target.guestId<<",\"weapon\":"<<r.weapon
               <<",\"held\":"<<r.held<<",\"tick\":"<<r.at<<",\"waitMs\":"<<r.wait<<",\"repeats\":"<<r.repeats<<",\"event\":\""<<r.event<<"\"}";
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
}
