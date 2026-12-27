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
    bool signedReservation{},signedPlayback{};
    std::uintptr_t verifiedBody{},verifiedEntry{};
};
// A relocated allocation can keep its registry entry and generation. A component
// swapped in place or a new actor in a recycled entry is a different premise.
inline bool MovedDeathBinding(std::uintptr_t oldBody,std::uintptr_t oldEntry,std::uintptr_t oldHealth,
                              std::uintptr_t body,std::uintptr_t entry,std::uintptr_t health){
    return oldBody&&body&&oldBody!=body&&oldEntry&&oldEntry==entry&&oldHealth&&health&&oldHealth!=health;
}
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
// r828: a player's own shove or parry does not keep an enemy up once the partner's shot
// has killed it. A finisher, and any move on the partner's seat, still plays to its end.
inline bool PartnerShotEnds(const NativeDeathObservation& o,bool shot,bool finisher){
    return shot&&!finisher&&o.victim.instance&&o.sharedSeats==1u&&!o.terminalVictim&&!o.terminalSeat;
}
class NativeDeathDelays {
public:
    using Tick=std::uint64_t;
    static constexpr unsigned Slots=128;
    static constexpr Tick MaxHoldMs=4000;
    static bool Expired(Tick notice,Tick now){return notice && now>=notice && now-notice>=MaxHoldMs;}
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
        bool continued{},blockedRearm{},expired{},signedWait{};
    };
private:
    struct Pending {Subject subject;NativeMeleeAction action;Tick began;bool terminal{},released{};};
    struct Window {
        Subject subject{};
        Tick notice{};
        bool nativeClosed{},signedSeen{},signedClosed{};
    };
    std::array<Pending,8> pending_{};
    std::array<Window,Slots> windows_{};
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
        for(auto& w:windows_)if(w.subject.id==id)w={};
    }
    Decision Observe(Subject who, NativeDeathObservation observed, Tick now, Tick notice=0) {
        const auto& action=observed.victim;
        Decision result{};
        if(!who.id||!who.peer||!who.generation||!now||!action.Valid()||observed.sharedSeats>3||
           (!action.instance&&(observed.sharedSeats||observed.terminalSeat||observed.terminalVictim))){result.wait=true;return result;}
        if(observed.terminalSeat>2||(!observed.terminalVictim&&observed.terminalSeat)){result.wait=true;return result;}
        const unsigned seats=observed.sharedSeats?observed.sharedSeats:observed.terminalSeat;
        if(who.slot>=windows_.size()){result.wait=true;return result;}
        auto& w=windows_[who.slot];
        if(w.subject!=who){
            // The book validates generations. A stale observation cannot replace an active slot.
            for(const auto& p:pending_)if(p.subject.id&&p.subject.slot==who.slot)
                return result;
            w={who,notice?notice:now};
        }
        if(now<w.notice){result.wait=true;return result;}
        result.expired=Expired(w.notice,now);
        const bool signedActive=observed.signedReservation||(observed.signedPlayback&&!observed.rescueStruggle);
        if(w.signedSeen&&!signedActive)w.signedClosed=true;
        if(signedActive)w.signedSeen=true;
        result.signedWait=signedActive&&!w.signedClosed&&!result.expired;
        result.blockedRearm=signedActive&&(w.signedClosed||result.expired);
        Pending* vacant{};
        for(auto& p:pending_){
            if(p.subject==who){
                if(now<p.began){result.wait=true;return result;}
                if(p.released){result.victimReleased=true;return result;}
                const bool same=action.SameAllocation(p.action);
                const bool sameTerminal=observed.terminalVictim&&action.move==p.action.move;
                p.terminal|=same&&observed.terminalVictim;
                // Contiguous controller changes can belong to the same paired move.
                // They share the original notice and produce only one hold entry and exit.
                const bool successor=!same&&seats&&now-w.notice<2500;
                const bool playing=p.terminal?(sameTerminal&&!observed.victimFinished):(same||successor);
                if(playing&&!observed.rescueStruggle&&!result.expired){
                    result.continued=!same;
                    p.action=action;
                    p.terminal|=observed.terminalVictim;
                    result.wait=true;return result;
                }
                result.endedMove=p.action.move;
                result.limit=result.expired;
                w.nativeClosed=true;
                if(p.terminal){
                    result.roleExit=result.limit?"hold limit":sameTerminal&&observed.victimFinished?
                        "evaluated victim end":"victim controller changed";
                    p.released=true;result.victimReleased=true;return result;
                }
                p={};
            }
            if(!vacant&&!p.subject.id)vacant=&p;
        }
        if(observed.rescueStruggle||!seats)return result;
        if(w.nativeClosed||result.expired){
            result.blockedRearm=true;result.limit=result.expired;
            // Retail distinguishes the terminal victim from the surviving attacker.
            result.victimReleased=observed.terminalVictim;
            return result;
        }
        if(!vacant){result.limit=true;return result;}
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
