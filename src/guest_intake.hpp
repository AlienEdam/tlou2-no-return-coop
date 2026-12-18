#pragma once
#include "guest_hit_owners.hpp"
#include "guest_effective.hpp"
#include "lib/run-join/encounter-start/start_core.hpp"
#include "lib/run-join/encounter-join/weapon_art_catalog.hpp"

namespace standalone::guest_combat {
inline constexpr std::uintptr_t HitEvent=0x2b39e80,HitEvent2=0x2c518d8,FinisherReturn=0x1d4fbdb;
inline constexpr std::uint32_t FinisherMode=0x10000;
// The engine resolves armor, body region and finishers locally. Only its measured HP
// change can stand in for a weapon descriptor that this build cannot replay.
inline hits::Cause NativeCause(std::uintptr_t base,std::uintptr_t event,bool response=false){
    std::uintptr_t table{};std::uint32_t attack{};std::uint64_t weapon{};float amount{};
    if(!native::Read(event,table)||!native::Read(event+0x18,attack)||!native::Read(event+0x40,amount)||
       !std::isfinite(amount)||amount<=0.f)return {};
    if(attack==0&&(response||table==base+HitEvent)&&native::Read(event+0x20,weapon)&&encounter_join::FindWeaponArt(weapon))
        return hits::Cause::MeasuredBullet;
    if(attack==1&&(response||table==base+HitEvent2))return hits::Cause::MeasuredMelee;
    return {};
}
inline bool ReadWeaponMeleeHeader(std::uintptr_t event,float& amount,std::uint64_t& weapon){
    std::uint32_t type{};
    return event&&native::Read(event+0x18,type)&&type==1&&native::Read(event+0x40,amount)&&
        std::isfinite(amount)&&amount>0.f&&amount<=hits::MaxAmount&&native::Read(event+0x20,weapon)&&
        encounter_join::FindWeaponArt(weapon);
}
inline bool ReadWeaponMelee(std::uintptr_t event,float& amount,hits::MeleeImpact& impact){
    return ReadWeaponMeleeHeader(event,amount,impact.weapon)&&native::Read(event+0x110,impact.worldPoint)&&
        native::Read(event+0x120,impact.direction)&&static_cast<bool>(impact);
}
using encounter_start::Sid;
inline constexpr auto Molotov=Sid("molotov"),Throwable=Sid("ProjectileThrowable");
inline bool ImpactItem(std::uint64_t weapon){return weapon==Sid("brick")||weapon==Sid("bottle");}
inline std::atomic<std::uint64_t> trackedImpactItems{},impactItemReactions{};
inline std::uint64_t HarmlessImpact(std::uintptr_t base,std::uintptr_t event){
    std::uintptr_t type{};std::uint32_t attack{};std::uint64_t weapon{};float amount{};
    return native::Read(event,type)&&type==base+HitEvent&&native::Read(event+0x18,attack)&&attack==0&&
        native::Read(event+0x40,amount)&&amount==0.f&&native::Read(event+0x20,weapon)&&ImpactItem(weapon)?weapon:0;
}
inline std::atomic<std::uint64_t> blocked{},unattributed{},unknownSchema{},invalidAmount{},overCap{},unpairedContacts{},
    queueMisses{},finishDebits{},finishEvents{},finishUnproven{},practiceFinisherContacts{},trackedThrows{},projectileHits{};

inline bool BodyHealth(const Actor& victim,std::uintptr_t body,std::uintptr_t component,std::uintptr_t base,float& health){
    std::uintptr_t storage{};
    return component&&ReadHealth(base,victim,body,component,storage,health)&&health>0.f;
}
inline bool ObserveAction(ProtectedCopies& copies,hits::Scope scope,native::Handle localSeat,const nr_enemy::View& view,
                          std::uint64_t move,std::uint64_t attacker,std::uint64_t defender,std::uint64_t now){
    const auto local=Identify(native::Resolve(localSeat));
    if(!local.id||!local.Matches(native::Resolve(localSeat))){copies.ForgetFight();return false;}
    return copies.RecordFight(scope,view,local,move,attacker,defender,now);
}
inline std::atomic<std::uint64_t> lateFinishHeld{},lateFinishMatched{};
inline bool SameFight(const Copy& copy,const Fight& fight){
    return fight&&copy.key==fight.key&&copy.actor==fight.victim&&copy.hostId==fight.hostId&&copy.component==fight.component;
}
inline bool CaptureEvent(ProtectedCopies& copies,hits::Channel& channel,hits::Scope scope,native::Handle localSeat,
                         std::uintptr_t base,std::uintptr_t event,std::uintptr_t victim,std::uint64_t now,EffectiveContact* probe=nullptr,bool practiceVictim=false,bool measureNative=false){
    if(!event||!victim||!scope)return false;
    const auto actor=Identify(victim);
    const auto copy=copies.FindCopy(scope,actor);
    if(!copy.key)return false;
    ++blocked;
    native::Handle source{};const auto local=Identify(native::Resolve(localSeat));
    if(!local.id||!local.Matches(native::Resolve(localSeat))||local.id==actor.id||!native::Read(event+8,source)){++unattributed;return true;}
    source.reserved=0;
    const bool direct=local.Matches(native::Resolve(source));
    const bool projectile=!direct&&copies.OwnsProjectile(scope,local,source,now);
    if(!direct&&!projectile){
        const auto item=HarmlessImpact(base,event);
        if(probe&&item&&copy.eligible&&copy.hostId&&!practiceVictim&&copies.OwnsProjectile(scope,local,source,now,item)){
            probe->Begin(copies,channel,scope,local,source,copy,base,victim,now,true);
            // This callback presents the game's own impact. It cannot publish a health change or a kill.
            probe->reactionItem=item;probe->reportable=false;
            if(probe->component)++impactItemReactions;
        }else ++unattributed;
        return true;
    }
    if(!copy.hostId){++unpairedContacts;return true;}
    const auto action=direct?copies.CurrentFight(scope,localSeat,now):Fight{};
    const auto move=SameFight(copy,action)?action.move:0;
    bool stockMelee=false;
    const auto stock=[&](){
        if(probe){
            probe->Begin(copies,channel,scope,local,source,copy,base,victim,now,projectile);
            probe->move=move;probe->stockMelee=stockMelee;probe->floor=practiceVictim?1.f:0.f;
        }
        return true;
    };
    std::uintptr_t type{};float amount{};
    if(!native::Read(event,type)||(type!=base+HitEvent&&type!=base+HitEvent2)){++unknownSchema;return stock();}
    if(!native::Read(event+0x40,amount)||!std::isfinite(amount)||amount<=0){++invalidAmount;return stock();}
    if(!actor.Matches(victim)||!local.Matches(native::Resolve(localSeat))){++unattributed;return true;}
    std::uint32_t attackKind{};
    stockMelee=direct&&type==base+HitEvent2&&native::Read(event+0x18,attackKind)&&attackKind==1;
    if(stockMelee&&!practiceVictim&&hits::HealthOnlyMeleeAmount(amount)){
        stock();
        if(probe&&probe->component)probe->healthOnlyAmount=amount;
        return true;
    }
    if(probe&&measureNative&&direct&&!practiceVictim){
        const auto cause=NativeCause(base,event);
        if(hits::Measured(cause)){
            stock();probe->measuredCause=cause;probe->nativeEvent=event;probe->rawAmount=amount;native::Read(event+0x20,probe->weapon);
            probe->contactAmount=amount<=hits::MaxAmount?amount:0.f;
            return true;
        }
    }
    if(amount<=hits::MaxAmount){
        // Let the stock event produce its native reaction and audio. Observe its actual HP write if present.
        if(probe){
            stock();
            if(probe->component)probe->contactAmount=amount;
            return true;
        }
        float currentHealth{};
        if(!BodyHealth(actor,victim,copy.component,base,currentHealth))return true;
        if(practiceVictim){
            amount=(std::min)(amount,(std::max)(0.f,currentHealth-1.f));
            if(amount<=0)return true;
        }
        if(!copies.QueueContact(scope,copy,amount,now,channel,move,local,stockMelee))++queueMisses;
        else if(projectile)++projectileHits;
        return true;
    }
    ++overCap;
    // r97 observes 15,000–20,000 markers during paired finishing actions. A large number
    // alone does not identify a kill. Verify the native move, both actors and remaining HP.
    if(practiceVictim||!direct||type!=base+HitEvent2||amount<15000.f||amount>20000.f){
        stock();
        if(probe&&practiceVictim&&stockMelee&&amount>=15000.f&&amount<=20000.f)probe->finishMarker=true;
        return true;
    }
    const auto fight=copies.CurrentFight(scope,localSeat,now);
    float health{};std::uint32_t attack{};
    if(!SameFight(copy,fight)||!TerminalMove(fight.move)||!native::Read(event+0x18,attack)||attack!=1||
       !BodyHealth(actor,victim,copy.component,base,health)||amount<health){++finishUnproven;return stock();}
    if(auto* currentEffective=effectiveContact.Get();currentEffective&&currentEffective->copy.actor==copy.actor&&
       currentEffective->Owns(scope,localSeat,copy.component,now,0))currentEffective->attempted=true;
    if(!copies.QueueTerminal(scope,copy,fight,now,channel))return true;
    ++finishEvents;
    stock();
    if(probe)probe->terminalReported=true;
    return true;
}
using BulletNote=void(*)(const nr_enemy::Key&,std::uint64_t,std::uint64_t,std::uint64_t,encounter_join::BulletPhase);
inline std::uint8_t RunContact(ProtectedCopies& copies,hits::Channel& channel,hits::Scope scope,native::Handle localSeat,
        std::uintptr_t base,std::uintptr_t event,std::uintptr_t victim,std::uint64_t now,StockDispatch original,bool practiceVictim=false,
        const hits::BulletImpact& bullet={},BulletNote note=nullptr,bool nativeWeaponResponse=false,bool peerAcceptsKnifeFinish=false){
    const auto incoming=GetLastError();
    EffectiveContact probe;
    const bool claimed=CaptureEvent(copies,channel,scope,localSeat,base,event,victim,now,&probe,practiceVictim,nativeWeaponResponse);
    SetLastError(incoming);
    if(claimed&&!probe.component)return 0;
    auto* parent=effectiveContact.Get();
    const bool nested=parent&&probe.component&&parent->component==probe.component&&parent->scope==scope&&
        parent->copy.key==probe.copy.key&&parent->copy.actor==probe.copy.actor&&parent->local==probe.local;
    const bool sameMelee=nested&&((probe.healthOnlyAmount&&parent->healthOnlyAmount==probe.healthOnlyAmount&&
        parent->initialHealth==probe.initialHealth)||(probe.measuredCause==hits::Cause::MeasuredMelee&&parent->nativeEvent==event));
    if(sameMelee)probe.meleeFloor=parent->meleeFloor;
    if(nested){
        probe.shadow=(std::min)(probe.shadow,parent->shadow);probe.floor=(std::max)(probe.floor,parent->floor);
        probe.reportable=probe.reportable&&parent->reportable;
    }
    bool originated=false;
    if(probe.component&&probe.reportable&&!probe.projectile&&!practiceVictim){
        std::uint64_t weapon{};float raw{};
        if(nativeWeaponResponse&&probe.stockMelee&&ReadWeaponMeleeHeader(event,raw,weapon)){
            // The NPC response owns the one outbound report. Preserve the normal local HP and reaction.
            probe.nativeWeaponMelee=probe.attempted=true;
        }else if(nested&&parent->bulletSerial&&!probe.stockMelee&&(!bullet||bullet==parent->bullet)){
            probe.bulletSerial=parent->bulletSerial;probe.bullet=parent->bullet;probe.bulletEvent=parent->bulletEvent;probe.attempted=true;
        }else if(bullet&&probe.contactAmount>0.f){
            probe.bulletSerial=copies.QueueBullet(scope,probe.copy,probe.local,probe.contactAmount,bullet,now,channel);
            if(probe.bulletSerial){
                probe.bullet=bullet;probe.bulletEvent=event;probe.attempted=originated=true;
                if(note)note(probe.copy.key,probe.copy.hostId,probe.bulletSerial,now,encounter_join::BulletPhase::Begin);
            }
        }
    }
    if(probe.component&&probe.reportable&&!probe.projectile&&!practiceVictim&&
       (probe.measuredCause==hits::Cause::MeasuredBullet||probe.bulletSerial)){
        probe.ObserveFirearm();
    }
    if(probe.component)++stockProbes;
    if(probe.component){probe.ObserveMelee(now);SetLastError(incoming);}
    const auto answer=WithEffective(probe.component?&probe:nullptr,original,reinterpret_cast<void*>(event),reinterpret_cast<void*>(victim));
    const auto lastError=GetLastError();
    if(originated){
        std::uintptr_t storage{};float after{};
        const bool readable=ReadHealth(base,probe.copy.actor,victim,probe.component,storage,after);
        const auto change=readable?probe.MeasuredHealth(after):hits::HealthChange{};
        const bool lethal=readable?change.Valid()&&change.after==0.f:probe.bulletZero&&probe.copy.actor.StillSameOrRetired();
        if(readable&&probe.Measuring())RecordNativeHit({scope,probe.copy.Target(),now,probe.weapon,probe.measuredCause,
            probe.rawAmount,change.before,change.after,probe.firearmHealth.combined?std::optional<std::uint32_t>{}:probe.responseZone,
            probe.firearmHealth.combined?BulletObservation{}:probe.response,probe.bulletSerial});
        if(readable)probe.FinishReaction(probe.bulletSerial,change,now);
        if(note)note(probe.copy.key,probe.copy.hostId,probe.bulletSerial,now,lethal?encounter_join::BulletPhase::Lethal:encounter_join::BulletPhase::Survived);
        if(probe.bullet.world)channel.FinishBullet(scope,probe.bulletSerial,BulletOwner(probe.copy,probe.local),
            readable?change.Valid():lethal,
            readable&&probe.reportable?change:hits::HealthChange{},probe.unknownReaction||probe.firearmHealth.combined,
            probe.response.impact,probe.response.raw);
        probe.ReportCombinedRemainder(now);
    }else if(nested&&probe.bulletSerial&&probe.bulletSerial==parent->bulletSerial){
        if(probe.reaction.committed)parent->reaction=probe.reaction;
        parent->bulletZero|=probe.bulletZero;parent->bulletDebit|=probe.bulletDebit;parent->unknownReaction|=probe.unknownReaction;
    }
    if(sameMelee)parent->meleeFloor=probe.meleeFloor;
    if(probe.healthOnlyAmount){
        if(nested&&parent->healthOnlyAmount==probe.healthOnlyAmount)parent->healthOnlyWrite|=probe.healthOnlyWrite;
        else probe.FinishHealthOnly(base,now);
    }
    if(nested&&probe.Measuring()&&parent->Measuring()&&parent->nativeEvent==event){
        if(probe.reaction.committed)parent->reaction=probe.reaction;
        parent->measuredWrite|=probe.measuredWrite;parent->described|=probe.described;
        parent->meleeResponseSeen|=probe.meleeResponseSeen;
        if(probe.responseZone)parent->responseZone=probe.responseZone;
        if(probe.response.kind||probe.response.zone||probe.response.point||probe.response.ray)parent->response=probe.response;
    }else{
        probe.FinishMeasured(base,now,peerAcceptsKnifeFinish);
        if(nested&&parent->Measuring()){
            std::uintptr_t storage{};float after{};
            if(ReadHealth(base,probe.copy.actor,victim,probe.component,storage,after))
                parent->childLoss+=(std::max)(0.f,probe.initialHealth-after);
        }
    }
    if(probe.component&&!probe.writes){
        ++effectiveUnchanged;
        if(!probe.Measuring()&&!probe.attempted&&!probe.move&&!probe.stockMelee&&probe.contactAmount>0&&probe.reportable&&probe.Owns(scope,localSeat,probe.component,now,0))
            probe.Debit(probe.contactAmount,now,false);
    }
    if(nested&&probe.attempted){
        parent->attempted=true;parent->writes+=probe.writes;
        parent->shadow=(std::min)(parent->shadow,probe.shadow);parent->reportable=parent->reportable&&probe.reportable;
    }
    SetLastError(lastError);
    return answer;
}
// A lethal stock debit is reduced by practice mode to leave one HP. Report the measured bounded hit
// once, while keeping the current native dispatch's shadow health and authenticated roster ownership.
inline bool CapturePracticeFinisher(ProtectedCopies& copies,hits::Channel& channel,hits::Scope scope,native::Handle seat,
        std::uintptr_t base,std::uintptr_t component,float requested,float safe,std::uint64_t caller,std::uint32_t mode,
        std::uint64_t now,std::uint64_t applying,bool report){
    if(caller!=FinisherReturn||mode!=FinisherMode||!std::isfinite(requested)||requested<=0)return false;
    const auto c=copies.ForComponent(scope,component);if(!c.key||c.actor.id==applying)return false;
    if(!report||!std::isfinite(safe)||safe<=0||safe>hits::MaxAmount||safe>requested)return true;
    const auto fight=copies.CurrentFight(scope,seat,now,true);
    if(auto* currentEffective=effectiveContact.Get()){
        if(!currentEffective->projectile&&currentEffective->copy.actor==c.actor&&
           currentEffective->Owns(scope,seat,component,now,applying)){
            const auto previous=currentEffective->writes;
            currentEffective->move=SameFight(c,fight)&&fight.offensive?fight.move:0;
            currentEffective->stockMelee=true;currentEffective->finishMarker=true;currentEffective->floor=1.f;
            currentEffective->Debit(safe,now,false);
            if(currentEffective->writes!=previous)++practiceFinisherContacts;
        }
        return true;
    }
    float hp{};const auto body=native::Resolve(c.actor.handle);
    if(!BodyHealth(c.actor,body,component,base,hp)){++finishUnproven;return true;}
    const auto amount=(std::min)(safe,(std::max)(0.f,hp-1.f));
    if(!fight){
        if(requested>=hp&&copies.HoldFinish(scope,c,seat,amount,true,now))++lateFinishHeld;else ++finishUnproven;
        return true;
    }
    if(!SameFight(c,fight)||!fight.offensive||(!TerminalMove(fight.move)&&!MultiHitFinish(fight.move))){++finishUnproven;return true;}
    if(copies.QueuePractice(scope,c,fight.local,amount,now,channel,false,&fight))++practiceFinisherContacts;
    return true;
}
inline bool CaptureFinisher(ProtectedCopies& copies,hits::Channel& channel,hits::Scope scope,native::Handle localSeat,
                            std::uintptr_t base,std::uintptr_t component,float debit,std::uintptr_t callerRva,
                            std::uint32_t mode,std::uint64_t now,std::uint64_t applyingHostId=0,bool reportable=true,std::uint64_t* nativeVictim=nullptr){
    if(nativeVictim)*nativeVictim=0;
    if(callerRva!=FinisherReturn||mode!=FinisherMode||!std::isfinite(debit)||debit<=0)return false;
    const auto copy=copies.ForComponent(scope,component);
    if(!copy.key||copy.actor.id==applyingHostId)return false;
    const auto body=native::Resolve(copy.actor.handle);
    float hp{};
    if(!BodyHealth(copy.actor,body,component,base,hp)){++finishUnproven;return true;}
    bool direct=false;
    if(auto* currentEffective=effectiveContact.Get()){
        if(currentEffective->projectile||currentEffective->copy.actor!=copy.actor||
           !currentEffective->Owns(scope,localSeat,component,now,applyingHostId)){++finishUnproven;return true;}
        currentEffective->attempted=true;
        direct=currentEffective->reportable;
        if(!direct){++finishUnproven;return true;}
    }
    if(!reportable){++finishUnproven;return true;}
    const auto fight=copies.CurrentFight(scope,localSeat,now,true);
    // The dedicated native step consumes the defender's remaining health. Only the matched
    // local player's offensive action can turn that write into an authority request.
    if(!SameFight(copy,fight)||!fight.offensive||(!direct&&!TerminalMove(fight.move)&&!MultiHitFinish(fight.move))||debit<hp){
        if(!fight&&debit>=hp&&copies.HoldFinish(scope,copy,localSeat,debit,false,now,direct))++lateFinishHeld;
        else ++finishUnproven;
        return true;
    }
    bool nativeDebit=false;
    if(copies.QueueTerminal(scope,copy,fight,now,channel,nativeVictim?&nativeDebit:nullptr))++finishDebits;
    if(nativeDebit)*nativeVictim=copy.actor.id;
    return true;
}
}
