#pragma once
#include "off_guard_core.hpp"
#include "perception_script.hpp"
#include "melee.hpp"
#include "runner_trace.hpp"

namespace standalone::r20_off_guard {
namespace mem=native_join::native;
inline constexpr encounter_start_pin::Target Predicate{"infected off-guard stealth eligibility",OffGuardRva,40,OffGuardFnv40};
using RetailPredicate=std::uint8_t(__fastcall*)(void*,void*);
inline RetailPredicate original{};
static_assert(Slots==encounter_join::MaxEnemies);
inline Candidates candidates;
inline std::array<std::atomic<Id>,5> outcomes{};
inline std::atomic<Id> guestCalls{},guestPositive{},stockPositive{},stockNegative{},published{},publishedEngaged{};

inline Identity Identify(const guest_combat::Actor& owner,std::uintptr_t body){
    return {body,owner.handle.slot,owner.id,owner.handle.generation};
}
inline guest_combat::Actor Owner(const Identity& who){return {{who.handle,who.generation,0},who.id};}
inline bool Infected(std::uintptr_t body){
    std::uintptr_t table{},entry{};
    return mem::Read(body,table)&&table==mem::game+InfectedTable&&mem::Read(table+OffGuardSlot,entry)&&entry==mem::game+Predicate.rva;
}
inline bool Active(Id version){
    return version&&enemies::scopeVersion.load(std::memory_order_acquire)==version&&guest_combat::activeGuest.load(std::memory_order_acquire)&&
        enemies::worldActive.load(std::memory_order_acquire)&&native_join::shared.actorAllowed.load(std::memory_order_acquire);
}

// These ordinary contact actions were observed on the guest in the r20-r22
// Gas Station runs. Their synchronised victim animation does not grant stealth.
inline bool OrdinaryHit(Id name){
    return name==nr_runner::Sid("fist-light-attack-1-hit-inf")||
           name==nr_runner::Sid("fist-light-attack-2-hit-inf")||
           name==nr_runner::Sid("fist-light-attack-left-1-hit-inf")||
           name==nr_runner::Sid("fist-wall-attack-enter-right-hit");
}
inline unsigned NativeAction(const melee_query::Reading& move,Id finisher,Id npc,Id player){
    if(!move.valid||!npc||!player||npc==player)return 0;
    unsigned flags=Readable;
    if(finisher)flags|=NativeFinisher;
    if(r97_melee::PairedAction(move.move))flags|=RegisteredPair;
    if(r17_perception::HitReaction(move.move))flags|=StockReaction;
    if(move.move&&move.defender==npc&&move.attacker&&move.attacker!=npc)flags|=IncomingMove;
    if(OrdinaryHit(move.move)&&!(flags&(NativeFinisher|RegisteredPair))&&
       (!move.attacker||move.attacker==player)&&(!move.defender||move.defender==npc)){
        flags|=CompatibleOrdinary;
        if(move.attacker==player&&move.defender==npc)flags|=OrdinaryContact;
    }
    if((flags&(NativeFinisher|RegisteredPair))||((flags&(StockReaction|IncomingMove))&&!(flags&OrdinaryContact)))flags|=Occupied;
    return flags;
}
inline bool SameOrdinaryDisplay(const Candidate& c,const r97_melee::VisualPhase& p){
    return (c.flags&CompatibleOrdinary)&&!(c.flags&Occupied)&&!p.host&&p.episode&&p.scope==c.scope&&p.name==c.move&&
        p.spawner==c.spawner&&p.ordinal==c.ordinal&&p.hostId==c.hostEnemy&&p.guestId==c.npc.id&&p.playerId==c.player.id&&
        p.enemyActor==c.npc.body&&p.playerActor==c.player.body&&p.enemyGeneration==c.npc.generation&&p.playerGeneration==c.player.generation;
}
inline void CheckDisplay(Candidate& c,Id now){
    if(!r97_melee::visual.MayOwn(c.npc.body))return;
    c.flags|=VisualOwner;
    r97_melee::VisualPhase phase{};
    if((c.flags&CompatibleOrdinary)&&!(c.flags&Occupied)&&r97_melee::visual.TryRead(false,c.scope,now,phase)&&SameOrdinaryDisplay(c,phase))
        c.flags|=OrdinaryVisual;
    else c.flags|=Occupied;
}

// Only the practice runner publishes a small sample of actual predicate calls.
// The hook records the call's QPC here. The script thread owns trace I/O.
struct Sample {Candidate candidate{};Outcome outcome{};Id at{},qpc{};std::uint8_t originalByte{};};
struct Mailbox {
    std::atomic<unsigned> phase{};
    std::atomic<Id> last{};
    Sample sample{};
    bool Put(const Candidate& c,Outcome outcome,Id now,std::uint8_t result){
        const Id previous=last.load(std::memory_order_relaxed);
        if(previous&&now>=previous&&now-previous<200)return false;
        unsigned empty{};
        if(!phase.compare_exchange_strong(empty,1,std::memory_order_acquire))return false;
        const auto latest=last.load(std::memory_order_relaxed);
        if(latest!=previous&&now>=latest&&now-latest<200){phase.store(0,std::memory_order_release);return false;}
        LARGE_INTEGER qpc{};QueryPerformanceCounter(&qpc);
        sample={c,outcome,now,static_cast<Id>(qpc.QuadPart),result};
        last.store(now,std::memory_order_relaxed);phase.store(2,std::memory_order_release);return true;
    }
    bool Take(Sample& out){
        if(phase.load(std::memory_order_acquire)!=2)return false;
        out=sample;phase.store(0,std::memory_order_release);return true;
    }
};
// A frequent false result must never displace the runner's first positive decision.
inline std::array<std::array<Mailbox,2>,Slots> traceMail{};
inline void Drain(unsigned index,Id scope){
    if(index>=Slots||!runner_trace::Enabled())return;
    for(auto& box:traceMail[index]){
        Sample s{};
        if(!box.Take(s))continue;
        const auto& c=s.candidate;
        if(c.scope!=scope||!runner_trace::Runner(c.npc.id))continue;
        const bool signedFresh=(c.flags&Signed)&&s.at<c.expires;
        // T14 retains the r20 outcome bits. Bit 14 marks captures that preserve each occupancy reason.
        const unsigned reasons=c.flags&(NativeFinisher|RegisteredPair|StockReaction|IncomingMove|OrdinaryContact|VisualOwner|OrdinaryVisual|CompatibleOrdinary);
        const unsigned flags=(s.originalByte?1u:0u)|(s.outcome==Veto?2u:0u)|(signedFresh?4u:0u)|
            (signedFresh&&(c.flags&Exposed)?8u:0u)|((c.flags&Occupied)?16u:0u)|((c.flags&Readable)?32u:0u)|(reasons<<1)|(1u<<14);
        runner_trace::Push(runner_trace::Kind::MeleeEligibility,flags,c.npc.id,c.player.id,c.move,
            {c.health,c.maximum,static_cast<float>(s.at>=c.sampled?s.at-c.sampled:0),
             static_cast<float>(signedFresh?c.expires-s.at:0),static_cast<float>(c.npc.generation),
             static_cast<float>(c.player.generation),static_cast<float>(s.outcome),static_cast<float>(s.originalByte)},s.qpc);
    }
}

// Owned only by the serialized awareness script callback. An explicit signed
// clear or expiry takes effect even on frames which reuse a recent native sample.
inline std::array<Candidate,Slots> nativeSamples{};
inline void Begin(bool guest,Id version){
    const Id scope=guest?version:0;
    if(candidates.Scope()!=scope){
        candidates.Begin(scope);
        nativeSamples.fill({});
        r22_stun::samples.Bind({});
    }
}
inline void Forget(unsigned index){
    if(index>=Slots)return;
    candidates.Forget(index);nativeSamples[index]={};r22_stun::samples.Forget(index);Drain(index,candidates.Scope());
}
inline void PublishCandidate(unsigned index,const Candidate& c){
    candidates.Publish(index,c);
    if(c.flags&Practice){
        r22_stun::samples.Bind({c.scope,practice::room.token.load(),c.npc.id,c.player.id,c.npc.body,c.player.body,
                               c.npc.generation,c.player.generation,index});
    }else r22_stun::samples.Forget(index);
}
template<class Eyes>
void Publish(unsigned index,enemies::Game& game,const nr_enemy::Link& link,Id version,const nr_enemy::View& view,
             const nr_enemy::Binding& binding,const guest_combat::Actor& npc,const Eyes& eyes,
             const std::optional<r20_awareness::State>& state,Id now){
    if(index>=Slots)return;
    Drain(index,version);
    nr_enemy::Key owned{};
    if(!Active(version)||link.host||!link.Fresh(now)||!r15_awareness::Paired(view,link)||!binding||binding.id!=npc.id||
       npc.id!=view.key.id||binding.generation!=npc.handle.generation||!Infected(binding.actor)||
       !enemies::group.Holds(view.key.spawner,view.key.occurrence,owned)||owned!=view.key){
        Forget(index);return;
    }
    const auto victim=Identify(npc,binding.actor),p2=Identify(eyes.owners[0],eyes.bodies[0]),p1=Identify(eyes.owners[1],eyes.bodies[1]);
    const bool practice=runner_trace::Runner(npc.id);
    const bool signedState=state&&state->expiresAt>now&&state->revision;
    const bool guestExposed=signedState&&state->GuestExposed(!native_join::practiceProfile.load());
    const bool readMove=practice||guestExposed;
    auto& cache=nativeSamples[index];
    if(cache.scope!=version||cache.npc!=victim||cache.player!=p2||cache.partner!=p1||cache.spawner!=view.key.spawner||
       cache.ordinal!=view.key.occurrence||cache.hostEnemy!=view.peerId||!cache.sampled||
       now<cache.sampled||now-cache.sampled>=90||(readMove&&!(cache.flags&Readable))){
        Candidate sample{};sample.npc=victim;sample.player=p2;sample.partner=p1;sample.scope=version;sample.sampled=now;
        sample.spawner=view.key.spawner;sample.ordinal=view.key.occurrence;sample.hostEnemy=view.peerId;
        if(!guest_combat::ReadHealth(mem::game,npc,binding.actor,0,sample.healthComponent,sample.health,&sample.maximum)||sample.health<=0){
            Forget(index);return;
        }
        if(readMove){
            const auto move=melee_query::Read(game,npc.id);Id finishing{};
            if(move.valid&&r17_perception::Query(game,r17_perception::InFinisher,{npc.id},finishing)){
                sample.move=move.move;sample.flags|=NativeAction(move,finishing,victim.id,p2.id);
            }
        }
        cache=sample;
    }
    const auto fresh=enemies::CurrentLink();
    const auto current=enemies::book.TrialAt(index);
    if(game.Faulted()||!Active(version)||!fresh.Same(link)||fresh.host||!fresh.Fresh(game.Tick())||
       current.key!=view.key||r15_awareness::Paired(current,fresh)!=r15_awareness::Paired(view,link)||!eyes.Live()||!npc.Matches(binding.actor)){
        Forget(index);return;
    }
    Candidate c=cache;
    if(signedState){
        c.flags|=Signed;if(guestExposed)c.flags|=Exposed;
        c.expires=state->expiresAt;c.proofRevision=state->revision;
    }
    if(practice)c.flags|=Practice;
    PublishCandidate(index,c);
    published.fetch_add(1,std::memory_order_relaxed);
    if(guestExposed)publishedEngaged.fetch_add(1,std::memory_order_relaxed);
}

struct StealthRead {Id tick{},actor{},generation{},player{};bool stock{},veto{};};
inline std::array<std::atomic<StealthRead>,64> stealthReads{};
inline std::uint8_t __fastcall Eligibility(void* npc,void* target){
    const auto result=original(npc,target);
    const auto error=GetLastError();
    const auto scope=candidates.Scope();
    bool veto=false;
    if(scope&&Active(scope)){
        guestCalls.fetch_add(1,std::memory_order_relaxed);
        if(result)guestPositive.fetch_add(1,std::memory_order_relaxed);
        const Id now=GetTickCount64();
        const auto current=[&](unsigned i,Candidate& c){
            const auto victim=Owner(c.npc),player=Owner(c.player),partner=Owner(c.partner);
            const auto first=mem::Seat(0),second=mem::Seat(1);
            if(!victim.Matches(c.npc.body)||!r15_awareness::SeatOwns(c.player.body,mem::Resolve(first),player)||
               !r15_awareness::SeatOwns(c.partner.body,mem::Resolve(second),partner))return false;
            CheckDisplay(c,now);
            if(result&&Choose(c,true,now)==Veto){
                std::uintptr_t component{};
                if(!Infected(c.npc.body)||!guest_combat::ReadHealth(mem::game,victim,c.npc.body,c.healthComponent,component,c.health,&c.maximum)||
                   c.health<=0)return false;
            }
            if((c.flags&Signed)&&r15_awareness::channel.authority.Revision(i)!=c.proofRevision)c.flags&=~(Signed|Exposed);
            return Active(scope)&&mem::Seat(0)==first&&mem::Seat(1)==second;
        };
        const auto observed=[&](unsigned i,const Candidate& c,Outcome outcome,Id at){
            outcomes[outcome].fetch_add(1,std::memory_order_relaxed);
            (result?stockPositive:stockNegative).fetch_add(1,std::memory_order_relaxed);
            if((c.flags&Practice)&&runner_trace::Runner(c.npc.id))traceMail[i][result?1:0].Put(c,outcome,at,result);
        };
        const auto d=candidates.Evaluate(reinterpret_cast<std::uintptr_t>(npc),reinterpret_cast<std::uintptr_t>(target),scope,now,result!=0,current,observed);
        veto=d.matched&&d.outcome==Veto;
    }
    if(npc&&target&&reinterpret_cast<Id>(target)==mem::Player(0)){
        const auto a=guest_combat::Identify(reinterpret_cast<Id>(npc));
        if(a.id)stealthReads[a.id%stealthReads.size()].store({GetTickCount64(),a.id,a.handle.generation,
            mem::Seat(0).generation,result!=0,veto});
    }
    SetLastError(error);return veto?0:result;
}
inline void ObserveStockStun(r22_stun::Predicate predicate,Id token,Id runner,bool value){
    if(predicate==r22_stun::Predicate::None||!runner_trace::Runner(runner)||!practice::room.Live(token))return;
    const Id scope=candidates.Scope();if(!Active(scope))return;
    // Timestamp the natural return before a different worker can win a sample or
    // roster validation can delay the record. Only the guest practice runner reaches here.
    LARGE_INTEGER returned{};QueryPerformanceCounter(&returned);
    const Id now=GetTickCount64();
    const auto ticket=r22_stun::samples.Reserve(predicate,scope,token,runner,value,now);if(!ticket)return;
    const auto miss=[&]{r22_stun::samples.Miss(ticket);++r22_stun::counts[ticket.index].sampleUnavailable;};
    const auto link=enemies::CurrentLink();if(link.host||!link.Fresh(now)){miss();return;}
    practice::Body body{};float hp{},capacity{};
    if(!practice::room.ReadBody(0,body,hp,capacity)||body.token!=token||body.actor.id!=runner){miss();return;}
    const auto victim=mem::Resolve(body.actor.handle),p2=mem::Player(0);
    const auto current=[&](unsigned,const Candidate& c){
        return c.npc==Identify(body.actor,victim)&&c.healthComponent==body.component&&
            r15_awareness::SeatOwns(c.player.body,mem::Player(0),Owner(c.player))&&
            r15_awareness::SeatOwns(c.partner.body,mem::Player(1),Owner(c.partner))&&practice::room.Live(token)&&Active(scope);
    };
    bool recorded{};
    const auto observe=[&](unsigned slot,const Candidate& c,Outcome,Id){
        if(!r22_stun::samples.Current(ticket))return;
        const bool fresh=(c.flags&Signed)&&now<c.expires&&r15_awareness::channel.authority.Revision(slot)==c.proofRevision;
        const bool readable=(c.flags&Readable)&&c.sampled&&now>=c.sampled&&now-c.sampled<=LocalLifeMs;
        const auto flags=static_cast<unsigned>(predicate)|(value?4u:0u)|(fresh?8u:0u)|(fresh&&(c.flags&Exposed)?16u:0u)|
            (readable&&(c.flags&NativeFinisher)?32u:0u)|(readable?64u:0u)|(readable&&(c.flags&OrdinaryContact)?128u:0u)|
            (ticket.afterGap?256u:0u);
        if(runner_trace::Push(runner_trace::Kind::GuestRunnerStun,flags,runner,c.player.id,readable?c.move:0,
                {hp,capacity,static_cast<float>(now>=c.sampled?now-c.sampled:0),
                 static_cast<float>(c.npc.generation&0xffff),static_cast<float>(c.npc.generation>>16),
                 static_cast<float>(c.player.generation&0xffff),static_cast<float>(c.player.generation>>16)},static_cast<Id>(returned.QuadPart))){
            recorded=true;++r22_stun::counts[ticket.index].recorded;
        }
    };
    candidates.Evaluate(victim,p2,scope,now,false,current,observe);
    if(!recorded)miss();
}
inline std::string Status(){
    std::ostringstream o;
    o<<"{\"guestCalls\":"<<guestCalls<<",\"guestOriginalPositive\":"<<guestPositive
     <<",\"mappedSnapshots\":"<<published<<",\"engagedSnapshots\":"<<publishedEngaged
     <<",\"mappedOriginalPositive\":"<<stockPositive<<",\"mappedOriginalFalse\":"<<stockNegative
     <<",\"overridden\":"<<outcomes[Veto]<<",\"unconfirmed\":"<<outcomes[StockUnknown]
     <<",\"unaware\":"<<outcomes[StockUnaware]<<",\"occupied\":"<<outcomes[StockBusy]<<",\"practiceStunGetter\":{";
    for(unsigned i=0;i<r22_stun::counts.size();++i){
        const auto& c=r22_stun::counts[i];if(i)o<<",";
        o<<(i?"\"knee\":{":"\"stunned\":{")<<"\"dispatches\":"<<c.dispatched<<",\"oneArgument\":"<<c.oneArgument
         <<",\"withFirstArgument\":"<<c.withFirstArgument<<",\"runnerArgument\":"<<c.runnerArgument
         <<",\"booleanResult\":"<<c.booleanResult<<",\"recorded\":"<<c.recorded<<",\"sampleUnavailable\":"<<c.sampleUnavailable<<"}";
    }
    o<<"}}";
    return o.str();
}
}
