// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "result_trace.hpp"
#include "tw_player_trace.hpp"
#include "player_traversal_policy.hpp"
#include <deque>
#include <cmath>
#include <limits>

namespace standalone::player_traversal {
constexpr float Missing=std::numeric_limits<float>::quiet_NaN();
struct Subject {
    tw_trace::Scope scope{};
    Id lease{};
    unsigned generation{};
    bool physical{};
    bool operator==(const Subject&) const=default;
};
struct Ground {float before{Missing},requested{Missing},after{Missing};};
struct Values {
    Gate gate{Gate::Owner};
    bool fresh{},placed{};
    float wire{Missing},target{Missing},body{Missing},rig{Missing};
    bool admitted{};
    Ground ground{};
    Action traversal{};Gate policyGate{Gate::Ordinary};bool ownerPolicy{};
    static bool Equal(float a,float b){return a==b||(std::isnan(a)&&std::isnan(b));}
    bool operator==(const Values& b)const{
        return traversal==b.traversal&&policyGate==b.policyGate&&ownerPolicy==b.ownerPolicy&&gate==b.gate&&fresh==b.fresh&&placed==b.placed&&admitted==b.admitted&&Equal(wire,b.wire)&&
            Equal(target,b.target)&&Equal(body,b.body)&&Equal(rig,b.rig)&&Equal(ground.before,b.ground.before)&&
            Equal(ground.requested,b.ground.requested)&&Equal(ground.after,b.ground.after);
    }
};
struct Point {Id frame{},us{};unsigned seq{};};
struct Span {unsigned subject{};Point first{},last{};Values values{};};
struct Episode {unsigned subject{};Action action{};Id first{},last{},frames{},draws{},nativeEntries{};bool closed{};};
struct Token {Id frame{},lease{},look{};unsigned seat{};explicit operator bool()const{return frame!=0;}};
struct Pending {unsigned subject{};Point point{};Values values{};Id observedUs{},groundUs{};Ground ground{};};
constexpr Id MaxGapUs=100000, TailUs=2500000;
inline Id(*callbackClock)(){};
inline bool CanExtend(const Span& span,const Span& next){
    return span.subject==next.subject&&span.last.frame+1==next.first.frame&&next.first.us>span.last.us&&
        next.first.us-span.last.us<=MaxGapUs&&span.values==next.values;
}
// One writer at frame admission, with a nonblocking readback from each completed attachment.
// Constant heights compact across consecutive draws. A full bank keeps the earlier evidence.
struct Counts {
    Id frames{},committed{},admitted{};
    std::array<Id,std::size(Gates)> premises{},refused{};
};
class Journal {
public:
    struct Snapshot {
        Id host{},guest{},lost{},missed{},missedEntries{},revision{},episodeCount{},firstEpisode{};
        std::array<Id,std::size(Gates)> gateFrames{};
        std::array<Id,2> frames{};
        std::array<Id,3> stock{};
        std::array<Counts,std::size(Actions)> controls{};
        std::vector<Id> missedTimes;
        std::vector<Subject> subjects;
        std::array<std::vector<Span>,2> spans;
        std::vector<Episode> episodes;
    };
private:
    static constexpr unsigned MaxSpans=65536,Invalid=UINT32_MAX;
    friend struct JournalFixture;
    std::mutex mutex_;
    std::vector<Subject> subjects_;
    std::array<std::vector<Span>,2> spans_;
    std::array<unsigned,2> current_{Invalid,Invalid};
    std::array<Pending,2> pending_{};
    std::vector<Episode> episodes_;
    unsigned active_{Invalid};
    std::array<Id,2> frames_{};
    std::array<Id,3> stock_{};
    std::array<Counts,std::size(Actions)> controls_{};
    // The writer owns inflight_ until Append commits it. A re-pair seals the outgoing boot pair.
    std::deque<Snapshot> sealed_;
    Snapshot inflight_;
    Id drainedRevision_{},drainedMissed_{},drainedEntries_{},sentEpisodes_{};
    std::atomic<Id> batches_{},writeErrors_{};
    Id host_{},guest_{},frame_{},lost_{},revision_{};
    std::atomic<Id> missedCallbacks_{},missedEntries_{};
    std::array<std::atomic<Id>,2048> missedTimes_{};
    // Process-wide counter survives partner changes. Count at the loss
    // site, never from cumulative snapshots that can be retried or sealed.
    static void Drop(){++result_trace::Stats(result_trace::Traversal).lost;}
    void MissedEntry(){++missedEntries_;Drop();}
    void LostCallback(Id us){
        Drop();
        const auto slot=missedCallbacks_.fetch_add(1);
        if(slot<missedTimes_.size())missedTimes_[slot].store(us,std::memory_order_release);
    }
    std::array<Id,std::size(Gates)> gateFrames_{};
    Action previousAction_{};
    Id lastActionUs_{},lastNativeUs_{};
    unsigned Find(const Subject& key,unsigned seat){
        auto& index=current_[seat];
        if(index<subjects_.size()&&subjects_[index]==key)return index;
        for(unsigned i=0;i<subjects_.size();++i)if(subjects_[i]==key)return index=i;
        subjects_.push_back(key);return index=static_cast<unsigned>(subjects_.size()-1);
    }
    void Start(unsigned subject,Action action,Id us,bool entry){
        active_=static_cast<unsigned>(episodes_.size());lastNativeUs_=entry?us:0;
        episodes_.push_back({subject,action,us,us,0,0,entry?1u:0u});
        if(entry)++stock_[2];
        lastActionUs_=us;++revision_;
    }
    void Finish(unsigned seat){
        auto& p=pending_[seat];if(!p.point.frame)return;
        auto point=p.point;if(p.observedUs)point.us=p.observedUs;
        const Span span{p.subject,point,point,p.values};
        ++frames_[seat];
        if(seat==1){
            const auto& v=p.values;
            ++gateFrames_[static_cast<unsigned>(v.gate)];
            if(Traversing(v.traversal)){
                auto& count=controls_[static_cast<unsigned>(v.traversal)];
                ++count.frames;++count.premises[static_cast<unsigned>(v.gate)];
                if(v.admitted)++count.admitted;
                if(v.admitted&&v.ownerPolicy)++count.committed;
                else if(!v.admitted||mode.load()==Mode::Owner)++count.refused[static_cast<unsigned>(v.policyGate)];
            }
        }
        auto& bank=spans_[seat];
        if(!bank.empty()&&CanExtend(bank.back(),span))bank.back().last=point;
        else if(bank.size()<MaxSpans)bank.push_back(span);
        else {++lost_;Drop();}
        if(seat==0&&active_<episodes_.size()){
            auto& e=episodes_[active_];
            if(e.subject==p.subject&&point.us>=e.first&&point.us<=lastActionUs_+TailUs){
                e.last=point.us;++e.frames;if(std::isfinite(p.values.rig))++e.draws;
            }
        }
        p={};++revision_;
    }
public:
    void FinishPending(){
        std::lock_guard g(mutex_);Finish(0);Finish(1);frame_=0;
    }
    void Session(Id host,Id guest){
        std::lock_guard g(mutex_);
        if(host==host_&&guest==guest_)return;
        Finish(0);Finish(1);
        if(Dirty()){sealed_.emplace_back();TakeLocked(sealed_.back());}
        // Two banks alternate between the frame thread and the status writer.
        for(auto& bank:spans_){bank.clear();bank.reserve(MaxSpans);}
        host_=host;guest_=guest;pending_={};current_.fill(Invalid);lastNativeUs_=0;
        subjects_.clear();episodes_.clear();subjects_.reserve(32);episodes_.reserve(64);
        frames_={};stock_={};controls_={};drainedRevision_=drainedEntries_=drainedMissed_=sentEpisodes_=0;
        active_=Invalid;previousAction_={};lastActionUs_=0;
        lost_=0;missedCallbacks_=0;missedEntries_=0;gateFrames_={};frame_=0;
        for(auto& f:missedTimes_)f.store(0,std::memory_order_relaxed);
        ++revision_;
    }
    void Frame(Id frame){
        if(result_trace::Closing())return;
        std::lock_guard g(mutex_);Finish(0);Finish(1);frame_=frame;
    }
    void Open(const Subject& subject,Point p,Values v,Action action=Action::Other){
        if(result_trace::Closing())return;
        std::lock_guard g(mutex_);
        if(!subject.scope||!subject.lease||!subject.generation||subject.scope.hostBoot!=host_||
           subject.scope.guestBoot!=guest_||p.frame!=frame_||!p.us)return;
        const unsigned seat=subject.physical?0:1;
        const auto index=Find(subject,seat);
        pending_[seat]={index,p,v};
        if(!subject.physical)return;
        if(active_<episodes_.size()&&(episodes_[active_].subject!=index||p.us>lastActionUs_+TailUs)){
            auto& e=episodes_[active_];e.closed=e.subject==index&&e.last+MaxGapUs>=lastActionUs_+TailUs;
            active_=Invalid;previousAction_={};
        }
        if(action!=Action::Other){
            if(active_==Invalid||(previousAction_==Action::Other&&p.us>lastActionUs_+MaxGapUs)){
                if(active_<episodes_.size()){auto& e=episodes_[active_];e.closed=e.subject==index&&p.us>=e.last&&p.us-e.last<=MaxGapUs;}
                Start(index,action,p.us,false);
            }
            lastActionUs_=p.us;
        }
        previousAction_=action;
    }
    void NativeEntry(Id lease,unsigned generation,Id us){
        if(result_trace::Closing())return;
        std::lock_guard g(mutex_);
        const auto index=current_[0];
        if(index>=subjects_.size()||subjects_[index].lease!=lease||subjects_[index].generation!=generation){MissedEntry();return;}
        // Each retail entry is distinct, including two vaults separated by a short plateau.
        if(active_<episodes_.size()&&episodes_[active_].subject==index&&!episodes_[active_].nativeEntries&&
           us>=episodes_[active_].first&&us-episodes_[active_].first<=MaxGapUs){
            auto& e=episodes_[active_];e.action=Action::ClimbJump;++e.nativeEntries;++stock_[2];lastActionUs_=lastNativeUs_=us;++revision_;
        }else{
            if(active_<episodes_.size()){auto& e=episodes_[active_];e.closed=e.subject==index&&us>=e.last&&us-e.last<=MaxGapUs;}
            Start(index,Action::ClimbJump,us,true);
        }
    }
    void StockEvent(Id lease,unsigned generation,Id entryUs,Action action){
        if(result_trace::Closing())return;
        if(action!=Action::Vault&&action!=Action::Clamber)return;
        std::lock_guard g(mutex_);
        if(active_>=episodes_.size()||lastNativeUs_!=entryUs){MissedEntry();return;}
        auto& e=episodes_[active_];
        const auto& subject=subjects_[e.subject];
        if(e.action!=Action::ClimbJump||e.nativeEntries!=1||subject.lease!=lease||subject.generation!=generation){
            MissedEntry();return;
        }
        e.action=action;--stock_[2];++stock_[action==Action::Vault?0:1];++revision_;
    }
    Action OwnerAction(Id lease,unsigned generation,Id now,Action sampled) {
        std::lock_guard g(mutex_);
        if(active_>=episodes_.size()||now<lastActionUs_||now-lastActionUs_>TailUs)return Action::Other;
        const auto& e=episodes_[active_];const auto& subject=subjects_[e.subject];
        if(subject.lease!=lease||subject.generation!=generation)return Action::Other;
        if(e.action==Action::Vault||e.action==Action::Clamber)return e.action;
        return Traversing(sampled)?sampled:e.action;
    }
    void SetResult(Id frame,bool placed,bool admitted,float target){
        if(result_trace::Closing())return;
        std::lock_guard g(mutex_);auto& p=pending_[1];
        if(p.point.frame==frame){
            p.values.placed=placed;p.values.admitted=admitted;p.values.target=target;
            if(p.values.ownerPolicy&&!admitted)p.values.policyGate=Gate::Admission;
        }
    }
    Token Attachment(unsigned seat,Id lease){
        std::unique_lock g(mutex_,std::try_to_lock);
        if(!g){LostCallback(callbackClock?callbackClock():0);return {};}
        const auto& p=pending_[seat];
        if(!p.point.frame||subjects_[p.subject].lease!=lease)return {};
        return {p.point.frame,lease,subjects_[p.subject].scope.look,seat};
    }
    void GroundWrite(Token token,Id us,Ground observed){
        if(result_trace::Closing())return;
        std::unique_lock g(mutex_,std::try_to_lock);
        if(!g){LostCallback(us);return;}
        auto& p=pending_[1];
        if(token&&token.seat==1&&p.point.frame==token.frame&&subjects_[p.subject].lease==token.lease&&
           us>=p.point.us&&us>=p.groundUs){p.ground=observed;p.groundUs=us;}
    }
    void Post(Token token,Id us,float body,float rig){
        if(result_trace::Closing())return;
        std::unique_lock g(mutex_,std::try_to_lock);
        if(!g){LostCallback(us);return;}
        auto& p=pending_[token.seat];
        if(!token||p.point.frame!=token.frame||subjects_[p.subject].lease!=token.lease||
           us<p.point.us||us<p.observedUs)return;
        p.observedUs=us;p.values.body=body;p.values.rig=rig;
        p.values.ground=p.groundUs&&p.groundUs<=us?p.ground:Ground{};
    }

private:
    bool Dirty()const{
        return host_&&guest_&&(frames_[0]||frames_[1]||!episodes_.empty()||missedEntries_.load()||missedCallbacks_.load())&&
            (revision_!=drainedRevision_||missedCallbacks_.load()!=drainedMissed_||missedEntries_.load()!=drainedEntries_);
    }
    void Describe(Snapshot& s,unsigned first,bool details){
        s.host=host_;s.guest=guest_;s.lost=lost_;s.missed=missedCallbacks_.load();s.revision=revision_;
        s.missedEntries=missedEntries_.load();s.gateFrames=gateFrames_;s.frames=frames_;s.controls=controls_;
        s.stock=stock_;s.episodeCount=episodes_.size();s.firstEpisode=first;s.subjects=subjects_;
        s.episodes.assign(episodes_.begin()+first,episodes_.end());s.missedTimes.clear();
        if(details)for(Id i=0;i<s.missed&&i<missedTimes_.size();++i)
            s.missedTimes.push_back(missedTimes_[i].load(std::memory_order_acquire));
    }
    void TakeLocked(Snapshot& s){
        // The last emitted event can change label, grow or close between drains.
        Describe(s,sentEpisodes_?static_cast<unsigned>(sentEpisodes_-1):0,true);
        for(unsigned i=0;i<2;++i)spans_[i].swap(s.spans[i]);
        sentEpisodes_=episodes_.size();drainedRevision_=s.revision;drainedMissed_=s.missed;drainedEntries_=s.missedEntries;
    }
public:
    Snapshot Read(bool details){
        Snapshot s;
        std::lock_guard g(mutex_);
        const auto count=static_cast<unsigned>(episodes_.size());
        Describe(s,!details&&count>64?count-64:0,details);
        if(details)s.spans=spans_;
        return s;
    }
    // Exactly one consumer, the status writer. A failed or short append retries the same batch.
    template<class Sink> void Drain(Sink&& sink){
        for(;;){
            if(!inflight_.host){
                for(auto& bank:inflight_.spans){bank.clear();bank.reserve(MaxSpans);}
                std::lock_guard g(mutex_);
                if(!sealed_.empty()){
                    inflight_=std::move(sealed_.front());sealed_.pop_front();
                }else if(Dirty())TakeLocked(inflight_);
                else return;
            }
            const auto n=batches_.load()+1;
            if(!sink(n,inflight_)){++writeErrors_;return;}
            batches_=n;inflight_.host=0;
            // A continuously advancing renderer still yields to other status work.
            std::lock_guard g(mutex_);if(sealed_.empty())return;
        }
    }
    Id Batches()const{return batches_.load();}
    Id WriteErrors()const{return writeErrors_.load();}
    Id Revision(){std::lock_guard g(mutex_);return revision_;}
};
inline Journal journal;

inline void Number(std::ostream& o,float x){
    if(!std::isfinite(x)){o<<"null";return;}
    char buf[32];auto r=std::to_chars(buf,buf+sizeof buf,x,std::chars_format::general,9);o.write(buf,r.ptr-buf);
}
inline void Write(std::ostream& o,const Journal::Snapshot& s,bool detail){
    o<<"{\"schema\":1,\"hostBoot\":\""<<s.host<<"\",\"guestBoot\":\""<<s.guest<<"\",\"lost\":"<<s.lost
     <<",\"missedCallbacks\":"<<s.missed<<",\"missedNativeEntries\":"<<s.missedEntries<<",\"decisionFrames\":{";
    for(size_t i=1;i<s.gateFrames.size();++i){if(i>1)o<<',';o<<'"'<<Gates[i]<<"\":"<<s.gateFrames[i];}
    o<<"},\"subjects\":[";
    for(size_t i=0;i<s.subjects.size();++i){
        const auto& x=s.subjects[i];const auto& k=x.scope;if(i)o<<',';
        o<<"[\""<<k.node<<"\",\""<<k.sub<<"\",\""<<k.look<<"\","<<k.start<<','<<k.stream<<','
         <<x.lease<<','<<x.generation<<','<<int(x.physical)<<']';
    }
    const auto& stock=s.stock;
    o<<"],\"frameCounts\":["<<s.frames[0]<<','<<s.frames[1]<<"],\"episodeCount\":"<<s.episodeCount<<",\"firstEpisode\":"<<s.firstEpisode
     <<",\"revision\":"<<s.revision<<",\"droppedRecords\":"<<s.lost+s.missed+s.missedEntries<<",\"mode\":\""<<(mode.load()==Mode::Owner?"owner":"legacy")<<"\"";
    if(!detail)o<<",\"journalVersion\":1";
    o<<",\"traversalDecisions\":{";bool comma=false;
    for(unsigned i=1;i<s.controls.size();++i){
        const auto& c=s.controls[i];if(!c.frames)continue;
        if(comma)o<<',';comma=true;
        o<<'"'<<Actions[i]<<"\":{\"frames\":"<<c.frames<<",\"committedFrames\":"<<c.admitted
         <<",\"ownerCommittedFrames\":"<<c.committed;
        const auto gates=[&](const char* key,const auto& counts){
            o<<",\""<<key<<"\":{";bool next=false;
            for(unsigned j=0;j<counts.size();++j)if(counts[j]){
                if(next)o<<',';next=true;o<<'"'<<Gates[j]<<"\":"<<counts[j];
            }o<<'}';
        };
        gates("legacyGates",c.premises);gates("refusals",c.refused);o<<'}';
    }
    o<<"},\"stockEntries\":{\"vault\":"<<stock[0]<<",\"clamber\":"<<stock[1]<<",\"unclassified\":"<<stock[2]<<"},\"episodes\":[";
    for(size_t i=0;i<s.episodes.size();++i){
        const auto& e=s.episodes[i];if(i)o<<',';
        o<<"{\"subject\":"<<e.subject<<",\"action\":\""<<Actions[static_cast<unsigned>(e.action)]<<"\",\"firstUs\":"<<e.first
         <<",\"lastUs\":"<<e.last<<",\"frames\":"<<e.frames<<",\"completedDraws\":"<<e.draws<<",\"nativeEntries\":"<<e.nativeEntries<<",\"closed\":"<<(e.closed?"true":"false")<<'}';
    }
    o<<']';
    if(detail){
        o<<",\"missedCallbackTimesUs\":[";
        for(size_t i=0;i<s.missedTimes.size();++i){if(i)o<<',';o<<s.missedTimes[i];}
        o<<"],\"spans\":[";bool first=true;
        for(const auto& bank:s.spans)for(const auto& row:bank){
            if(!first)o<<',';first=false;const auto& v=row.values;
            o<<'['<<row.subject<<','<<row.first.frame<<','<<row.last.frame<<','<<row.first.us<<','<<row.last.us<<','
             <<row.first.seq<<','<<row.last.seq<<",\""<<Gates[static_cast<unsigned>(v.gate)]<<"\","<<int(v.fresh)<<','
             <<int(v.placed)<<',';Number(o,v.wire);o<<',';Number(o,v.target);o<<',';Number(o,v.body);o<<',';Number(o,v.rig);o<<','<<int(v.admitted)<<',';
            Number(o,v.ground.before);o<<',';Number(o,v.ground.requested);o<<',';Number(o,v.ground.after);
            if(Traversing(v.traversal))o<<",\""<<Actions[static_cast<unsigned>(v.traversal)]<<"\",\""<<Gates[static_cast<unsigned>(v.policyGate)]<<"\","<<int(v.ownerPolicy);
            o<<']';
        }o<<']';
    }
    o<<'}';
}
} // namespace standalone::player_traversal
