// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "grab_replay.hpp"
#include <cstring>

namespace standalone::deadly_bite {
using Id=std::uint64_t;
inline bool enabled{};
struct Hold {Id name,move;unsigned count,row;};
inline constexpr Id standing=8083828409592569798ULL;
inline constexpr std::array holds{
    Hold{0x5338de5a78a316a6ULL,standing,85,65},
    Hold{0x76883cbce76ce9dbULL,standing,73,61},
    Hold{0x8925be554133dbf7ULL,standing,62,50},
    Hold{0xbb45674a7b532b23ULL,5434236141430306187ULL,52,38},
    Hold{0x68c69550039c704dULL,16728387764016975362ULL,56,41},
    Hold{0x90f3c142ace354a7ULL,8880848629040183973ULL,56,41}
};
inline const Hold* Definition(Id name){
    for(const auto& h:holds)if(h.name==name)return &h;
    return nullptr;
}
struct Key {
    grab_replay::Cast cast{};
    Id at{},hit{},scope{},binding{},episode{},player{};
    bool Timely(Id now)const{return now>=at&&now-at<grab_replay::AcquireMs;}
};
struct Entry {
    Id at,hit,episode,scope,binding,request;
    const char* event;
    void Json(std::ostream& o)const{
        o<<"{\"at\":"<<at<<",\"hit\":"<<hit<<",\"episode\":"<<episode<<",\"scope\":"<<scope
         <<",\"binding\":"<<binding<<",\"request\":"<<request<<",\"event\":\""<<event<<"\"}";
    }
};
inline evidence::History<Entry,256> history;
enum Phase:Id {Closed,Open,Answered,Building,Built,Stock};
struct Ticket {
    Key key{};Id stamp{},request{};
    Phase State()const{return Phase(stamp&7);}
    void Note(const char* event,Id now)const{
        history.Add({now,key.hit,key.episode,key.scope,key.binding,request,event});
    }
};
// Only the channel publishes a new hold. A reader never waits for it or
// changes a newer hold, even if stock resumed on a different worker.
class Gate {
    static_assert(sizeof(Key)%sizeof(Id)==0&&std::is_trivially_copyable_v<Key>);
    std::array<std::atomic<Id>,sizeof(Key)/sizeof(Id)> words_{};
    std::atomic<Id> state_{},built_{};
    Id next_{};
public:
    bool Active()const{return state_.load()!=0;}
    bool Current(const Ticket& t)const{return t.stamp&&state_.load()==t.stamp;}
    bool BuiltFor(const Ticket& t)const{return built_.load()==(t.stamp>>3);}
    Phase Refresh(Ticket& t)const{
        const auto stamp=state_.load();
        if((stamp>>3)!=(t.stamp>>3))return Closed;
        t.stamp=stamp;return t.State();
    }
    bool Change(Ticket& t,Phase phase){
        auto prior=t.stamp;
        const auto desired=(prior&~Id{7})|phase;
        if(!prior||!state_.compare_exchange_strong(prior,desired))return false;
        t.stamp=desired;
        if(phase==Built)built_=desired>>3;
        return true;
    }
    Ticket Read()const{
        const auto s=state_.load();if(!s)return {};
        Ticket t{};
        for(size_t i=0;i<words_.size();++i){
            const Id word=words_[i];std::memcpy(reinterpret_cast<char*>(&t.key)+i*sizeof(Id),&word,sizeof(Id));
        }
        t.stamp=state_.load();
        return (s>>3)==(t.stamp>>3)?t:Ticket{};
    }
    bool Begin(const grab_replay::Cast& c,const injuries::Row& r,bool host){
        if(!enabled||!Definition(c.move.action)||!c.HitByGrabber(r.damage,host)||!(r.damage.amount>0)||
           !c.patientAction||!c.holderAction||!c.patientGeneration||!c.holderGeneration||
           !c.patientBody||!c.holderBody)return false;
        Ticket t{{c,r.at,r.damage.hit,r.scope,r.binding,r.episode,r.player},(++next_<<3)|Open};
        std::array<Id,sizeof(Key)/sizeof(Id)> words{};std::memcpy(words.data(),&t.key,sizeof(Key));
        state_=0;
        for(size_t i=0;i<words.size();++i)words_[i]=words[i];
        state_=t.stamp;t.Note("permit opened",r.at);return true;
    }
    // Never clear a replacement permit, even across a concurrent publication.
    bool Withdraw(Ticket t,Id now){
        const auto stamp=t.stamp;
        while(t.stamp&&(t.stamp>>3)==(stamp>>3)){
            auto expected=t.stamp;
            if(state_.compare_exchange_strong(expected,0)){t.Note("physical rescue exit verified",now);return true;}
            t.stamp=expected;
        }
        return false;
    }
    void Close(Id now,const char* why){
        if(!Active())return;
        const auto t=Read();state_=0;t.Note(why,now);
    }
};
inline Gate* local{};
}
