#pragma once
#include "wound_observation.hpp"
#include "enemy_wound_actor.hpp"
#include "enemy_wound_blood_scope.hpp"
#include "enemy_wound_fiber.hpp"
#include "player_shot_surface_fields.hpp"
#include "guest_bullet_observation.hpp"
#include "guest_firearm_health.hpp"
#include "native_melee_action.hpp"

namespace standalone::guest_combat {
using StockDispatch=std::uint8_t(__fastcall*)(void*,void*);
inline std::atomic<std::uint64_t> stockProbes{},effectiveDebits{},effectiveSets{},effectiveRejected{},effectiveUnchanged{};
inline std::atomic<std::uint64_t> localTerminalSets{},localFinishingDebits{};
inline std::atomic<std::uint64_t> healthOnlyMeasured{},healthOnlyAwaitingDeath{},healthOnlyUnreported{};
struct EffectiveContact;
struct DebitAction {
    victim_roots::Action action{};
    std::uint64_t episode{},scope{},root{},previous{},serial{};
    std::uint32_t phase{};
    const char* reason{};
    bool paired{};
    std::uint8_t playerRole{2};
};
using ObserveDebitAction=void(*)(EffectiveContact&,std::uint64_t,bool);
inline ObserveDebitAction observeDebitAction{};
inline hits::Blow (*physicalFinisher)(const EffectiveContact&,hits::HealthChange){};
struct NativeHitObservation {
    hits::Scope scope{};hits::Target target{};std::uint64_t at{},weapon{};
    hits::Cause cause{};float raw{},before{},after{};std::optional<std::uint32_t> zone{};
    BulletObservation response{};
    std::uint64_t serial{};
    DebitAction owner{};
};
inline std::mutex nativeHitLock;
inline std::array<NativeHitObservation,16> nativeHitRing{};
inline unsigned nativeHitCount{};
inline void RecordNativeHit(const NativeHitObservation& hit){
    if(hit.serial&&melee_trace::memory.load()){
        melee_trace::Edge(melee_trace::SourceWound,0,hit.serial,0,{hit.target.hostId,hit.target.guestId,melee_trace::Bits(hit.before,hit.after),
            hit.weapon,hit.zone.value_or(UINT32_MAX)});
        melee_trace::Mark(melee_trace::Contact,hit.target.guestId);
    }
    if(hit.cause==hits::Cause::MeasuredMelee&&hit.owner.episode)
        rendered_stage::journal.Debit(hit.scope,hit.target,hit.serial,hit.owner.episode,hit.owner.phase,hit.owner.serial,hit.at,false);
    std::lock_guard lock(nativeHitLock);nativeHitRing[nativeHitCount++%nativeHitRing.size()]=hit;
}
inline std::string NativeHitsJson(){
    decltype(nativeHitRing) rows;unsigned total{};
    {std::lock_guard lock(nativeHitLock);rows=nativeHitRing;total=nativeHitCount;}
    const unsigned count=(std::min)(static_cast<unsigned>(rows.size()),total);
    std::string out="[";
    for(unsigned i=0;i<count;++i){
        const auto& r=rows[(total-count+i)%rows.size()];if(i)out+=',';
        out+="{\"tick\":"+std::to_string(r.at)+",\"hostBoot\":"+std::to_string(r.scope.hostBoot)+",\"guestBoot\":"+std::to_string(r.scope.guestBoot)+
            ",\"run\":"+std::to_string(r.scope.run)+",\"encounter\":"+std::to_string(r.scope.encounter)+",\"hostId\":"+std::to_string(r.target.hostId)+
            ",\"guestId\":"+std::to_string(r.target.guestId)+",\"spawner\":"+std::to_string(r.target.spawner)+",\"occurrence\":"+std::to_string(r.target.occurrence)+
            ",\"attack\":\""+(r.cause==hits::Cause::MeasuredBullet?"bullet":"melee")+"\",\"weapon\":"+std::to_string(r.weapon)+
            ",\"responseZone\":"+(r.zone?std::to_string(*r.zone):"null")+",\"rawAmount\":"+std::to_string(r.raw)+
            ",\"beforeHp\":"+std::to_string(r.before)+",\"afterHp\":"+std::to_string(r.after);
        if(r.cause==hits::Cause::MeasuredMelee&&r.before>0.f&&r.after==0.f){
            out+=",\"ownerMove\":\""+std::to_string(r.owner.action.name)+"\",\"ownerEpisode\":"+
                std::to_string(r.owner.episode)+",\"ownerPhase\":"+std::to_string(r.owner.phase)+",\"ownerWireSerial\":"+std::to_string(r.owner.serial)+
                ",\"ownerStageEvidence\":\""+(r.owner.reason?r.owner.reason:"physical action unavailable")+"\"";
        }
        if(r.cause==hits::Cause::MeasuredBullet)out+=",\"hitSerial\":"+(r.serial?std::to_string(r.serial):"null")+",\"bulletResponse\":"+r.response.Json();
        out+="}";
    }
    return out+"]";
}
inline void LocateWound(clicker_reaction::Sample& reaction,const Actor& target,std::uintptr_t victim,const std::array<float,4>& point){
    if(!reaction.body||reaction.body!=victim||!hits::BulletWorld::ValidPoint(point))return;
    nr_enemy::pose::NativePose pose{};
    if(!target.Matches(victim)||!enemy_animation::ReadRoot(victim,pose)||!target.Matches(victim))return;
    const auto q=player_math::BlendRotation(pose.rotation,pose.rotation,0);
    const std::array<float,4> delta{point[0]-pose.position[0],point[1]-pose.position[1],point[2]-pose.position[2],0};
    const auto local=player_math::Rotate({-q[0],-q[1],-q[2],q[3]},delta);
    if(!std::isfinite(local[0])||!std::isfinite(local[1])||!std::isfinite(local[2])||std::hypot(local[0],local[1],local[2])>4.f)return;
    reaction.hasImpact=true;std::copy_n(local.begin(),3,reaction.impactLocal.begin());
}
struct EffectiveContact {
    ProtectedCopies* copies{};hits::Channel* channel{};hits::Scope scope{};Actor local{};native::Handle source{};
    Copy copy{};std::uintptr_t victim{},component{};float shadow{};std::uint64_t at{};unsigned writes{};
    float healthOnlyAmount{},initialHealth{},limitedHealthOnly{},limitedMelee{};bool healthOnlyWrite{};
    hits::BulletImpact bullet{};std::uint64_t bulletSerial{};bool bulletZero{};
    std::uintptr_t bulletEvent{};bool bulletDebit{},unknownReaction{};
    float contactAmount{},floor{};bool nativeWeaponMelee{};
    hits::Cause measuredCause{};bool measuredWrite{},described{};
    std::uintptr_t nativeEvent{};
    std::uint64_t weapon{};float rawAmount{};std::optional<std::uint32_t> responseZone{};
    BulletObservation response{};
    clicker_reaction::Sample reaction{};
    firearm_health::Sample firearmHealth{};
    std::uintptr_t healthImage{};
    void BeginHealthSample(std::uintptr_t event){
        if(reportable&&!floor&&!projectile&&FirearmWeapon())
            firearmHealth.Enter(healthImage,copy.actor,victim,component,scope,event);
    }
    hits::HealthChange MeasuredHealth(float after)const{
        return firearmHealth.reconciled?firearmHealth.attributed:hits::HealthChange{initialHealth-childLoss,after};
    }
    void ReportCombinedRemainder(std::uint64_t now){
        const auto extra=firearmHealth.remainder;firearmHealth.remainder={};
        if(reportable&&extra.Valid()&&copies&&channel)
            copies->QueueMeasured(scope,copy,local,hits::Cause::MeasuredBullet,extra,now,*channel);
    }
    std::uint64_t FirearmWeapon()const{
        if(!bulletSerial&&measuredCause!=hits::Cause::MeasuredBullet)return 0;
        const auto gun=bulletSerial?bullet.weapon:weapon;
        return player_shot_surface::Firearm(gun)?gun:0;
    }
    enemy_wound_surface::Source FirearmSource()const{
        if(!component||!reportable||floor||projectile)return {};
        const auto gun=FirearmWeapon();
        if(!gun)return {};
        const auto shooter=native::Resolve(local.handle);
        if(!local.Matches(shooter)||!copy.actor.Matches(victim))return {};
        return {shooter,victim,gun,0,0,0,false,gunshot_trace::Token(shooter,victim,gun)};
    }
    void ObserveFirearm(){
        if(FirearmWeapon()){reaction.body=victim;reaction.fiber=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());}
    }
    void MeasureImpact(const std::array<float,4>& point){LocateWound(reaction,copy.actor,victim,point);}
    void FinishReaction(std::uint64_t serial,hits::HealthChange change,std::uint64_t now){
        if(firearmHealth.combined)return;
        if(FirearmWeapon()&&reportable)gunshot_trace::Bind(victim,scope,copy.Target(),serial,change);
        if(serial&&change.Valid()&&reaction.body&&reportable&&melee_trace::memory.load())
            wound_observation::journal.Record({scope,copy.Target(),serial},victim,copy.actor.handle.slot,copy.actor.handle.generation,reaction,now);
        const bool survivingBullet=change.after>0.f&&(measuredCause==hits::Cause::MeasuredBullet||bulletSerial);
        if(serial&&change.Valid()&&reaction.body&&reportable&&clicker_reaction::Eligible(copy.key.spawner,survivingBullet&&FirearmWeapon()))
            clicker_reaction::ledger.Wound({scope,copy.Target(),serial},false,copy.actor.handle.slot,copy.actor.handle.generation,
                victim,reaction,responseZone.value_or(UINT32_MAX),now,survivingBullet,!infected_archetype::Clicker(copy.key.spawner));
    }
    float childLoss{};
    bool Measuring()const{return hits::Measured(measuredCause)&&reportable&&!floor;}
    bool meleeResponseSeen{};
    DebitAction ownerAction{};
    void ObserveMelee(std::uint64_t now,bool lethal=false){
        if(observeDebitAction&&Measuring()&&measuredCause==hits::Cause::MeasuredMelee)
            observeDebitAction(*this,now,lethal);
    }
    bool FinishMeasured(std::uintptr_t image,std::uint64_t now,bool peerAcceptsKnifeFinish=false){
        if(!Measuring()||bulletSerial)return false;
        std::uintptr_t storage{};float after{};
        if(!ReadHealth(image,copy.actor,victim,component,storage,after))return false;
        const auto observed=MeasuredHealth(after);
        auto change=observed;
        // The wire describes the requested finish. Keep actual local HP in
        // the journal. A reduced or refused write reports only its real loss.
        if(measuredCause==hits::Cause::MeasuredMelee&&limitedMelee>0&&after==limitedMelee)
            change.after=0;
        std::uint64_t serial{};
        if(measuredWrite&&change.Valid()&&change.after==0.f)ObserveMelee(now,true);
        if(measuredWrite&&!described&&change.Valid()){
            if(measuredCause==hits::Cause::MeasuredBullet&&!firearmHealth.combined&&response.Valid()){
                serial=copies->QueueMeasuredImpact(scope,copy,local,response.raw,response.impact,change,now,*channel);
                if(serial){
                    enemies::book.NoteBullet(copy.key,copy.hostId,serial,now,encounter_join::BulletPhase::Begin);
                    enemies::book.NoteBullet(copy.key,copy.hostId,serial,now,after==0.f?encounter_join::BulletPhase::Lethal:encounter_join::BulletPhase::Survived);
                }
            }else{
                // Brewery's 15,000-point switchblade contact had no replayable attack
                // response. Keep the stock guest readback, including the terminal zero.
                const bool knife=peerAcceptsKnifeFinish&&measuredCause==hits::Cause::MeasuredMelee&&
                    weapon==hits::SwitchbladeWeapon&&rawAmount==hits::SwitchbladeFinishAmount&&
                    change.after==0.f&&change.before<=rawAmount&&!childLoss&&!meleeResponseSeen&&
                    InfectedHealthTarget(image,victim);
                const auto route=knife?hits::Cause::SwitchbladeFinishHealth:measuredCause;
                hits::FinisherStage stage{};
                hits::Blow physical{};
                if(physicalFinisher&&measuredCause==hits::Cause::MeasuredMelee&&change.after==0){
                    physical=physicalFinisher(*this,change);
                    if(physical.Valid()&&ownerAction.paired&&ownerAction.serial&&ownerAction.playerRole<2)stage={ownerAction.episode,ownerAction.serial,ownerAction.action.name,ownerAction.phase,
                                               copy.actor.handle.generation,ownerAction.playerRole};
                }
                serial=copies->QueueMeasured(scope,copy,local,route,change,now,*channel,stage,physical);
                if(physical.Valid()&&!stage){
                    const terminal_finisher::Life life{scope,copy.Target(),copy.key.book,copy.actor.handle.generation};
                    hits::Event missed{};missed.serial=serial;missed.finisher.episode=ownerAction.episode;
                    missed.finisher.phase=ownerAction.phase;missed.finisher.wire=ownerAction.serial;
                    terminal_finisher::journal.Record(life,terminal_finisher::Note::Missing,now,&missed,true);
                }
            }
        }
        ReportCombinedRemainder(now);
        FinishReaction(serial,observed,now);
        RecordNativeHit({scope,copy.Target(),now,weapon,measuredCause,rawAmount,observed.before,observed.after,
            firearmHealth.combined?std::optional<std::uint32_t>{}:responseZone,firearmHealth.combined?BulletObservation{}:response,serial,ownerAction});
        return serial!=0;
    }
    std::uint64_t move{},reactionItem{};
    bool projectile{},stockMelee{},finishMarker{},terminalReported{},attempted{},reportable{true};
    void Begin(ProtectedCopies& registry,hits::Channel& stream,hits::Scope link,Actor player,native::Handle src,
               const Copy& matched,std::uintptr_t image,std::uintptr_t body,std::uint64_t now,bool thrown){
        std::uintptr_t hpComponent{};float health{};
        if(!matched.hostId||!matched.component||!ReadHealth(image,matched.actor,body,matched.component,hpComponent,health)||health<=0.f)return;
        copies=&registry;channel=&stream;scope=link;local=player;source=src;copy=matched;
        healthImage=image;victim=body;component=hpComponent;initialHealth=shadow=health;at=now;projectile=thrown;
        if(infected_archetype::Clicker(copy.key.spawner)||(melee_trace::memory.load()&&enemy_animation::Family(body)==1)){reaction.body=body;reaction.fiber=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());}
        const int subject=melee_trace::Subject(body);if(subject>=0)melee_trace::bodies[subject].component=hpComponent;
    }
    hits::Scope ObserveRoster(hits::Scope live,const nr_enemy::View& row,bool fresh){
        if(!live||scope!=live)return {};
        if(row.key&&(row.key!=copy.key||row.friendly||!row.alive)){reportable=false;return {};}
        // The guest still owns this native guard after P1's death or a lost offer.
        // Only a new dispatch may claim damage after the peer mapping changes.
        if(!fresh||!row.key||!row.paired||!row.peerAlive||row.peerId!=copy.hostId)reportable=false;
        return live;
    }
    bool Owns(hits::Scope live,native::Handle seat,std::uintptr_t storage,std::uint64_t now,std::uint64_t applying){
        if(!copies||scope!=live||storage!=component||copy.actor.id==applying||
           (!projectile&&!local.Matches(native::Resolve(source)))||!local.Matches(native::Resolve(seat))||!copy.actor.Matches(victim))return false;
        std::uintptr_t current{};
        if(!native::Read(victim+0x610,current)||current!=component)return false;
        const auto row=copies->FindCopy(scope,copy.actor);
        if(row.key!=copy.key)return false;
        if(row.hostId!=copy.hostId||now<at||now-at>=hits::LifeMs||
           (projectile&&!copies->OwnsProjectile(scope,local,source,now,reactionItem)))reportable=false;
        return true;
    }
    void Debit(float amount,std::uint64_t now,bool absolute){
        attempted=true;
        if(terminalReported||reactionItem)return;
        if(!std::isfinite(amount)||amount<=0.f||amount>hits::MaxAmount){++effectiveRejected;return;}
        const float effective=(std::min)(amount,(std::max)(0.f,shadow-floor));
        if(effective<=0.f)return;
        shadow-=effective;
        const bool finish=!projectile&&floor>=1.f&&(finishMarker||TerminalMove(move));
        const bool sent=reportable&&(finish?copies->QueuePractice(scope,copy,local,effective,now,*channel,true)
                                         :copies->QueueContact(scope,copy,effective,now,*channel,move,local,stockMelee));
        if(sent){
            ++writes;if(absolute)++effectiveSets;else ++effectiveDebits;
        }else ++effectiveRejected;
    }
    bool HealthOnlyDebit(float amount)const{
        return healthOnlyAmount&&reportable&&floor==0.f&&(amount==healthOnlyAmount||amount==(std::min)(initialHealth,healthOnlyAmount));
    }
    bool HealthOnlySet(int remaining)const{
        return healthOnlyAmount&&reportable&&floor==0.f&&remaining>=0&&
               static_cast<float>(remaining)==std::floor((std::max)(0.f,initialHealth-healthOnlyAmount));
    }
    void FinishHealthOnly(std::uintptr_t image,std::uint64_t now){
        if(!healthOnlyAmount||!healthOnlyWrite||!reportable||floor!=0.f||!local.Matches(native::Resolve(source)))return;
        std::uintptr_t storage{};float after{};
        const bool readable=ReadHealth(image,copy.actor,victim,component,storage,after);
        const float expected=(std::max)(0.f,initialHealth-healthOnlyAmount);
        const bool limited=limitedHealthOnly>0&&readable&&after==limitedHealthOnly&&expected==0;
        if(!limited&&readable&&std::fabs(after-expected)>=.001f){
            // Armor or a stock clamp can turn a large raw contact into an ordinary small debit.
            const float difference=initialHealth-after;
            if(!writes&&difference>0.f&&difference<=hits::MaxAmount)
                copies->QueueContact(scope,copy,difference,now,*channel,move,local,stockMelee);
            return;
        }
        if(!readable&&expected>0.f)return;
        if(!copies->ReportHealthOnly(scope,copy,local,healthOnlyAmount,readable,now,*channel)){++healthOnlyUnreported;return;}
        if(readable)++healthOnlyMeasured;else ++healthOnlyAwaitingDeath;
    }
};
inline enemy_wound_fiber::Slot<EffectiveContact> effectiveContact;
// A nested dispatch establishes its own provenance, including when it takes the ordinary stock path.
template<class Next> inline std::uint8_t WithEffective(EffectiveContact* current,Next original,void* event,void* victim){
    auto* previous=effectiveContact.Set(current);
    auto* priorWitness=clicker_reaction::observing.Get();
    clicker_reaction::observing.Set(current&&current->reaction.body?&current->reaction:nullptr);
    const auto source=current?current->FirearmSource():enemy_wound_surface::Source{};
    const auto* before=enemy_wound_surface::Exchange(source.shooter?&source:nullptr);
    if(current)current->BeginHealthSample(reinterpret_cast<std::uintptr_t>(event));
    bool returned=false;
    __try{const auto answer=original(event,victim);returned=true;return answer;}
    __finally{
        const auto saved=GetLastError();
        if(current)current->firearmHealth.Leave(returned);
        enemy_wound_surface::Exchange(before);effectiveContact.Set(previous);clicker_reaction::observing.Set(priorWitness);
        SetLastError(saved);
    }
}
inline bool CaptureDebit(hits::Scope scope,native::Handle seat,std::uintptr_t component,float amount,
                         std::uint64_t now,std::uint64_t applyingHostId=0){
    auto* p=effectiveContact.Get();
    if(!p||!p->Owns(scope,seat,component,now,applyingHostId)||!std::isfinite(amount)||amount<=0)return false;
    if(!p->floor)p->firearmHealth.Mark();
    if(p->bulletSerial){p->attempted=p->bulletDebit=true;return false;}
    if(p->Measuring()){p->attempted=p->measuredWrite=true;return false;}
    if(p->nativeWeaponMelee){p->attempted=true;return false;}
    if(p->HealthOnlyDebit(amount)){p->attempted=p->healthOnlyWrite=true;return false;}
    p->Debit(amount,now,false);return true;
}
inline bool CapturePrediction(hits::Scope scope,native::Handle seat,std::uintptr_t component,float amount,
                              std::uint64_t now,std::uint64_t applyingHostId=0){
    auto* currentEffective=effectiveContact.Get();
    return currentEffective&&std::isfinite(amount)&&amount>0&&currentEffective->Owns(scope,seat,component,now,applyingHostId)&&
           !currentEffective->bulletSerial&&!currentEffective->Measuring()&&!currentEffective->nativeWeaponMelee&&!currentEffective->HealthOnlyDebit(amount);
}
inline bool CaptureSet(hits::Scope scope,native::Handle seat,std::uintptr_t component,int remaining,
                       std::uint64_t now,std::uint64_t applyingHostId=0){
    auto* p=effectiveContact.Get();
    if(!p||!p->Owns(scope,seat,component,now,applyingHostId))return false;
    if(remaining>=0&&!p->floor)p->firearmHealth.Mark();
    if(p->reactionItem){
        int before{};
        return native::Read(component+0x40,before)&&remaining<before;
    }
    if(p->bulletSerial){
        p->attempted=true;p->bulletZero|=remaining==0;p->bulletDebit|=remaining>=0&&static_cast<float>(remaining)<p->initialHealth;
        return false;
    }
    if(p->Measuring()){
        p->attempted=true;p->measuredWrite|=remaining>=0&&static_cast<float>(remaining)<p->initialHealth;
        return false;
    }
    if(p->nativeWeaponMelee){p->attempted=true;return false;}
    if(p->HealthOnlySet(remaining)){p->attempted=p->healthOnlyWrite=true;return false;}
    const float to=static_cast<float>((std::max)(0,remaining));
    p->attempted=true;
    if(to<p->shadow)p->Debit(p->shadow-to,now,true);
    // A stock zero written inside this guest player's verified contact is an actual
    // game transition. The enemy roster separately waits for npc-killed? before publishing.
    if(remaining==0&&p->reportable&&p->floor==0.f){++localTerminalSets;return false;}
    return true;
}
}
