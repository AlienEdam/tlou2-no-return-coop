#pragma once
#include "runner_contact.hpp"
#include <deque>
#include <mutex>
#include <string_view>
#include <sstream>

namespace standalone::victim_roots {
inline bool ContactStrikeStage(const Move& move){
    return move.episode&&!move.ended&&move.phase.index&&r97_melee::ValidVictimPhase(move)&&
           r97_melee::TimedRunnerSwing(move)&&runner_swing::FollowThroughFor(move.name);
}
#include "runner_binding_journal.inl"
struct OwnerContactDecision {
    Id tick{},scope{},leaf{},parent{},reaction{},follow{},episode{},previousWitnessAt{},physicalHit{};
    unsigned phase{},parentGeneration{};
    Pair pair{};
    const char* gate{};
    Action nativeParent{};
};
inline Id (*currentContactHit)(const OwnerContactDecision&){};
class OwnerContactDecisions {
    std::mutex mutex_;
    std::array<OwnerContactDecision,128> rows_{};
    Id count_{};
public:
    void Add(const OwnerContactDecision& row){
        std::lock_guard lock(mutex_);
        rows_[count_++%rows_.size()]=row;
    }
    std::string Json(){
        decltype(rows_) rows{};Id count{};
        {std::lock_guard lock(mutex_);rows=rows_;count=count_;}
        std::ostringstream out;out<<"[";
        const auto first=count-(std::min)(count,static_cast<Id>(rows.size()));
        for(auto i=first;i<count;++i){
            const auto& r=rows[i%rows.size()];
            if(i!=first)out<<',';
            out<<"{\"serial\":"<<i+1<<",\"tick\":"<<r.tick<<",\"scope\":"<<r.scope<<",\"run\":"<<r.pair.enemy.run
               <<",\"encounter\":"<<r.pair.enemy.encounter<<",\"hostId\":"<<r.pair.peer<<",\"guestId\":"<<r.pair.enemy.id
               <<",\"victimId\":"<<r.pair.defender.id<<",\"episode\":"<<r.episode<<",\"phase\":"<<r.phase
               <<",\"selectedMove\":"<<r.leaf<<",\"parentMove\":"<<r.parent<<",\"parentGeneration\":"<<r.parentGeneration
               <<",\"victimReaction\":"<<r.reaction<<",\"runnerFollowThrough\":"<<r.follow<<",\"gate\":\""<<r.gate<<'"';
            out<<",\"localRunner\":";WriteRunner(out,RunnerOf(r.pair));out<<",\"beforeStockParent\":";WriteStrikeParent(out,r.nativeParent);
            if(r.physicalHit)out<<",\"physicalHit\":"<<r.physicalHit;
            if(r.previousWitnessAt&&r.tick>=r.previousWitnessAt)out<<",\"priorSiblingAgeMs\":"<<r.tick-r.previousWitnessAt;
            out<<'}';
        }
        out<<']';return out.str();
    }
};
inline OwnerContactDecisions ownerContactDecisions;

struct PhysicalContactEvidence {
    const char* gate{};
    Id sampled{},scope{},episode{},stage{},strike{},runner{},victim{},reaction{},follow{};
    Id started{},lastPublished{},strikeBegan{},witnessAt{},reactionAt{},followAt{};
    unsigned phase{},strikeGeneration{},runnerGeneration{},victimGeneration{};
    bool runnerRead{},victimRead{};
    RunnerBinding cachedRunner{},observedRunner{};Action beforeHitParent{};
    const char* firstSelection{};const char* lastSelection{};
    void Write(std::ostream& out)const{
        if(!gate)return;
        out<<",\"ownerContactAtHit\":{\"firstCheck\":\""<<gate<<"\",\"tick\":"<<sampled<<",\"scope\":"<<scope
           <<",\"episode\":"<<episode<<",\"phase\":"<<phase<<",\"signedStage\":"<<stage
           <<",\"boundStrike\":"<<strike<<",\"boundGeneration\":"<<strikeGeneration
           <<",\"runnerRead\":"<<(runnerRead?"true":"false")<<",\"runnerMove\":"<<runner<<",\"runnerGeneration\":"<<runnerGeneration
           <<",\"victimRead\":"<<(victimRead?"true":"false")<<",\"victimMove\":"<<victim<<",\"victimGeneration\":"<<victimGeneration
           <<",\"victimReaction\":"<<reaction<<",\"runnerFollowThrough\":"<<follow;
        out<<",\"cachedStrikeRunner\":";WriteRunner(out,cachedRunner);out<<",\"observedRunner\":";WriteRunner(out,observedRunner);
        out<<",\"beforeHitParent\":";WriteStrikeParent(out,beforeHitParent);
        const auto age=[&](const char* name,Id observed){
            out<<",\""<<name<<"\":";if(observed&&sampled>=observed)out<<sampled-observed;else out<<"null";
        };
        age("episodeAgeMs",started);age("strikeAgeMs",strikeBegan);age("lastPublicationAgeMs",lastPublished);
        age("firstSiblingAgeMs",witnessAt);age("victimReactionAgeMs",reactionAt);age("runnerFollowAgeMs",followAt);out<<'}';
        if(firstSelection)out<<",\"firstOwnerContactSelection\":\""<<firstSelection<<"\",\"lastOwnerContactSelection\":\""<<lastSelection<<'"';
    }
};
}
