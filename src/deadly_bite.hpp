// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "grab_replay.hpp"
#include <bit>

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
    Id at{},hit{},scope{},binding{},episode{},player{},enemy{},victimSlot{},enemySlot{};
    Id victimLife{},enemyLife{},hold{},victimAction{},enemyAction{},victimGeneration{},enemyGeneration{};
    Id chain{},step{},context{},patientBody{},holderBody{};
    bool Action(Id action,Id generation)const{
        return action&&generation&&((action==victimAction&&generation==victimGeneration)||
            (action==enemyAction&&generation==enemyGeneration));
    }
    bool Next(victim_roots::Lineage l)const{
        return l.id==chain&&l.context==context&&l.step==step+1;
    }
    bool Due(Id now)const{return now>=at&&now-at>=grab_replay::AcquireMs;}
};
struct Entry {
    Id at,hit,age,episode,player,enemy,hold,generation,move;
    const char* event;
    void Json(std::ostream& o)const{
        o<<"{\"at\":"<<at<<",\"hit\":"<<hit<<",\"elapsedMs\":"<<age<<",\"episode\":"<<episode
         <<",\"victim\":"<<player<<",\"attacker\":"<<enemy<<",\"hold\":"<<hold<<",\"generation\":"<<generation
         <<",\"move\":"<<move<<",\"event\":\""<<event<<"\"}";
    }
};
inline evidence::History<Entry,256> history;
inline void Note(const Key& k,Id now,const char* event,Id move=0){
    history.Add({now,k.hit,now>=k.at?now-k.at:0,k.episode,k.player,k.enemy,k.hold,k.victimGeneration,move,event});
}
enum Phase:Id {Closed,Open,Constructing,Started,Cancelled};
struct Ticket {
    Key key{};Id stamp{};
    Phase State()const{return Phase(stamp&7);}
    explicit operator bool()const{return State()!=Closed;}
};
enum class Choice {Pass,Refuse,Reserve};
// The channel is the sole publisher. Readers may run on other fibers during
// stock construction. An old completion cannot release a newer reservation.
class Gate {
    using Words=std::array<Id,sizeof(Key)/sizeof(Id)>;
    std::array<std::atomic<Id>,std::tuple_size_v<Words>> words_{};
    std::atomic<Id> state_{};
    Id next_{};
    bool Change(Ticket t,Phase phase){
        const auto desired=(t.stamp&~Id{7})|phase;
        return state_.compare_exchange_strong(t.stamp,desired);
    }
public:
    bool Active()const{return (state_.load()&7)!=0;}
    Ticket Read()const{
        for(unsigned n=0;n<3;++n){
            const auto s=state_.load();
            if(!(s&7))return {};
            Words words{};
            for(size_t i=0;i<words.size();++i)words[i]=words_[i].load();
            if(s==state_.load())return {std::bit_cast<Key>(words),s};
        }
        return {};
    }
    bool Begin(const grab_replay::Cast& c,const injuries::Row& r,bool host){
        if(!enabled||!Definition(c.move.action)||!c.HitByGrabber(r.damage,host)||!(r.damage.amount>0)||
           !c.patientAction||!c.holderAction||!c.patientGeneration||!c.holderGeneration||
           !c.patientBody||!c.holderBody)return false;
        const Key k{r.at,r.damage.hit,r.scope,r.binding,r.episode,r.player,c.move.ownerEnemy,c.playerSlot,c.enemySlot,
            c.playerGeneration,c.enemyGeneration,c.move.action,c.patientAction,c.holderAction,c.patientGeneration,
            c.holderGeneration,c.lineage.id,c.lineage.step,c.lineage.context,c.patientBody,c.holderBody};
        state_=0;
        const auto words=std::bit_cast<Words>(k);
        for(size_t i=0;i<words.size();++i)words_[i]=words[i];
        state_=(++next_<<3)|Open;
        Note(k,k.at,"permit opened");return true;
    }
    bool Allows(const Ticket& t,Id now)const{
        return enabled&&t.State()==Open&&now>=t.key.at&&!t.key.Due(now)&&state_.load()==t.stamp;
    }
    bool Busy()const{const auto p=state_.load()&7;return p==Started||p==Constructing;}
    void Close(Id now,const char* why){
        const auto t=Read();
        state_.exchange(0);
        if(t)Note(t.key,now,why);
    }
    // Keep a veto for a selection that was already in flight when help won.
    bool Rescue(Id now){
        auto t=Read();
        if(!t)return !Active();
        if(t.State()==Cancelled)return true;
        if(t.State()!=Open||!Change(t,Cancelled))return false;
        Note(t.key,now,"permit closed by rescue");return true;
    }
    Choice Select(Ticket& t,Id now,Id move,bool exactPair,bool live){
        if(!t)return Choice::Pass;
        if(t.State()==Open&&(!exactPair||move!=Definition(t.key.hold)->move))return Choice::Pass;
        if(live&&Allows(t,now)&&Change(t,Constructing)){
            t.stamp=(t.stamp&~Id{7})|Constructing;
            Note(t.key,now,"commit allowed, permit closed",move);return Choice::Reserve;
        }
        Note(t.key,now,"commit refused",move);return Choice::Refuse;
    }
    void Finish(Ticket t,Id now,Id move,bool action){
        if(t.State()!=Constructing)return;
        const auto next=action?Started:t.key.Due(now)?Closed:Open;
        if(Change(t,next))Note(t.key,now,action?"move started":next==Open?"no action, permit returned":"no action, timed out",move);
    }
};
inline Gate* local{};
inline bool (*boundHolder)(Id){};
inline bool Gap(std::string_view gate){
    return gate=="victim action unreadable"||gate=="attacker action unreadable"||
        gate=="victim action changed during read"||gate=="attacker action changed during read";
}
}
