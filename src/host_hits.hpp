#pragma once
#include "terminal_guest_shot.hpp"
#include "terminal_finisher.hpp"
#include <array>
#include <optional>

namespace standalone::hits {
enum class Health {Wait,Refused,Alive,Killed,MirroredGuestKill,GuestReportedZero,TerminalUnconfirmed};
struct Observation {
    Health state{Health::Wait};Stamp victim{};unsigned slot{};float health{};std::uint64_t otherDebits{},ownDebits{};
    std::optional<std::uint64_t> mirroredGuestShot{};
    const char* reason{};
};
// A paired move may postpone stock damage past the bullet's issue window. Keep
// its signed lethal measurement for the same numbered death page. The roster
// independently decides when this victim can receive the one native death.
template<class Book,class Row>
bool RecordPairedLethalShot(Book& book,const Event& e,const Row& row,const Stamp& body,
                           float hp,Time received,Time now){
    if(!TerminalImpact(e)||!Valid(e)||!body||!std::isfinite(hp)||hp<=0.f||DebitAmount(e)<hp||
       !row.key||row.key.run!=e.scope.run||row.key.encounter!=e.scope.encounter||
       row.key.spawner!=e.target.spawner||row.key.occurrence!=e.target.occurrence||
       row.key.id!=e.target.hostId||row.peerId!=e.target.guestId||row.key.book!=body.book||
       row.observedHostGeneration!=body.generation||(row.reportedShot&&row.reportedShot!=e.serial))return false;
    return book.NotePlayerLethal(row,e.scope.hostBoot,e.scope.guestBoot,e.target.guestId,
        {e.serial,received,body.generation,true,false,false,true},now);
}
// After entry the dispatcher cannot be repeated. A measured lethal shot whose
// component was replaced can still supply the wound for its numbered death page.
template<class Book,class Row>
bool LinkReturnedLethal(Book& book,const Event& e,const Progress& p,const Row& row,const Stamp& fresh,
                        float hp,std::uint64_t otherDebits,std::uint64_t ownDebits,Time now){
    if(!p.issued||!p.bullet.terminalDispatched||!p.bullet.terminalReturned||p.bullet.withheld||
       !p.bullet.readHealth||p.bullet.after!=p.before||
       otherDebits!=p.otherBefore||ownDebits!=p.oursBefore||!p.victim||!fresh||
       p.victim.book!=fresh.book||p.victim.generation!=fresh.generation||p.victim.entry!=fresh.entry||
       (p.victim==fresh&&row.reportedShot!=e.serial)||!std::isfinite(hp)||hp<=0||hp!=p.before)return false;
    return RecordPairedLethalShot(book,e,row,fresh,hp,p.service.received,now);
}
class HostResolver {
    struct Remainder {Target target{};Stamp victim{};float fraction{};};
    std::array<Remainder,128> tally_{};
    Scope scope_{};
    static Result Refuse(Progress& p,const char* reason){
        if(!p.firstRefusal)p.firstRefusal=reason;
        return Result::Refused;
    }
    template<class Game> static Result Observe(const Event& e,Progress& p,const Observation& current,Game& game,bool immediate){
        if(current.state==Health::Wait)return Result::Retry;
        if(current.state==Health::Refused)return Refuse(p,current.reason?current.reason:"native health observation refused");
        if(!p.victim)return Refuse(p,"original victim stamp unavailable");
        if(current.victim!=p.victim)return Refuse(p,"victim stamp changed after issue");
        if(p.bullet.terminalDispatched){
            if(!p.bullet.terminalReturned||current.otherDebits!=p.otherBefore)
                return Refuse(p,"terminal dispatcher fault or competing debit");
            if(current.mirroredGuestShot&&*current.mirroredGuestShot!=e.serial)
                return Refuse(p,"different shot owns terminal death");
            if(current.state==Health::Killed){
                if(!game.Confirm(e,current))return Result::Retry;
                p.bullet.killed=true;
                return Result::Applied;
            }
            if(current.state==Health::Alive&&current.health==0){
                p.bullet.readHealth=true;p.bullet.after=0;
                return Result::Retry;
            }
            return Result::Retry;
        }
        if(e.cause==Cause::Bullet&&p.bullet.entered){
            p.bullet.before=p.before;
            if(current.state==Health::Alive&&current.health>=0.f&&std::isfinite(current.health)){
                p.bullet.after=current.health;p.bullet.readHealth=true;
            }
            if(current.state==Health::Killed)p.bullet.killed=true;
        }
        const bool competing=current.otherDebits!=p.otherBefore;
        const bool attributable=!competing&&(immediate||current.ownDebits!=p.oursBefore);
        if(e.cause==Cause::WeaponMelee){
            auto& a=p.melee;
            a.before=p.before;
            if(current.state==Health::Alive&&std::isfinite(current.health)&&current.health>=0.f){
                a.readHealth=true;a.after=current.health;
            }
            if(current.state==Health::Killed){
                a.killed=true;
                if(!game.Confirm(e,current))return Result::Retry;
            }
            if(competing||!a.debitReturned||!a.responseReturned||!a.guestSource)return Result::Refused;
            if(a.killed||(a.readHealth&&a.after<p.before))return attributable?Result::Applied:Refuse(p,"native debit could not be attributed to this hit");
            return Result::Retry;
        }
        if(e.cause==Cause::Bullet&&current.mirroredGuestShot&&!p.bullet.sawMirroredDeath){
            p.bullet.sawMirroredDeath=true;
            p.bullet.mirroredDeathShot=*current.mirroredGuestShot;
        }
        if(p.bullet.sawMirroredDeath){
            if(current.state!=Health::Killed||!game.Confirm(e,current))return Result::Retry;
            if(p.bullet.reactionOnly){
                if(current.mirroredGuestShot!=e.serial||p.bullet.mirroredDeathShot!=e.serial||
                   !p.bullet.RecordedResponse(e.bullet,e.amount))return Result::Refused;
                p.bullet.healthAlreadySettled=true;p.bullet.killed=true;
                return Result::Applied;
            }
            // Losing the roster binding during readback cannot transfer a kill.
            return current.mirroredGuestShot==e.serial&&p.bullet.mirroredDeathShot==e.serial&&
                p.bullet.ObservedGuestShot(e.bullet,e.amount)
                ?Result::Applied:Result::Refused;
        }
        if(e.cause==Cause::Bullet&&e.bullet.world&&!p.bullet.AcceptedNative(e.bullet,e.amount)){
            if(current.state==Health::Killed&&!game.Confirm(e,current))return Result::Retry;
            return Result::Refused;
        }
        if(HasMeasuredImpact(e)&&current.state==Health::Alive){
            if(competing)return Refuse(p,"another actor changed the same health component");
            const auto expected=(std::max)(0.f,p.before-DebitAmount(e));
            return attributable&&std::fabs(current.health-expected)<.001f?Result::Applied:Result::Retry;
        }
        if(HealthWrite(e.cause)&&(current.state==Health::Alive||current.state==Health::GuestReportedZero)){
            if(Measured(e.cause)&&std::isfinite(current.health)&&current.health>=0.f)
                p.wound={p.before,current.health,true};
            const float expected=(std::max)(0.f,p.before-e.amount);
            if(competing)return Refuse(p,"another actor changed the same health component");
            if(attributable&&std::isfinite(current.health)&&std::fabs(current.health-expected)<.001f)return Result::Applied;
            return Result::Retry;
        }
        if(current.state==Health::Killed){
            if(!game.Confirm(e,current))return Result::Retry;
            return attributable?Result::Applied:Refuse(p,"native debit could not be attributed to this hit");
        }
        if(competing)return Refuse(p,"another actor changed the same health component");
        if(e.cause==Cause::Bullet&&current.state==Health::Alive&&std::isfinite(current.health)&&current.health>=0&&current.health<p.before)
            return attributable?Result::Applied:Refuse(p,"native debit could not be attributed to this hit");
        if(IsContact(e.cause)&&current.state==Health::Alive&&std::isfinite(current.health)&&current.health>0&&current.health<p.before)
            return attributable?Result::Applied:Refuse(p,"native debit could not be attributed to this hit");
        return Result::Retry;
    }
    template<class Game> static Result Readback(const Event& e,Progress& p,const Observation& current,Game& game,bool immediate){
        const auto result=Observe(e,p,current,game,immediate);
        if(result!=Result::Retry)return result;
        // Annotate only this read, never the application's retained HP or dispatch history.
        p.receiptStage=ReceiptStage::Readback;
        if(!p.receiptGate)p.receiptGate=current.reason;
        if(current.state==Health::Killed||(p.bullet.terminalDispatched&&current.state==Health::Alive&&current.health==0)){
            p.receiptStage=ReceiptStage::Confirmation;
            if(!p.receiptGate)p.receiptGate="awaiting death confirmation";
        }else if(!p.receiptGate&&HasMeasuredImpact(e)&&current.state==Health::Alive&&!p.bullet.terminalDispatched){
            const float expected=(std::max)(0.f,p.before-DebitAmount(e));
            p.receiptGate=std::fabs(current.health-expected)<.001f?"awaiting attribution":"awaiting measured health";
        }
        return result;
    }
    template<class Game> Result StepOnce(const Event& e,Progress& p,Game& game,bool readbackOnly){
        // An ordinary fallback can start a second attempt in the same service pass.
        // Keep resolver history intact, but discard the previous attempt's annotation.
        p.receiptGate=nullptr;
        p.receiptStage=p.issued?ReceiptStage::Readback:ReceiptStage::BeforeIssue;
        if(!Valid(e))return Refuse(p,"invalid measured hit event");
        if(scope_!=e.scope){scope_=e.scope;tally_={};}
        if constexpr(requires{game.AdmitFinisher(e,p);}){
            if(!p.issued&&!p.ordinaryFinisher&&!readbackOnly&&(e.finisher||terminal_finisher::PossiblePairHit(e)))
                if(auto result=game.AdmitFinisher(e,p))return *result;
        }
        const auto current=game.Inspect(e,p);
        if(!p.receiptGate)p.receiptGate=current.reason;
        // The guest's terminal roster update may already have reached the same target.
        // Acknowledge the measured result without replaying a reaction on a dead body.
        if(!p.issued&&TerminalImpact(e)){
            if(current.reason)p.bullet.waitReason=current.reason;
            const bool linkedDeath=current.state==Health::Alive||current.state==Health::MirroredGuestKill||current.state==Health::GuestReportedZero;
            if(linkedDeath&&current.mirroredGuestShot&&*current.mirroredGuestShot!=e.serial){
                p.bullet.sawMirroredDeath=true;p.bullet.mirroredDeathShot=*current.mirroredGuestShot;
                p.bullet.killed=current.state==Health::MirroredGuestKill;
                p.bullet.waitReason="host death order did not name this shot";
                p.receiptGate=p.bullet.waitReason;
                return Result::Refused;
            }
            if(current.state==Health::MirroredGuestKill||current.state==Health::GuestReportedZero){
                if(current.state==Health::GuestReportedZero&&(!current.victim||current.health!=0.f||(p.victim&&p.victim!=current.victim)))
                    return Result::Refused;
                if(current.mirroredGuestShot){
                    p.bullet.healthAlreadySettled=true;p.bullet.killed=current.state==Health::MirroredGuestKill;
                    p.bullet.sawMirroredDeath=true;p.bullet.mirroredDeathShot=e.serial;
                    return Result::Applied;
                }
                p.bullet.confirmationOnly=true;
                if(!p.bullet.waitReason)p.bullet.waitReason="awaiting the numbered guest death";
            }
            if(current.state==Health::TerminalUnconfirmed)p.bullet.confirmationOnly=true;
            if(current.state==Health::Refused)return Result::Refused;
            if(p.bullet.confirmationOnly){
                p.receiptStage=ReceiptStage::Confirmation;
                if(!p.receiptGate)p.receiptGate="awaiting the numbered guest death";
                return Result::Retry;
            }
            if(p.bullet.damageWindowClosed&&(current.state!=Health::Alive||current.mirroredGuestShot!=e.serial)){
                p.receiptStage=ReceiptStage::Confirmation;
                if(!p.receiptGate)p.receiptGate="native damage window elapsed";
                return Result::Retry;
            }
        }
        const bool guestTerminal=e.cause==Cause::Finisher||e.cause==Cause::HealthOnly||(Measured(e.cause)&&e.health.after==0.f);
        if(e.cause==Cause::SwitchbladeFinishHealth){
            if(current.state==Health::MirroredGuestKill){
                if(!current.mirroredGuestShot)return Result::Retry;
                return *current.mirroredGuestShot==0?Result::Applied:Result::Refused;
            }
            // Zero HP alone can belong to a different wound while its death order is in flight.
            if(!p.issued&&current.state==Health::GuestReportedZero)return Result::Retry;
        }
        if(p.issued&&p.bullet.terminalDispatched&&current.state==Health::MirroredGuestKill)
            return p.bullet.terminalReturned&&current.mirroredGuestShot==e.serial?Result::Applied:
                Refuse(p,"terminal shot readback did not confirm this dispatch");
        if(current.state==Health::MirroredGuestKill)return guestTerminal?Result::Applied:Refuse(p,"mirrored guest death preceded a nonterminal hit");
        if(!p.issued&&current.state==Health::GuestReportedZero){
            if(!HealthWrite(e.cause))return Refuse(p,"zero-health receipt requires a health write");
            if(!guestTerminal)return Refuse(p,"guest did not report terminal health");
            if(!current.victim)return Refuse(p,"zero-health victim binding unavailable");
            if(current.health!=0.f)return Refuse(p,"guest-reported zero disagrees with native health");
            if(p.victim&&p.victim!=current.victim)return Refuse(p,"zero-health victim binding changed");
            return Result::Applied;
        }
        if(!p.issued&&p.knifeReadbackOnly&&e.cause==Cause::SwitchbladeFinishHealth)
            return current.state==Health::Refused||current.state==Health::Killed?Result::Refused:Result::Retry;
        if(p.issued)return Readback(e,p,current,game,false);
        if(current.state==Health::Wait)return Result::Retry;
        if(current.state!=Health::Alive)return Refuse(p,current.reason?current.reason:current.state==Health::Killed?
            "host target already killed before issue":"host target is unavailable for issue");
        if(!current.victim)return Refuse(p,"native victim stamp unavailable before issue");
        if(current.slot>=tally_.size())return Refuse(p,"roster slot outside debit ledger");
        if(!std::isfinite(current.health))return Refuse(p,"native health unreadable before issue");
        if(current.health<=0)return Refuse(p,"native health already zero before issue");
        if(p.victim&&p.victim!=current.victim)return Refuse(p,"native victim stamp changed before issue");
        p.victim=current.victim;
        auto& fraction=Fraction(e,current);
        const auto total=IsContact(e.cause)?e.amount+fraction:DebitAmount(e);
        const auto amount=static_cast<unsigned>(total);
        if(IsContact(e.cause)&&!amount){fraction=total;return Result::Applied;}
        p.receiptStage=ReceiptStage::Issue;
        p.receiptGate=nullptr;
        const auto issue=[&]{
            ShotPrecondition why{};
            if constexpr(requires{game.Issue(e,current,amount,ShotRoute::Ordinary,why);}){
                const auto route=p.terminalRetry.ordinary?ShotRoute::Ordinary:TerminalShotRoute(e,current.health);
                const bool entered=game.Issue(e,current,amount,route,why);
                if(!entered&&route==ShotRoute::Lethal&&why!=ShotPrecondition::None){
                    p.terminalRetry.reason=why;
                    p.bullet.waitReason=ShotPreconditionNames[static_cast<unsigned>(why)];
                    p.receiptGate=p.bullet.waitReason;
                }
                return entered;
            }else return game.Issue(e,current,amount);
        };
        if(!issue()){
            if constexpr(requires{game.bulletWaitReason;}){
                if(!p.receiptGate)p.receiptGate=game.bulletWaitReason;
                if(TerminalImpact(e)&&game.bulletWaitReason&&p.terminalRetry.reason==ShotPrecondition::None)p.bullet.waitReason=game.bulletWaitReason;
            }
            return Result::Retry;
        }
        if constexpr(requires{game.meleeApplication;})if(e.cause==Cause::WeaponMelee){
            p.melee=game.meleeApplication;p.melee.before=current.health;
        }
        if constexpr(requires{game.bulletApplication;})if(e.cause==Cause::Bullet||game.bulletApplication.terminalDispatched){
            const bool closed=p.bullet.damageWindowClosed;
            const auto reason=p.bullet.waitReason;
            p.bullet=game.bulletApplication;
            p.bullet.damageWindowClosed=closed;p.bullet.waitReason=reason;
            if(p.bullet.withheld)return Result::Refused;
        }
        // Issue returns true as soon as the native call was attempted, even
        // when it faulted after entry. Only reads may follow for this serial.
        p.before=current.health;p.issued=true;p.otherBefore=current.otherDebits;p.oursBefore=current.ownDebits;
        if(IsContact(e.cause))fraction=total-amount;
        return Readback(e,p,game.Inspect(e,p),game,true);
    }
public:
    // Use the same per-life remainder when a fight starts or ends between contacts.
    float& Fraction(const Event& e,const Observation& current){
        if(scope_!=e.scope){scope_=e.scope;tally_={};}
        auto& tally=tally_[current.slot];
        if(tally.target!=e.target||tally.victim!=current.victim)tally={e.target,current.victim,0};
        return tally.fraction;
    }
    template<class Game> Result Step(const Event& e,Progress& p,Game& game,bool protectLateKnife=true){
        const bool readbackOnly=protectLateKnife&&p.knifeReadbackOnly;
        const auto result=StepOnce(e,p,game,readbackOnly);
        // Even a temporarily unavailable observation spends a pass after the first refusal.
        // Re-enter the normal observation gates before permitting the ordinary debit.
        if(result==Result::Retry&&SelectOrdinaryFallback(p))return StepOnce(e,p,game,readbackOnly);
        return result;
    }
};
}
