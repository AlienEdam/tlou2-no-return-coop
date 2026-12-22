#pragma once
#include "shield_trace.hpp"
#include "signed_stage_rule.hpp"
#include "rendered_stage.hpp"
#include "host_frame_cost.hpp"
#include "prototype_decisions.hpp"
#include "player_melee_names.hpp"
#include <map>
#include <algorithm>
#include <deque>
#include <mutex>
#include <string>

namespace standalone::signed_stage {
class History {
    struct Row {
        Id hostBoot{},guestBoot{},run{},encounter{},wire{},episode{},phase{},move{},hostId{},guestId{},arrival{},tick{};
        Trace trace{};const char* outcome{};const char* reason{};bool hasPlacement{};
    };
    std::mutex lock_;
    std::deque<Row> rows_;
    using Key=std::array<Id,5>;
    std::map<Key,Row*> byWire_;
    std::array<std::map<std::string,Id>,12> flinches_;
    using Stage=std::array<Id,5>;
    std::array<std::deque<Stage>,3> stages_;
    std::array<Id,3> totals_{};
    template<class Move> void Count(Id scope,const Move& m,unsigned lane){
        const Stage key{scope,m.episode,m.phase.index,m.hostId,m.guestId};
        auto& queue=stages_[lane];if(std::find(queue.begin(),queue.end(),key)!=queue.end())return;
        if(queue.size()==512)queue.pop_front();
        queue.push_back(key);++totals_[lane];
    }
    std::map<Key,unsigned> countedFlinches_;
    static std::string Quote(const char* s){return s?"\""+std::string(s)+"\"":"null";}
    static std::string SampleJson(const Trace::Sample& s){
        const auto reading=[](const Reading& r){
            if(!r.valid)return std::string("null");
            return "{\"move\":"+std::to_string(r.move)+",\"attacker\":"+std::to_string(r.attacker)+",\"defender\":"+std::to_string(r.defender)+"}";
        };
        const auto distance=[](float n){return n>=0?std::to_string(n):std::string("null");};
        return "{\"rolesVerified\":"+std::string(s.verified?"true":"false")+
            ",\"partner\":"+reading(s.roles.copy)+",\"infected\":"+reading(s.roles.enemy)+",\"physical\":"+reading(s.roles.local)+
            ",\"partnerActionGeneration\":"+std::to_string(s.playerGeneration)+",\"infectedActionGeneration\":"+std::to_string(s.enemyGeneration)+
            ",\"bodyHorizontalM\":"+distance(s.horizontal)+",\"bodyRiseM\":"+distance(s.rise)+",\"primaryToInfectedM\":"+distance(s.primary)+",\"secondaryToInfectedM\":"+distance(s.secondary)+",\"partnerToInfectedM\":"+distance(s.partnerDistance)+",\"physicalToInfectedM\":"+distance(s.physicalDistance)+"}";
    }
    static std::string ActionJson(const Decision& d){
        return "{\"actor\":\""+std::to_string(d.actor)+"\",\"move\":\""+std::to_string(d.action.move)+
            "\",\"attacker\":\""+std::to_string(d.action.attacker)+"\",\"defender\":\""+std::to_string(d.action.defender)+"\"}";
    }
public:
    template<class Move> void FlinchStage(Id scope,const Move& move,unsigned lane){
        std::lock_guard guard(lock_);Count(scope,move,lane);
    }
    template<class Link,class Move>
    void Put(const Link& link,const Move& m,Id arrival,Id now,const Trace& trace,
             const char* outcome,const char* why){
        host_frame::Timer cost(host_frame::Part::Journal192);
        shield_trace::Message(0,now,m,outcome,why,arrival);
        rendered_stage::journal.Decision(link,m,now,outcome,why);
        std::lock_guard guard(lock_);
        // Transport can expire a queued stage while the script still services an older one.
        const Key key{link.hostBoot,link.joinBoot,link.run,link.encounter,m.serial};
        const auto [found,inserted]=byWire_.try_emplace(key,nullptr);
        if(inserted){
            if(rows_.size()>=256){
                const auto& old=rows_.front();
                const Key expired{old.hostBoot,old.guestBoot,old.run,old.encounter,old.wire};
                countedFlinches_.erase(expired);byWire_.erase(expired);
                rows_.pop_front();
            }
            found->second=&rows_.emplace_back();
        }
        if(prototype_decisions::traceFlinch.load(std::memory_order_relaxed)&&!m.ended&&
           r97_melee::RecordedInfectedReaction(m.name)&&outcome&&
           (std::string_view(outcome)=="started"||std::string_view(outcome)=="preserved"||
            std::string_view(outcome)=="expired"||std::string_view(outcome)=="coalesced"||std::string_view(outcome)=="native-refused")){
            const auto modes=(std::min)(11u,prototype_decisions::bundle.load(std::memory_order_relaxed));
            if(modes>=8&&std::string_view(outcome)=="started")Count(link.hostBoot^link.joinBoot^link.run^link.encounter,m,2);
            if(countedFlinches_.try_emplace(key,modes).second){
                const bool started=std::string_view(outcome)=="started";
                ++flinches_[modes][started?"started":why?why:outcome];
            }
        }
        *found->second={link.hostBoot,link.joinBoot,link.run,link.encounter,m.serial,m.episode,m.phase.index,m.name,
                      m.hostId,m.guestId,arrival,now,trace,outcome,why,m.partnerRelative.has_value()};
    }
    std::string Flinches(){
        std::lock_guard guard(lock_);std::ostringstream out;out<<'[';
        const bool host=prototype_decisions::bundle.load()>=8;
        for(unsigned mode=0;mode<(host?12u:8u);++mode){
            if(mode)out<<',';
            out<<"{\"partnerRoot\":\""<<(mode&1?"owner":"legacy")<<"\",\"pairPlayback\":\""<<(mode&2?"reference":"native")
               <<"\",\"enemyMotion\":\""<<(mode&8?"host":mode&4?"puppet":"local")<<"\"";
            if(host&&mode==prototype_decisions::bundle.load())
                out<<",\"localPhysicalAccepted\":"<<totals_[0]<<",\"peerWireArrived\":"<<totals_[1]<<",\"peerNativeStarted\":"<<totals_[2];
            out<<",\"decisions\":{";
            bool comma=false;for(const auto& [why,n]:flinches_[mode]){
                if(comma)out<<',';comma=true;out<<'"'<<why<<"\":"<<n;
            }
            out<<"}}";
        }
        out<<']';return out.str();
    }
    std::string Json(){
        decltype(rows_) snapshot;
        {std::lock_guard guard(lock_);snapshot=rows_;}
        std::string out="[";
        for(const auto& r:snapshot){
            if(out.size()>1)out+=",";
            const auto& t=r.trace;
            out+="{\"hostBoot\":"+std::to_string(r.hostBoot)+",\"guestBoot\":"+std::to_string(r.guestBoot)+
                ",\"run\":"+std::to_string(r.run)+",\"encounter\":"+std::to_string(r.encounter)+
                ",\"episode\":"+std::to_string(r.episode)+",\"phase\":"+std::to_string(r.phase)+
                ",\"wireSerial\":"+std::to_string(r.wire)+",\"move\":\""+std::to_string(r.move)+
                "\",\"hostId\":\""+std::to_string(r.hostId)+"\",\"guestId\":\""+std::to_string(r.guestId)+
                "\",\"arrival\":"+std::to_string(r.arrival)+",\"tick\":"+std::to_string(r.tick)+
                ",\"branch\":"+Quote(r.outcome)+",\"reason\":"+Quote(r.reason)+
                ",\"startCase\":"+Quote(Start(t.last.branch)?Name(t.last.branch):nullptr);
            const auto& a=t.admission;
            if(a.firstWait||a.firstSolo||a.firstReady||a.script){
                const auto tick=[](Id n){return n?std::to_string(n):std::string("null");};
                out+=",\"admission\":{\"firstWaitTick\":"+tick(a.firstWait)+
                    ",\"firstReason\":"+Quote(a.firstWait?a.blocker.reason:nullptr)+
                    ",\"firstBlocker\":"+(a.firstWait&&a.blocker.actor?ActionJson(a.blocker):"null")+
                    ",\"predecessorWire\":"+tick(a.predecessor)+",\"priorPlayedWire\":"+tick(a.priorPlayed)+
                    ",\"releaseTick\":"+tick(a.released)+",\"firstReadyTick\":"+tick(a.firstReady)+
                    ",\"soloReachTick\":"+tick(a.firstSolo)+",\"scriptTick\":"+tick(a.script)+
                    ",\"constructorTick\":"+tick(a.constructor)+",\"returnedTick\":"+tick(a.returned)+"}";
            }
            if(t.route){
                out+=",\"bystanderPlayerAttacks\":"+std::to_string(t.attackMode)+",\"playerRole\":"+
                     (t.playerRole>=0?std::to_string(t.playerRole):"null")+",\"infectedRole\":"+
                     (t.playerRole>=0?std::to_string(1-t.playerRole):"null")+",\"route\":"+Quote(t.route)+
                     ",\"writer\":"+Quote(t.writer?t.writer:"no confirmed stage writer");
            }
            if(t.orderChecked){
                out+=",\"receivedPredecessorSerial\":"+std::to_string(t.receivedPredecessorSerial)+
                     ",\"lastReceivedSerial\":"+std::to_string(t.lastReceivedSerial)+
                     ",\"lastPlayedSerial\":"+std::to_string(t.lastPlayedSerial);
            }
            if(r.hasPlacement){
                const auto& p=t.placement;
                const auto measured=[](float value){return value<0?std::string("null"):std::to_string(value);};
                out+=",\"partnerBodyPlacement\":{\"outcome\":"+Quote(p.outcome)+",\"correctionMetres\":"+measured(p.metres)+
                     ",\"correctionDegrees\":"+measured(p.degrees)+
                     ",\"ownerErrorMetres\":"+measured(p.ownerMetres)+",\"ownerErrorDegrees\":"+measured(p.ownerDegrees)+
                     ",\"relativeErrorMetres\":"+measured(p.relativeMetres)+",\"relativeErrorDegrees\":"+measured(p.relativeDegrees)+
                     ",\"targetOwnerMetres\":"+measured(p.targetOwnerMetres)+",\"targetOwnerDegrees\":"+measured(p.targetOwnerDegrees)+
                     ",\"ownerSourceUs\":"+std::to_string(p.ownerSourceUs)+",\"comparisonTickMs\":"+std::to_string(p.comparisonTickMs);
                if(const auto& f=p.firstMismatch)
                    out+=",\"firstMismatch\":{\"reason\":\"infected-side mismatch\",\"ownerSourceUs\":"+std::to_string(f->sourceUs)+
                         ",\"ownerErrorMetres\":"+measured(f->ownerMetres)+",\"ownerErrorDegrees\":"+measured(f->ownerDegrees)+
                         ",\"relativeErrorMetres\":"+measured(f->relativeMetres)+",\"relativeErrorDegrees\":"+measured(f->relativeDegrees)+"}";
                out+="}";
            }
            if(t.predicate){
                out+=",\"failedPredicate\":"+Quote(t.predicate)+",\"expectedBody\":"+std::to_string(t.expectedBody)+
                    ",\"resolvedBody\":"+std::to_string(t.resolvedBody)+",\"expectedGeneration\":"+std::to_string(t.expectedGeneration)+
                    ",\"resolvedGeneration\":"+std::to_string(t.resolvedGeneration)+",\"priorEpisode\":"+std::to_string(t.previousEpisode)+
                    ",\"priorPhase\":"+std::to_string(t.previousIndex)+",\"priorSerial\":"+std::to_string(t.previousSerial)+
                    ",\"priorMove\":"+std::to_string(t.previousMove)+",\"skippedEpisode\":"+std::to_string(t.skippedEpisode)+
                    ",\"skippedPhase\":"+std::to_string(t.skippedIndex)+",\"skippedSerial\":"+std::to_string(t.skippedSerial);
            }
            if(!t.holds.empty()||((a.firstWait||a.firstSolo||t.last.physicalRole)&&t.sampled)){
                out+=",\"firstStageSample\":"+(t.sampled?SampleJson(t.first):"null")+
                     ",\"finalStageSample\":"+(t.sampled?SampleJson(t.final):"null");
            }
            if(t.last.physicalRole)out+=",\"physicalRole\":"+Quote(t.last.physicalRole)+",\"physicalAction\":"+ActionJson(t.last);
            if(!t.holds.empty()){
                out+=",\"waited\":[";
                bool comma=false;
                for(const auto& held:t.holds){
                    if(comma)out+=",";
                    out+="{\"blocker\":"+ActionJson(held.blocker)+",\"reason\":"+Quote(held.blocker.reason)+
                        ",\"firstTick\":"+std::to_string(held.first)+",\"releaseTick\":"+
                        (held.released?std::to_string(held.released):"null")+"}";
                    comma=true;
                }
                out+="]";
            }
            out+="}";
        }
        return out+"]";
    }
};
inline History history;
}
