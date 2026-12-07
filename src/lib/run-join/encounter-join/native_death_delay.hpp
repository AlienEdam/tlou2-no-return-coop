#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace encounter_join {
struct NativeMeleeAction {
    std::uintptr_t instance{};
    std::uint64_t move{};
    std::uint32_t generation{};
    bool operator==(const NativeMeleeAction&) const = default;
    bool Valid() const {return instance ? move && generation : !move && !generation;}
    bool SameAllocation(const NativeMeleeAction& other) const {
        return instance && instance == other.instance && generation == other.generation;
    }
};
struct NativeDeathObservation {
    NativeMeleeAction victim{};
    unsigned sharedSeats{};
    bool rescueStruggle{};
    bool terminalVictim{},victimFinished{};
    std::uintptr_t healthBinding{};
    unsigned terminalSeat{};
};
// A script can still name both characters after one of their controllers has
// advanced, or name neither while both controllers are playing the same action.
template<class Read, class Bound>
std::optional<NativeDeathObservation> ReadNativeDeathObservation(Read read, Bound bound, std::uint64_t rescueStruggleMove=0) {
    if(!bound())return {};
    std::array<NativeMeleeAction,3> first{};
    if(!read(0,first[0]) || !first[0].Valid())return {};
    const unsigned count=first[0].instance ? 3 : 1;
    unsigned mask{};
    for(unsigned i=1;i<count;++i){
        if(!read(i,first[i]) || (first[i].instance!=0)!=(first[i].generation!=0))return {};
        if(first[0].instance==first[i].instance){
            if(!first[0].SameAllocation(first[i]))return {};
            mask |= 1u<<(i-1);
        }
    }
    for(unsigned i=0;i<count;++i){
        NativeMeleeAction checked{};
        if(!read(i,checked) || checked!=first[i])return {};
    }
    if(!bound())return {};
    return NativeDeathObservation{first[0],mask,rescueStruggleMove && first[0].move==rescueStruggleMove};
}

// r218 (GOAL 60): a player seat that shares the infected's action as its defender is held
// by it. The rescuer's confirmed kill releases that player now. A player's own finisher on
// the infected (the player as attacker) still waits, as before.
template<class Holds> bool MarkHeldVictim(NativeDeathObservation& observed,Holds holds){
    if(observed.rescueStruggle||!observed.sharedSeats)return false;
    for(unsigned seat=0;seat<2;++seat)
        if((observed.sharedSeats&(1u<<seat))&&holds(seat)){observed.rescueStruggle=true;return true;}
    return false;
}
class NativeDeathDelays {
public:
    using Tick=std::uint64_t;
    struct Subject {
        std::uint64_t id{},peer{};
        std::uint32_t generation{};
        unsigned slot{};
        bool operator==(const Subject&) const = default;
    };
    struct Decision {
        bool wait{},limit{};
        unsigned startedOn{};
        std::uint64_t endedMove{};
        bool victimReleased{};
        const char* roleExit{};
    };
private:
    struct Pending {Subject subject;NativeMeleeAction action;Tick began;bool terminal{},released{};};
    struct Recent {Subject subject;Tick first;};
    std::array<Pending,8> pending_{};
    std::array<Recent,8> recent_{};
public:
    using Subjects=std::array<Subject,8>;
    unsigned PendingSubjects(Subjects& out)const{
        unsigned count{};
        for(const auto& p:pending_)if(p.subject.id)out[count++]=p.subject;
        return count;
    }
    bool Holding(std::uint64_t id) const {
        for(const auto& p:pending_)if(p.subject.id==id)return id!=0&&!p.released;
        return false;
    }
    void Forget(std::uint64_t id){
        for(auto& p:pending_)if(p.subject.id==id)p={};
        for(auto& r:recent_)if(r.subject.id==id)r={};
    }
    Decision Observe(Subject who, NativeDeathObservation observed, Tick now) {
        const auto& action=observed.victim;
        Decision result{};
        if(!who.id||!who.peer||!who.generation||!now||!action.Valid()||observed.sharedSeats>3||
           (!action.instance&&(observed.sharedSeats||observed.terminalSeat||observed.terminalVictim))){result.wait=true;return result;}
        if(observed.terminalSeat>2||(!observed.terminalVictim&&observed.terminalSeat)){result.wait=true;return result;}
        const unsigned seats=observed.sharedSeats?observed.sharedSeats:observed.terminalSeat;
        Pending* vacant{};
        for(auto& p:pending_){
            if(p.subject==who){
                if(now<p.began){result.wait=true;return result;}
                if(p.released){result.victimReleased=true;return result;}
                const bool same=action.SameAllocation(p.action);
                p.terminal|=same&&observed.terminalVictim;
                if(p.terminal&&(!same||action.move!=p.action.move||observed.victimFinished)){
                    if(observed.terminalVictim&&action.move==p.action.move&&!observed.victimFinished&&now-p.began<4000){
                        p.action=action;result.wait=true;return result;
                    }
                    p.released=true;result.victimReleased=true;result.endedMove=p.action.move;
                    result.roleExit=same&&action.move==p.action.move&&observed.victimFinished?"evaluated victim end":"victim controller changed";
                    return result;
                }
                if(same && !observed.rescueStruggle && now-p.began<4000){result.wait=true;return result;}
                result.endedMove=p.action.move;
                result.limit=same && !observed.rescueStruggle;
                if(p.terminal&&result.limit){p.released=true;result.victimReleased=true;result.roleExit="hold limit";return result;}
                p={};
            }
            if(!vacant&&!p.subject.id)vacant=&p;
        }
        // A confirmed kill by the rescuer ends the infected's repeating grip.
        // The caller rechecks and cancels this exact action before applying death.
        if(observed.rescueStruggle || !seats || result.limit)return result;
        Recent* first{};
        Recent* reusable{};
        for(auto& r:recent_){
            if(r.subject==who){first=&r;break;}
            if(!reusable&&(!r.subject.id||(now>=r.first&&now-r.first>=10000)))reusable=&r;
        }
        if(!first){first=reusable?reusable:&recent_.front();*first={who,now};}
        if(now<first->first){result.wait=true;return result;}
        if(now-first->first>=10000)first->first=now;
        if(!vacant || now-first->first>=2500){result.limit=true;return result;}
        *vacant={who,action,now,observed.terminalVictim,false};
        if(observed.terminalVictim&&observed.victimFinished){
            vacant->released=true;result.endedMove=action.move;result.victimReleased=true;
            result.roleExit="evaluated victim end";return result;
        }
        result.startedOn=seats;
        result.wait=true;
        return result;
    }
};
}
