#pragma once
#include "r27_guest_dodge.hpp"
#include "r28_grab.hpp"
#include "r97_melee.hpp"
#include "r97_roots.hpp"
#include "world-sync/native-enemy-candidate-v15/types.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <mutex>

namespace standalone::r28_victim {
using Id=std::uint64_t;
using Cause=nr_enemy::HitCause;
using Phase=r97_melee::VisualPhase;
inline constexpr Id PressAllowance=50,InitialDodge=260,PollSlack=40;
struct Owner {
    Id scope{},id{};std::uintptr_t body{};std::uint32_t generation{};
    explicit operator bool()const{return scope&&id&&body&&generation;}
    bool operator==(const Owner&)const=default;
};
struct Source {
    Id host{},guest{};
    explicit operator bool()const{return host&&guest;}
    bool operator==(const Source&)const=default;
};
struct Threat {
    Source source{};std::uintptr_t body{};std::uint32_t generation{};Id spawner{};std::uint16_t ordinal{};
    explicit operator bool()const{return source&&body&&generation&&spawner;}
    bool operator==(const Threat&)const=default;
};
inline Owner Victim(const Phase& p){return {p.scope,p.playerId,p.playerActor,p.playerGeneration};}
inline Source Attacker(const Phase& p){return {p.hostId,p.guestId};}
inline Cause Classify(Id move){
    if(r28_grab::Classify(move)!=r28_grab::Phase::None)return Cause::Grab;
    return r97_melee::OrdinaryNpcAttack(move)?Cause::Ordinary:Cause::Other;
}
struct Stage {
    Phase phase{};Id first{},last{},end{};Cause cause{};
    bool At(Id time,Id before=0)const{
        if(!first||!time||(time<first&&first-time>before))return false;
        if(end&&time>=end)return false;
        return time<=last||time-last<=r97_melee::PhaseWindow::Life;
    }
};
// Signed NPC actions can precede or follow their associated health datagram. Keep
// closed records so a retransmission is judged against the attacker at contact.
class Stages {
    using History=std::array<Stage,8>;
    struct Row {History stages{};unsigned next{};};
    mutable std::mutex lock_;
    std::array<Row,128> rows_{};
    unsigned used_{};
public:
    void Note(unsigned slot,const Phase& phase,Id at,bool end){
        if(slot>=rows_.size()||!phase.episode||!phase.name||!at||!Victim(phase)||!Attacker(phase)||
           !phase.spawner||!phase.enemyActor||!phase.enemyGeneration)return;
        std::lock_guard guard(lock_);
        auto& row=rows_[slot];
        auto& current=row.stages[(row.next+row.stages.size()-1)%row.stages.size()];
        if(current.phase==phase){
            if(at<current.last)return;
            if(end){if(!current.end)current.end=at;}
            else if(!current.end)current.last=at;
            return;
        }
        if(end||(current.first&&current.phase.scope>phase.scope)||(current.first&&current.phase.scope==phase.scope&&
            (current.phase.episode>=phase.episode||at<current.last)))return;
        if(current.first&&!current.end)current.end=at;
        row.stages[row.next++%row.stages.size()]={phase,at,at,0,Classify(phase.name)};
        used_=(std::max)(used_,slot+1);
    }
    Stage At(unsigned slot,const Owner& owner,Source source,std::uintptr_t body,std::uint32_t generation,Id at)const{
        if(slot>=rows_.size()||!owner||!source||!body||!generation)return {};
        std::lock_guard guard(lock_);Stage result{};
        for(const auto& stage:rows_[slot].stages){
            const auto& p=stage.phase;
            if(stage.At(at)&&stage.first>=result.first&&Victim(p)==owner&&Attacker(p)==source&&
               p.enemyActor==body&&p.enemyGeneration==generation)result=stage;
        }
        return result;
    }
    Threat TargetAt(const Owner& owner,Id at,Id target=0)const{
        if(!owner||!at)return {};
        std::lock_guard guard(lock_);Threat result{};
        for(unsigned i=0;i<used_;++i)for(const auto& stage:rows_[i].stages){
            const auto& p=stage.phase;
            if(stage.cause==Cause::Other||Victim(p)!=owner||!stage.At(at,PressAllowance)||(target&&p.guestId!=target))continue;
            const Threat source{Attacker(p),p.enemyActor,p.enemyGeneration,p.spawner,p.ordinal};
            if(result&&result!=source)return {}; // A solo action cannot identify which of two overlapping attackers it countered.
            result=source;
        }
        return result;
    }
};
inline Stages hostStages,guestStages;
inline void NoteStage(unsigned slot,const Phase& p,Id at,bool end){
    (p.host?hostStages:guestStages).Note(slot,p,at,end);
}
struct Evasion {bool dodged{},timed{};std::int64_t relative{};};
struct NativeThreats {
    Threat candidate{};bool uncertain{};
    void Observe(const Threat& source,const melee_query::Reading& action,Id player,Id aiTarget,bool targetKnown){
        if(!source||!action.valid){uncertain=true;return;}
        if(action.attacker!=source.source.guest||!r97_melee::OrdinaryNpcAttack(action.move))return;
        if(!action.defender&&!targetKnown){uncertain=true;return;}
        if((action.defender?action.defender:aiTarget)!=player)return;
        if(candidate&&candidate!=source)uncertain=true;
        else candidate=source;
    }
    Threat Unique()const{return uncertain?Threat{}:candidate;}
};
class Dodges {
    struct Chain {Id first{},running{},end{};Threat source{};Id target{},probed{},nativeAt{};};
    std::mutex lock_;
    Owner owner_{};std::array<Chain,8> chains_{};unsigned next_{};
    Id sampled_{};bool active_{};
public:
    void Observe(const Owner& owner,const melee_query::Reading& read,Id now,const Stages& stages){
        if(!owner||!now||!read.valid)return;
        const bool solo=guest_dodge::SoloDodge(read,owner.id);
        const bool counter=read.attacker==owner.id&&nr_dodge::CounterMove(read.move);
        std::lock_guard guard(lock_);
        if(owner!=owner_){owner_=owner;chains_={};next_=0;active_=false;sampled_=0;}
        if(now<sampled_)return;
        auto& previous=chains_[(next_+chains_.size()-1)%chains_.size()];
        if(active_&&now-sampled_>r97_melee::PhaseWindow::Life){
            previous.end=sampled_+PollSlack;active_=false;
        }
        sampled_=now;
        if(!solo&&!counter){if(active_)previous.end=now;active_=false;return;}
        if(!active_){
            if(counter&&!read.defender)return;
            const auto source=stages.TargetAt(owner,now,counter?read.defender:0);
            chains_[next_++%chains_.size()]={now,solo?now:0,0,source,counter?read.defender:0};
            active_=true;
        }else if(solo){previous.running=now;}
        else if(read.defender){
            if(previous.source&&previous.source.source.guest!=read.defender){previous.end=now;active_=false;}
            else previous.target=read.defender;
        }
    }
    // Only a native solo dodge that still lacks an attacker needs a local scan.
    // Native queries run outside the lock and can bind only that same player and press.
    template<class Probe> void ObserveWithNative(const Owner& owner,const melee_query::Reading& read,Id now,const Stages& stages,Probe probe){
        Observe(owner,read,now,stages);
        if(!guest_dodge::SoloDodge(read,owner.id))return;
        Id press{};
        {
            std::lock_guard guard(lock_);auto& c=chains_[(next_+chains_.size()-1)%chains_.size()];
            if(!active_||owner!=owner_||sampled_!=now||c.source||(c.probed&&now-c.probed<60))return;
            c.probed=now;press=c.first;
        }
        const auto source=probe();
        if(!source)return;
        std::lock_guard guard(lock_);auto& c=chains_[(next_+chains_.size()-1)%chains_.size()];
        if(active_&&owner==owner_&&c.first==press&&!c.source){c.source=source;c.nativeAt=now;}
    }
    Evasion At(const Owner& owner,const Threat& source,Id contact,const Stages& stages){
        if(!owner||!source||!contact)return {};
        std::lock_guard guard(lock_);
        if(owner_!=owner)return {};
        Evasion result{};
        for(const auto& c:chains_){
            if(!c.first||(c.target&&c.target!=source.source.guest))continue;
            const auto bound=c.source?c.source:stages.TargetAt(owner,c.first,c.target);
            if(bound!=source)continue;
            const auto delta=static_cast<std::int64_t>(contact)-static_cast<std::int64_t>(c.first);
            if(delta < -static_cast<std::int64_t>(nr_enemy::HitLifeMs)||delta>static_cast<std::int64_t>(nr_enemy::HitLifeMs))continue;
            const bool covered=(!c.nativeAt||contact+PressAllowance>=c.nativeAt)&&
                delta>=-static_cast<std::int64_t>(PressAllowance)&&(!c.end||contact<=c.end)&&
                (delta<=static_cast<std::int64_t>(InitialDodge)||(c.running&&contact<=c.running+PollSlack));
            if(covered)return {true,true,delta};
            if(!result.timed||std::abs(delta)<std::abs(result.relative))result={false,true,delta};
        }
        return result;
    }
};
inline Dodges localDodges;

// The stream's offset includes P2's presentation buffer. Both the sampled
// dodge and the on-screen NPC contact are compared on P2's own tick clock.
inline Id ContactAt(const nr_enemy::Hit& hit,Id scope,Id now,Id nowUs){
    const auto ageTime=hit.received>hit.age?hit.received-hit.age:Id{};
    if(!ageTime||!scope||!now||!nowUs||!hit.attack.hostId)return ageTime;
    const r97_roots::Key key{scope,hit.spawner,hit.occurrence};
    r97_roots::Clock clock{};std::int64_t capture{};
    if(!r97_roots::Timing(key,clock)||!r97_roots::Unwrap(key,hit.attack.capturedUs,capture)||
       capture<clock.first-250000||capture>clock.last+250000)return ageTime;
    const auto display=static_cast<std::int64_t>(now)+(capture-clock.offset-static_cast<std::int64_t>(nowUs))/1000;
    if(display<=0||std::abs(display-static_cast<std::int64_t>(ageTime))>200)return ageTime;
    return static_cast<Id>(display);
}
inline bool Ready(nr_enemy::Hit& hit,Id scope,Id now,Id nowUs){
    if(!hit.contactAt)hit.contactAt=ContactAt(hit,scope,now,nowUs);
    return hit.attack.cause!=Cause::Ordinary||now>=hit.contactAt+PressAllowance||
        (now>=hit.received&&now-hit.received+hit.age>=nr_enemy::HitLifeMs);
}
enum class Decision : unsigned { Apply=1, Dodge, NativeGrab, Other };
struct Verdict {Decision decision{};Cause cause{};Evasion dodge{};};
inline Verdict Decide(const nr_enemy::Hit& hit,unsigned slot,const Owner& owner,Source source,
        std::uintptr_t enemy,std::uint32_t generation,bool localGrab,const Stages& stages,Dodges& dodges){
    if(hit.ranged||!hit.contactAt)return {Decision::Other,Cause::Other,{}};
    const auto& attack=hit.attack;
    if((attack.hostId||attack.guestId)&&Source{attack.hostId,attack.guestId}!=source)return {Decision::Other,Cause::Other,{}};
    if(hit.grab||attack.cause==Cause::Grab)return {Decision::NativeGrab,Cause::Grab,{}};
    if(attack.cause==Cause::Other){
        const auto stage=stages.At(slot,owner,source,enemy,generation,hit.contactAt);
        if(localGrab||(stage.cause==Cause::Grab&&r28_grab::VictimOwned(r28_grab::Classify(stage.phase.name))))
            return {Decision::NativeGrab,Cause::Grab,{}};
        return {Decision::Other,Cause::Other,{}};
    }
    const auto dodge=dodges.At(owner,{source,enemy,generation,hit.spawner,hit.occurrence},hit.contactAt,stages);
    return {dodge.dodged?Decision::Dodge:Decision::Apply,Cause::Ordinary,dodge};
}
}
