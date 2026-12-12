#pragma once
#include "stun_finder_trace.hpp"

namespace standalone::clicker_strike_choice {
using enemy_stun::Id;
using enemy_stun::Stun;
using enemy_stun::Subject;

// The target finder already accepts stunned-remote. Only the final label decision
// lacks that input. Retail still owns the candidate, reach, button and move start.
inline bool NeedsHostStun(unsigned options,bool nativeOrFact,Id stockStrike,Stun host){
    return host==Stun::Active&&!stockStrike&&!nativeOrFact&&(options&0x10)!=0;
}
struct Choice {
    Subject subject{};
    Id tick{},frame{},origin{},revision{},grab{},stockStrike{},strike{};
    unsigned options{};
    Stun host{Stun::Unknown};
    bool nativeOrFact{},sameCandidate{};
    bool SameDecision(const Choice& o)const{
        return subject==o.subject&&origin==o.origin&&revision==o.revision&&grab==o.grab&&stockStrike==o.stockStrike&&
            strike==o.strike&&options==o.options&&host==o.host&&nativeOrFact==o.nativeOrFact&&sameCandidate==o.sameCandidate;
    }
};
struct Candidate {
    Id scope{},controller{},tick{},frame{},actor{};
    unsigned generation{},options{};
    bool hadHandle{};
    stun_finder::Pass finder{};
};
struct UnboundReadback {
    Subject subject{};
    Id tick{};
    native_join::Body player{},enemy{};
    bool measured{};
};
struct Event {
    Choice choice{};
    Id tick{},frame{};
    const char* kind{};
    bool measured{};
    std::optional<Candidate> candidate{};
    std::optional<UnboundReadback> readback{};
    std::optional<stun_finder::Press> unbound{};
};
// A physical finder may run while the shooter never presses melee. Keep its
// consecutive sampled frames so the two seats can be compared on a wound.
struct FinderResult {
    Id scope{},controller{},actor{},queryActor{};
    unsigned generation{},options{},queryGeneration{};
    stun_finder::EarlyExit early{};
    bool handle{};
    stun_finder::LookupDetail lookup{};
    unsigned queryHandleGeneration{};
    bool operator==(const FinderResult&)const=default;
};
struct FinderSpan {
    FinderResult result{};
    Id firstTick{},lastTick{},firstFrame{},lastFrame{};
};
class Journal {
    std::mutex lock_;
    std::array<Event,128> rows_{};
    Choice latest_{};
    Candidate candidate_{};
    std::array<FinderSpan,128> finderSpans_{};
    Id finderTotal_{};
    Id total_{},added_{},noOption_{},differentCandidate_{},unmeasuredPresses_{};
    void Put(const Choice& c,Id tick,Id frame,const char* kind,bool measured){
        rows_[total_++%rows_.size()]={c,tick,frame,kind,measured};
    }
public:
    void Target(const Candidate& c){
        std::lock_guard guard(lock_);candidate_=c;
        if(!c.frame||!c.controller||c.finder.controller!=c.controller)return;
        const FinderResult result{c.scope,c.controller,c.actor,c.finder.queryActor.id,c.generation,
            c.options,c.finder.queryActor.handle.generation,c.finder.early,c.hadHandle,c.finder.lookup,c.finder.queryHandleGeneration};
        if(finderTotal_){
            auto& last=finderSpans_[(finderTotal_-1)%finderSpans_.size()];
            if(last.result==result&&c.frame>=last.lastFrame&&c.frame-last.lastFrame<=1&&
               c.tick>=last.lastTick&&c.tick-last.lastTick<=100){
                last.lastTick=c.tick;last.lastFrame=c.frame;return;
            }
        }
        finderSpans_[finderTotal_++%finderSpans_.size()]={result,c.tick,c.tick,c.frame,c.frame};
    }
    void Observe(const Choice& c){
        std::lock_guard guard(lock_);
        if(c.strike!=c.stockStrike)++added_;
        if(c.host==Stun::Active&&!(c.options&0x10))++noOption_;
        if(c.host==Stun::Active&&!c.sameCandidate)++differentCandidate_;
        if(!c.SameDecision(latest_)||c.tick<latest_.tick||c.tick-latest_.tick>100)
            Put(c,c.tick,c.frame,"retail labels",true);
        latest_=c;
    }
    void Press(const Subject& who,Id scope,Id controller,Id tick,Id frame,bool contextual,std::optional<UnboundReadback> readback={},
               std::optional<stun_finder::Press> unbound={}){
        std::lock_guard guard(lock_);
        const bool measured=latest_.subject==who&&latest_.frame&&frame>=latest_.frame&&frame-latest_.frame<=1&&
            tick>=latest_.tick&&tick-latest_.tick<=100;
        if(!measured)++unmeasuredPresses_;
        Choice c=measured?latest_:Choice{};c.subject=who;
        Put(c,tick,frame,contextual?"contextual input":"mapped press",measured);
        rows_[(total_-1)%rows_.size()].readback=readback;
        rows_[(total_-1)%rows_.size()].unbound=std::move(unbound);
        if(candidate_.scope==scope&&candidate_.controller==controller&&candidate_.frame&&frame>=candidate_.frame&&
           frame-candidate_.frame<=1&&tick>=candidate_.tick&&tick-candidate_.tick<=100)
            rows_[(total_-1)%rows_.size()].candidate=candidate_;
    }
    std::string Json(){
        decltype(finderSpans_) spans{};Id spanTotal{};
        std::array<Event,128> rows{};Id total{},added{},noOption{},different{},unmeasured{};
        {
            std::lock_guard guard(lock_);
            spans=finderSpans_;spanTotal=finderTotal_;
            rows=rows_;total=total_;added=added_;noOption=noOption_;different=differentCandidate_;unmeasured=unmeasuredPresses_;
        }
        std::ostringstream out;
        out<<"{\"hostStunAddedStrikeLabels\":"<<added<<",\"hostStunnedWithoutStrikeOption\":"<<noOption
           <<",\"hostStunnedCandidateMismatch\":"<<different<<",\"inputsWithoutRecentLabels\":"<<unmeasured<<",\"total\":"<<total<<",\"history\":[";
        const Id first=total>rows.size()?total-rows.size():0;
        for(Id i=first;i<total;++i){
            const auto& e=rows[i%rows.size()];const auto& c=e.choice;const auto& s=c.subject;
            if(i!=first)out<<',';
            out<<"{\"event\":\""<<e.kind<<"\",\"tick\":"<<e.tick<<",\"frame\":"<<e.frame<<",\"hostBoot\":"<<s.hostBoot
               <<",\"guestBoot\":"<<s.guestBoot<<",\"run\":"<<s.run<<",\"encounter\":"<<s.encounter
               <<",\"spawner\":"<<s.target.spawner<<",\"occurrence\":"<<s.target.ordinal<<",\"hostId\":"<<s.target.hostId
               <<",\"guestId\":"<<s.target.guestId<<",\"generation\":"<<s.generation<<",\"labelsMeasured\":"<<e.measured;
            if(e.measured)out<<",\"labelTick\":"<<c.tick<<",\"labelFrame\":"<<c.frame<<",\"ownerStun\":\""
                <<(c.host==Stun::Active?"active":c.host==Stun::Clear?"clear":"unknown")<<"\",\"origin\":"<<c.origin
                <<",\"revision\":"<<c.revision<<",\"optionBits\":"<<c.options<<",\"nativeOrFact\":"<<c.nativeOrFact
                <<",\"selectedCandidateMatches\":"<<c.sameCandidate<<",\"grabLabel\":"<<c.grab
                <<",\"stockStrikeLabel\":"<<c.stockStrike<<",\"strikeLabel\":"<<c.strike;
            if(e.candidate){
                const auto& v=*e.candidate;
                out<<",\"candidateTick\":"<<v.tick<<",\"candidateFrame\":"<<v.frame<<",\"candidateId\":"<<v.actor
                   <<",\"candidateHadHandle\":"<<v.hadHandle<<",\"candidateGeneration\":"<<v.generation<<",\"candidateOptions\":"<<v.options;
                if(v.controller&&v.finder.controller==v.controller)stun_finder::WritePass(out,v.finder);
            }
            if(e.readback){
                const auto& r=*e.readback;const auto& t=r.subject.target;
                out<<",\"lastGuestStunReadback\":{\"tick\":"<<r.tick<<",\"spawner\":"<<t.spawner<<",\"occurrence\":"<<t.ordinal
                   <<",\"hostId\":"<<t.hostId<<",\"guestId\":"<<t.guestId<<",\"generation\":"<<r.subject.generation
                   <<",\"pressRootsMeasured\":"<<r.measured;
                if(r.measured){
                    const auto pose=[&](const native_join::Body& body){
                        out<<'[';for(unsigned j=0;j<body.v.size();++j)out<<(j?",":"")<<body.v[j];out<<']';
                    };
                    out<<",\"physicalRoot\":";pose(r.player);out<<",\"enemyRoot\":";pose(r.enemy);
                }
                out<<'}';
            }
            if(e.unbound)stun_finder::WritePress(out,*e.unbound);
            out<<'}';
        }
        out<<"],\"physicalFinderSpanTotal\":"<<spanTotal<<",\"physicalFinderSpans\":[";
        const Id start=spanTotal>spans.size()?spanTotal-spans.size():0;
        for(Id i=start;i<spanTotal;++i){
            const auto& s=spans[i%spans.size()];const auto& v=s.result;
            if(i!=start)out<<',';
            out<<"{\"scope\":"<<v.scope<<",\"firstFrame\":"<<s.firstFrame<<",\"lastFrame\":"<<s.lastFrame
               <<",\"firstTick\":"<<s.firstTick<<",\"lastTick\":"<<s.lastTick<<",\"actor\":"<<v.actor
               <<",\"generation\":"<<v.generation<<",\"hadHandle\":"<<v.handle<<",\"options\":"<<v.options
               <<",\"earlyExit\":\""<<stun_finder::EarlyNames[static_cast<unsigned>(v.early)]
               <<"\",\"lookupDetail\":\""<<stun_finder::LookupNames[static_cast<unsigned>(v.lookup)]
               <<"\",\"queryHandleGeneration\":"<<v.queryHandleGeneration<<",\"queryActor\":"<<v.queryActor<<",\"queryGeneration\":"<<v.queryGeneration<<'}';
        }
        return out.str()+"]}";
    }
};
inline Journal journal;
}
