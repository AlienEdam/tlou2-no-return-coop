#pragma once
#include <memory>
#include "partner_clip_details.hpp"
#include "hit_types.hpp"
#include "native_melee_action.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <sstream>
#include <vector>

namespace standalone::finisher_presentation {
using Id=std::uint64_t;
inline std::atomic<bool> stageFirst{},ownsDeath{},noEmptyPose{};
struct Key {
    hits::Scope scope{};hits::Target target{};unsigned book{},generation{};
    bool operator==(const Key&)const=default;
};
struct Clip {
    Id action{},slot{},move{},clip{},started{},length{};unsigned generation{};Id component{},body{};
    victim_roots::Lineage lineage{};
    Id definition{},partnerSlot{},partnerClip{};unsigned partnerGeneration{};
    bool SameStage(const victim_roots::Action& live)const{
        return live.instance&&live.generation&&live.name==move&&lineage.Valid()&&live.lineage==lineage;
    }
    bool operator==(const Clip&)const=default;
};
enum class BindingRoute {None,Allocation,Lineage};
inline const char* BindingName(BindingRoute route){
    switch(route){
        case BindingRoute::Allocation:return "allocation";
        case BindingRoute::Lineage:return "lineage";
        default:return "none";
    }
}
inline constexpr Id RetiredMarkerCapMs=10000;
struct Entry {
    Key key{};Id episode{},wire{},move{},arrival{},decision{},firstSettlement{},delay{},hit{},hold{},duration{};
    Clip clip{};const char* refusal{};const char* fallback{};
    bool transition{},accepted{},afterDebit{},beforeSettlement{},issued{},nativeZero{},expired{};
    Id bindingStarted{},lethalMarker{},lethalStep{},debitTick{},failedTick{},drawnClip{};float deathPhase{-1};
    Id displacedByMove{};unsigned displacedByGeneration{};
    const char* check{};bool debitZero{},reactionCommitted{},retiredMarkerCapExpired{};BindingRoute bindingRoute{};
};
inline bool Melee(hits::BlowCause cause){return cause==hits::BlowCause::Melee||cause==hits::BlowCause::Finisher;}
enum class ShownBy : unsigned { None, SignedRole, StreamLayer, StreamProgram, StreamCore };
inline bool StreamLayerShown(Id expected,Id sampled,float phase,Id sampleTick,Id tick){
    return expected&&expected==sampled&&phase>=0.f&&phase<=1.f&&tick&&sampleTick==tick;
}
inline bool (*visibleVictim)(std::uintptr_t){};
struct ShownKill {Key key{};Id tick{};ShownBy source{};};
struct Settlement {
    Key key{};Id hit{},wire{},first{},last{};
    hits::BlowCause cause{};bool stock{},transition{};
    ShownBy quietSource{};
    Id firstCorpseClip{},firstCorpseFrame{},nextCorpseClip{},nextCorpseFrame{};
};
class Ledger {
    std::mutex lock_;
    std::array<Entry,1024> entries_{};
    std::array<Settlement,256> settlements_{};
    unsigned nextSettlement_{};
    std::array<ShownKill,128> shown_{};
    std::array<Key,128> stockClaims_{};

    Entry* Find(const hits::Scope& scope,Id wire){
        auto& e=entries_[wire%entries_.size()];
        return wire&&e.wire==wire&&e.key.scope==scope?&e:nullptr;
    }
public:
    // The roster slot bounds storage. A released controller or expired packet
    // cannot erase a completed presentation on the same encounter life.
    void Presented(unsigned slot,Key key,Id tick,ShownBy source){
        if(slot>=shown_.size()||!key.scope||!key.target||!key.book||!key.generation||
           !tick||source==ShownBy::None)return;
        std::lock_guard guard(lock_);
        if(stockClaims_[slot]==key||shown_[slot].key==key)return;
        if(tick>=shown_[slot].tick)shown_[slot]={key,tick,source};
    }
    ShownBy Shown(unsigned slot,Key key){
        std::lock_guard guard(lock_);
        return slot<shown_.size()&&shown_[slot].key==key?shown_[slot].source:ShownBy::None;
    }
    void Track(Key key,Id hit,Id wire,hits::BlowCause cause,Id now,bool stock=false){
        if(!key.scope||!key.target||!key.book||!key.generation)return;
        std::lock_guard g(lock_);Settlement* found=nullptr;
        for(auto& s:settlements_)if(s.key==key){found=&s;break;}
        if(!found){found=&settlements_[nextSettlement_++%settlements_.size()];*found={key};found->first=now;}
        found->last=now;if(hit)found->hit=hit;if(wire)found->wire=wire;
        if(cause!=hits::BlowCause::Unknown)found->cause=cause;found->stock|=stock;
    }
    ShownBy ForHostKill(unsigned slot,Key key,hits::BlowCause cause,bool hostDeath){
        if(!hostDeath||!Melee(cause))return ShownBy::None;
        return Shown(slot,key);
    }
    template<class Claim> bool ClaimUnshown(unsigned slot,Key key,Claim claim){
        std::lock_guard guard(lock_);
        if(slot>=shown_.size()||!key.scope||!key.target||!key.book||!key.generation||
           stockClaims_[slot]==key||(shown_[slot].key==key&&shown_[slot].source!=ShownBy::None))return false;
        if(!claim())return false;
        stockClaims_[slot]=key;return true;
    }
    void QuietSettlement(Key key,ShownBy source){
        std::lock_guard guard(lock_);
        for(auto& s:settlements_)if(s.key==key){s.quietSource=source;break;}
    }
    void Receipt(Key key,Id episode,Id wire,Id move,Id arrival){
        if(!key.scope||!key.target||!key.book||!key.generation||!arrival||!wire)return;
        std::lock_guard g(lock_);if(Find(key.scope,wire))return;
        entries_[wire%entries_.size()]={key,episode,wire,move,arrival};
    }
    bool Pending(Key key,Id wire,Id now,bool settlement){
        std::lock_guard g(lock_);auto* e=Find(key.scope,wire);
        if(!e||e->key!=key)return false;
        if(settlement&&!e->firstSettlement)e->firstSettlement=now;
        if(!e->decision&&now>=e->arrival&&now-e->arrival<=500)return true;
        if(settlement&&!e->decision){e->decision=now;e->expired=true;e->refusal="original stage deadline expired";}
        return false;
    }
    // A plain measured debit can arrive between a paired stage and its first
    // script decision. Only an already received stage on this life may go first.
    bool BeforeMeasuredDebit(Key key,Id wire,Id received,Id now){
        std::lock_guard guard(lock_);
        const auto* stage=Find(key.scope,wire);
        return stage&&stage->key==key&&!stage->decision&&stage->arrival<=received&&
               received<=now&&now-stage->arrival<=500;
    }
    void Inherit(hits::Scope scope,Id wire,Id arrival){
        std::lock_guard g(lock_);auto* e=Find(scope,wire);
        if(e&&arrival&&arrival<e->arrival)e->arrival=arrival;
    }
    void Decide(hits::Scope scope,Id wire,Id now,bool accepted,const char* reason,bool debit=false){
        std::lock_guard g(lock_);auto* e=Find(scope,wire);if(!e||e->decision)return;
        e->decision=now;e->accepted=accepted;e->afterDebit=accepted&&debit;e->refusal=accepted?nullptr:reason;
    }
    void SettledStage(Key key,Id wire,Id now,Id hit=0){
        std::lock_guard g(lock_);auto* e=Find(key.scope,wire);if(!e||e->key!=key||e->beforeSettlement)return;
        if(hit&&(!ownsDeath||!e->hit))e->hit=hit;
        e->beforeSettlement=!e->expired&&e->decision&&e->decision<=now;
        if(e->firstSettlement&&now>=e->firstSettlement)e->delay=now-e->firstSettlement;
    }
    void Started(Key key,Id episode,Id wire,Id move,Clip clip,BindingRoute route=BindingRoute::Allocation){
        if(route==BindingRoute::None||!clip.action||!clip.generation||!clip.slot||!clip.clip||!clip.length||!clip.started)return;
        std::lock_guard g(lock_);auto& e=entries_[wire%entries_.size()];
        if(e.wire!=wire||e.key!=key)e={key,episode,wire,move,clip.started};
        if(e.clip.action||e.episode!=episode||e.move!=move)return;
        for(const auto& prior:entries_)if(prior.key==key&&prior.episode==episode&&prior.clip.action==clip.action&&
           prior.clip.generation==clip.generation&&prior.clip.slot==clip.slot&&prior.clip.clip==clip.clip&&prior.clip.started)
            clip.started=(std::min)(clip.started,prior.clip.started);
        e.clip=clip;e.bindingRoute=route;
    }
    bool RelocatedClip(Entry& expected,Id body,Id component){
        std::lock_guard g(lock_);auto* e=Find(expected.key.scope,expected.wire);
        if(!e||e->key!=expected.key||e->clip!=expected.clip||e->fallback||e->issued||
           e->transition||e->nativeZero||e->debitTick||!body||!component)return false;
        e->clip.body=body;e->clip.component=component;expected=*e;
        return true;
    }
    Entry Playing(Key key,Id wire){
        std::lock_guard g(lock_);Entry best{};
        for(const auto& e:entries_)if(e.key==key&&e.clip.action&&(!wire||wire==e.wire)&&e.wire>best.wire)best=e;
        return best;
    }
    void AwaitVictim(Key key,Id episode,Id wire,Id move,Id now){
        Receipt(key,episode,wire,move,now);
        std::lock_guard g(lock_);auto* e=Find(key.scope,wire);
        if(e&&e->key==key&&!e->bindingStarted&&!e->clip.action&&!e->refusal)e->bindingStarted=now;
    }
    void LostVictim(Key key,Id wire,Id now,const char* reason){
        std::lock_guard g(lock_);auto* e=Find(key.scope,wire);
        if(e&&e->key==key&&e->bindingStarted&&!e->clip.action&&!e->fallback){
            e->fallback=e->check=reason;e->failedTick=now;
        }
    }
    bool AwaitingPublication(const Entry& e,Id hit,Id now){
        if(!e.bindingStarted||e.clip.action||e.fallback||e.refusal||!hit)return false;
        if(now>=e.bindingStarted&&now-e.bindingStarted<=500)return HoldPublication(e,hit);
        LostVictim(e.key,e.wire,now,"signed victim controller did not publish");
        return false;
    }
private:
    bool HoldPublication(const Entry& expected,Id hit){
        std::lock_guard g(lock_);auto* e=Find(expected.key.scope,expected.wire);
        if(!e||e->key!=expected.key||e->clip.action||e->fallback||e->refusal||(e->hit&&hit!=e->hit))return false;
        e->hit=hit;return true;
    }
public:
    Entry ForDeath(Key key,Id wire,hits::BlowCause cause){
        if(!Melee(cause))return {};
        std::lock_guard g(lock_);Entry latest{};
        for(const auto& e:entries_)if(e.key==key&&(!wire||wire==e.wire)&&e.wire>latest.wire&&
            (e.clip.action||e.bindingStarted||e.refusal))latest=e;
        return latest;
    }
    bool Hold(const Entry& expected,Id hit,Id now,bool zero,const char* interrupted,bool capExpired=false){
        std::lock_guard g(lock_);auto* e=Find(expected.key.scope,expected.wire);
        if(!e||e->key!=expected.key||e->clip!=expected.clip||e->issued||e->fallback||(hit&&e->hit&&e->hit!=hit))return false;
        if(hit)e->hit=hit;
        if(zero){e->nativeZero=true;if(e->hold)e->duration=now-e->hold;return true;}
        if(!interrupted&&(now<e->clip.started||now-e->clip.started>=e->clip.length+250))interrupted="clip deadline";
        if(interrupted){e->retiredMarkerCapExpired=capExpired;e->fallback=interrupted;if(e->hold)e->duration=now-e->hold;return false;}
        if(!e->hold)e->hold=now;e->duration=now-e->hold;return true;
    }
    void LethalStep(const Entry& expected,Id now,bool nestedDebit=true){
        std::lock_guard g(lock_);auto* e=Find(expected.key.scope,expected.wire);
        if(!e||e->key!=expected.key||e->clip!=expected.clip||e->fallback)return;
        if(!e->lethalMarker)e->lethalMarker=now;
        if(nestedDebit&&!e->lethalStep)e->lethalStep=now;
    }
    bool RetiredMarkerCurrent(const Entry& expected,Id signedWire,Id hit){
        std::lock_guard g(lock_);const auto* e=Find(expected.key.scope,expected.wire);
        return hit&&e&&e->key==expected.key&&e->clip==expected.clip&&e->bindingRoute!=BindingRoute::None&&
            e->lethalMarker&&e->lethalMarker==expected.lethalMarker&&!e->nativeZero&&!e->transition&&
            !e->fallback&&!e->debitTick&&!e->issued&&
            (!e->hit||e->hit==hit)&&(signedWire?signedWire==e->wire:e->hit==hit);
    }
    bool HeldDeathCurrent(const Entry& expected,Id hit){
        std::lock_guard g(lock_);
        const auto* e=Find(expected.key.scope,expected.wire);
        if(!hit||!e||e->key!=expected.key||e->clip!=expected.clip||e->hit!=hit||!e->hold||
           e->issued||e->nativeZero||e->transition||e->fallback||e->debitTick)return false;
        return std::none_of(entries_.begin(),entries_.end(),[&](const Entry& next){
            return next.key==expected.key&&next.wire>expected.wire;
        });
    }
    void Displaced(const Entry& expected,const victim_roots::Action& live){
        std::lock_guard guard(lock_);auto* e=Find(expected.key.scope,expected.wire);
        if(e&&e->key==expected.key&&e->clip==expected.clip&&!e->displacedByGeneration){
            e->displacedByMove=live.name;e->displacedByGeneration=live.generation;
        }
    }
    void Checked(const Entry& expected,const char* why,Id now){
        if(!why)return;
        std::lock_guard g(lock_);auto* e=Find(expected.key.scope,expected.wire);
        if(e&&e->key==expected.key&&e->clip==expected.clip&&!e->check){e->check=why;e->failedTick=now;}
    }
    void Debit(const Entry& expected,Id hit,Id now,float phase,bool zero){
        std::lock_guard g(lock_);auto* e=Find(expected.key.scope,expected.wire);
        if(!e||e->key!=expected.key||e->clip!=expected.clip)return;
        if(e->hold&&now>=e->hold)e->duration=now-e->hold;
        e->hit=hit;e->debitTick=now;e->deathPhase=phase;e->debitZero=zero;
        if(!zero)e->fallback="stock health debit did not confirm zero";
    }
    bool DeadClip(Key key,Id clip,Id frame=0){
        if(!clip)return false;
        std::unique_lock g(lock_,std::try_to_lock);if(!g)return false;
        for(auto& s:settlements_)if(s.key==key&&Melee(s.cause)){
            if(!s.firstCorpseClip){s.firstCorpseClip=clip;s.firstCorpseFrame=frame;}
            else if(!s.nextCorpseClip&&s.firstCorpseClip!=clip){s.nextCorpseClip=clip;s.nextCorpseFrame=frame;}
            break;
        }
        for(auto& e:entries_)if(e.key==key&&(e.debitTick||e.issued||e.nativeZero)&&
           (!e.drawnClip||e.drawnClip==e.clip.clip))e.drawnClip=clip;
        return true;
    }
    Entry ReactionWatch(Id component,Id slot,unsigned generation,Id now,hits::Scope scope){
        std::lock_guard g(lock_);
        Entry best{};
        for(const auto& e:entries_)if(e.key.scope==scope&&e.clip.component==component&&e.clip.slot==slot&&
           e.key.generation==generation&&e.wire>best.wire&&e.hit&&now>=e.clip.started&&now-e.clip.started<=e.clip.length+4000)
            best=e;
        return best;
    }
    void Reaction(const Entry& expected){
        std::lock_guard g(lock_);
        auto* e=Find(expected.key.scope,expected.wire);
        if(e&&e->key==expected.key&&e->clip==expected.clip)e->reactionCommitted=true;
    }
    void Issued(Key key,Id wire){
        std::lock_guard g(lock_);auto* e=Find(key.scope,wire);if(e&&e->key==key&&(e->fallback||e->refusal))e->issued=true;
    }
    void Transition(hits::Scope scope,const hits::Target& target,unsigned book,unsigned gen,Id now){
        std::lock_guard g(lock_);
        for(auto& s:settlements_)if(s.key==Key{scope,target,book,gen})s.transition=true;
        for(auto& e:entries_)if(e.key.scope==scope&&e.key.target==target&&e.key.book==book&&e.key.generation==gen&&(e.hit||e.hold)){
            e.transition=true;if(e.hold&&!e.duration)e.duration=now-e.hold;
        }
    }
    Entry ForComponent(Id component,hits::Scope scope,Id now){
        std::lock_guard g(lock_);Entry found{};
        for(const auto& e:entries_)if(e.key.scope==scope&&e.clip.component==component&&!e.fallback&&!e.issued&&
           e.clip.action&&now>=e.clip.started&&now-e.clip.started<=e.clip.length+250&&e.wire>found.wire)found=e;
        return found;
    }
    void EndScope(hits::Scope scope,Id now){
        std::lock_guard g(lock_);
        for(auto& e:entries_)if(e.key.scope==scope&&(e.clip.action||e.bindingStarted)&&!e.nativeZero&&!e.debitZero&&!e.fallback&&!e.issued){
            e.fallback="encounter or connection ended";if(e.hold)e.duration=now-e.hold;
        }
    }
    std::string Json(){
        std::ostringstream out;std::vector<Id> delays;unsigned before{},after{},refused{},markerCaps{};bool comma=false;
        out<<"{\"FinisherStageFirst\":"<<stageFirst.load()<<",\"FinisherOwnsDeath\":"<<ownsDeath.load()
           <<",\"PartnerNoEmptyPose\":"<<noEmptyPose.load()<<",\"kills\":[";
        struct Snapshot {
            decltype(entries_) entries;
            decltype(settlements_) settlements;
        };
        auto snapshot=std::make_unique<Snapshot>();
        {
            std::lock_guard g(lock_);
            snapshot->entries=entries_;
            snapshot->settlements=settlements_;
        }
        const auto counters=[&](const Entry& e,bool stock,const char* reason){
                out<<",\"failedCheck\":\""<<(e.check?e.check:(reason?reason:""))<<"\",\"failedCheckTick\":"<<e.failedTick
                   <<",\"bindingRoute\":\""<<BindingName(e.bindingRoute)<<"\",\"retiredMarkerCapExpired\":"<<(e.retiredMarkerCapExpired?"true":"false")
                   <<",\"expectedVictimMove\":"<<e.clip.move<<",\"replacementMove\":"<<e.displacedByMove
                    <<",\"replacementGeneration\":"<<e.displacedByGeneration<<",\"victimClipLengthMs\":"<<e.clip.length
                   <<",\"copiedLethalMarkerTick\":"<<e.lethalMarker<<",\"stockLethalStepSeen\":"<<bool(e.lethalStep)<<",\"stockLethalStepTick\":"<<e.lethalStep
                   <<",\"deathMechanism\":\""<<(e.debitZero?"signed finisher health debit":stock?"fallback attack":
                       e.nativeZero?"observed native zero":e.debitTick?"unconfirmed health debit":"unobserved")<<"\""
                   <<",\"healthDebitTick\":"<<e.debitTick<<",\"deathPhase\":";
                if(e.deathPhase>=0)out<<e.deathPhase;else out<<"null";
                out<<",\"laterReactionCommitted\":"<<(e.reactionCommitted?"true":"null")
                   <<",\"postDeathDrawClip\":"<<e.drawnClip
                   <<",\"differentPostDeathClipObserved\":"<<(e.drawnClip?(e.drawnClip!=e.clip.clip?"true":"false"):"null");
        };
        for(const auto& e:snapshot->entries)if(e.wire&&(e.hit||e.firstSettlement||e.beforeSettlement)){
            before+=e.beforeSettlement;after+=e.afterDebit;refused+=e.refusal!=nullptr;markerCaps+=e.retiredMarkerCapExpired;
            if(e.firstSettlement&&e.beforeSettlement)delays.push_back(e.delay);
            if(comma)out<<',';comma=true;
            out<<"{\"run\":"<<e.key.scope.run<<",\"encounter\":"<<e.key.scope.encounter<<",\"hostBoot\":"<<e.key.scope.hostBoot
              <<",\"guestBoot\":"<<e.key.scope.guestBoot<<",\"hostId\":"<<e.key.target.hostId<<",\"guestId\":"<<e.key.target.guestId
              <<",\"book\":"<<e.key.book<<",\"generation\":"<<e.key.generation<<",\"episode\":"<<e.episode<<",\"wire\":"<<e.wire
              <<",\"hit\":"<<e.hit<<",\"refusal\":\""<<(e.refusal?e.refusal:"")<<"\",\"held\":"<<(e.hold!=0)
              <<",\"rosterTransition\":"<<e.transition<<",\"nativeZero\":"<<e.nativeZero<<",\"fallbackIssued\":"<<e.issued<<",\"reason\":\""<<(e.fallback?e.fallback:"")
              <<"\",\"holdMs\":"<<e.duration<<",\"delayMs\":"<<e.delay;
            if(ownsDeath){
                out<<",\"stageStartTick\":"<<e.clip.started;
                counters(e,e.issued,e.refusal);
            }
            out<<'}';
        }
        out<<"],\"settlements\":[";comma=false;
        for(const auto& s:snapshot->settlements)if(s.first){
            if(comma)out<<',';comma=true;
            const auto& entry=snapshot->entries[s.wire%snapshot->entries.size()];
            const auto* e=s.wire&&entry.wire==s.wire&&entry.key==s.key?&entry:nullptr;
            const char* stage=!e?"absent":e->clip.action?"confirmed playing":e->refusal?"refused":e->accepted?"accepted":"waiting";
            out<<"{\"hostBoot\":"<<s.key.scope.hostBoot<<",\"guestBoot\":"<<s.key.scope.guestBoot
               <<",\"run\":"<<s.key.scope.run<<",\"encounter\":"<<s.key.scope.encounter<<",\"hostId\":"<<s.key.target.hostId
               <<",\"guestId\":"<<s.key.target.guestId<<",\"spawner\":"<<s.key.target.spawner<<",\"occurrence\":"<<s.key.target.occurrence
               <<",\"book\":"<<s.key.book<<",\"generation\":"<<s.key.generation<<",\"hit\":"<<s.hit<<",\"wire\":"<<s.wire
               <<",\"cause\":"<<unsigned(s.cause)<<",\"stage\":\""<<stage<<"\",\"firstSettlementTick\":"<<s.first
               <<",\"stageStartTick\":"<<(e?e->clip.started:0)<<",\"stockIssued\":"<<s.stock<<",\"quietPresentationSource\":"<<unsigned(s.quietSource)
               <<",\"firstCorpseClip\":"<<s.firstCorpseClip<<",\"firstCorpseFrame\":"<<s.firstCorpseFrame
               <<",\"nextCorpseClip\":"<<s.nextCorpseClip<<",\"nextCorpseFrame\":"<<s.nextCorpseFrame
               <<",\"nativeZero\":"<<(e&&e->nativeZero)<<",\"rosterTransition\":"<<s.transition;
            if(ownsDeath&&Melee(s.cause)){
                const Entry missing{};
                counters(e?*e:missing,s.stock,!e?"signed victim stage missing":e->refusal);
            }
            out<<'}';
        }
        std::sort(delays.begin(),delays.end());
        out<<"],\"decidedBeforeSettlement\":"<<before<<",\"acceptedAfterOwnDebit\":"<<after<<",\"refused\":"<<refused
          <<",\"delayP50Ms\":"<<(delays.empty()?0:delays[(delays.size()-1)/2])<<",\"delayMaxMs\":"<<(delays.empty()?0:delays.back());
        if(ownsDeath)out<<",\"retiredMarkerCapExpirations\":"<<markerCaps;
        out<<'}';
        return out.str();
    }
};
inline Ledger ledger;
inline Entry (*watchHitReaction)(Id){};
inline bool SameSample(Id cachedHandle,unsigned cachedGeneration,Id cachedEpoch,Id handle,unsigned generation,Id epoch){
    return handle&&generation&&epoch&&cachedHandle==handle&&cachedGeneration==generation&&cachedEpoch==epoch;
}
enum class Gap {Startup,Refused,Missing,Relocation};
inline std::atomic<Id> gaps[4]{},durationMs[4]{};
struct RefusedStage {Id scope{},episode{},wire{},tick{};};
inline std::atomic<RefusedStage> lastRefused{};
struct GapInterval {Id handle{},began{};unsigned generation{};Gap reason{};};
inline std::mutex gapLock;
inline GapInterval currentGap{};
inline void NextPartnerDraw(Id handle,unsigned generation,Id now){
    std::lock_guard g(gapLock);
    if(currentGap.began&&currentGap.handle==handle&&currentGap.generation==generation&&now>=currentGap.began)
        durationMs[static_cast<unsigned>(currentGap.reason)]+=now-currentGap.began;
    currentGap={};
}
inline void AvoidedGap(Gap reason,Id handle,unsigned generation,Id now){
    std::lock_guard g(gapLock);++gaps[static_cast<unsigned>(reason)];
    currentGap={handle,now,generation,reason};
}
inline std::string Gaps(){
    std::ostringstream out;out<<'{';const char* reasons[]{"startup","refusedStage","missingClip","relocation"};
    for(unsigned i=0;i<4;++i){if(i)out<<',';out<<'"'<<reasons[i]<<"\":{\"draws\":"<<gaps[i]<<",\"durationMs\":"<<durationMs[i]<<'}';}
    out<<'}';return out.str();
}
}
