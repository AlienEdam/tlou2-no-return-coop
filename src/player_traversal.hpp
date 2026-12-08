// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tw_player_trace.hpp"
#include <cmath>
#include <limits>

namespace standalone::player_traversal {
using Id=std::uint64_t;
constexpr float Missing=std::numeric_limits<float>::quiet_NaN();
enum class Gate : unsigned { Owner, Ordinary, Dodge, Cover, Knife, SignedHold, Held, Paired, Unverified, Parent, Stale };
constexpr const char* Gates[]{"physical","ordinary","contextual dodge","cover impact","knife impact",
    "non-dodge hold","held","paired controller","unverified controller","attached parent","stale or dead owner"};
enum class Action : unsigned { Other, Jump, Climb, Drop, Fall, FallingGrab, ClimbJump, Vault, Clamber };
constexpr const char* Actions[]{"other","jump","ledge climb up","ledge drop","fall","falling grab","unclassified stock traversal","stock vault","stock clamber"};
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
    static bool Equal(float a,float b){return a==b||(std::isnan(a)&&std::isnan(b));}
    bool operator==(const Values& b)const{
        return gate==b.gate&&fresh==b.fresh&&placed==b.placed&&admitted==b.admitted&&Equal(wire,b.wire)&&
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
class Journal {
    static constexpr unsigned MaxSpans=65536,MaxSubjects=256,MaxEpisodes=1024;
    std::mutex mutex_;
    std::array<Subject,MaxSubjects> subjects_{};
    std::array<std::vector<Span>,2> spans_;
    std::array<unsigned,2> current_{MaxSubjects,MaxSubjects};
    std::array<Pending,2> pending_{};
    std::array<Episode,MaxEpisodes> episodes_{};
    unsigned subjectCount_{},episodeCount_{},active_{MaxEpisodes};
    Id host_{},guest_{},frame_{},lost_{},revision_{};
    std::atomic<Id> missedCallbacks_{},missedEntries_{};
    std::array<std::atomic<Id>,2048> missedTimes_{};
    void LostCallback(Id us){
        const auto slot=missedCallbacks_.fetch_add(1);
        if(slot<missedTimes_.size())missedTimes_[slot].store(us,std::memory_order_release);
    }
    std::array<Id,std::size(Gates)> gateFrames_{};
    Action previousAction_{};
    Id lastActionUs_{},lastNativeUs_{};
    unsigned Find(const Subject& key,unsigned seat){
        auto& index=current_[seat];
        if(index<subjectCount_&&subjects_[index]==key)return index;
        for(unsigned i=0;i<subjectCount_;++i)if(subjects_[i]==key)return index=i;
        if(subjectCount_==MaxSubjects){++lost_;return MaxSubjects;}
        subjects_[subjectCount_]=key;return index=subjectCount_++;
    }
    void Start(unsigned subject,Action action,Id us,bool entry){
        if(episodeCount_==MaxEpisodes){++lost_;active_=MaxEpisodes;return;}
        active_=episodeCount_++;
        lastNativeUs_=entry?us:0;
        episodes_[active_]={subject,action,us,us,0,0,entry?1u:0u};lastActionUs_=us;++revision_;
    }
    void Finish(unsigned seat){
        auto& p=pending_[seat];if(!p.point.frame)return;
        auto point=p.point;if(p.observedUs)point.us=p.observedUs;
        const Span span{p.subject,point,point,p.values};
        if(seat==1)++gateFrames_[static_cast<unsigned>(p.values.gate)];
        auto& bank=spans_[seat];
        if(!bank.empty()&&CanExtend(bank.back(),span))bank.back().last=point;
        else if(bank.size()<MaxSpans)bank.push_back(span);
        else ++lost_;
        if(seat==0&&active_<episodeCount_){
            auto& e=episodes_[active_];
            if(e.subject==p.subject&&point.us>=e.first&&point.us<=lastActionUs_+TailUs){
                e.last=point.us;++e.frames;if(std::isfinite(p.values.rig))++e.draws;
            }
        }
        p={};++revision_;
    }
public:
    void Session(Id host,Id guest){
        std::lock_guard g(mutex_);
        if(host==host_&&guest==guest_)return;
        // Reserve on pairing so that appending a frame never grows or initializes a large bank.
        for(auto& bank:spans_){bank.clear();bank.reserve(MaxSpans);}
        host_=host;guest_=guest;pending_={};current_.fill(MaxSubjects);lastNativeUs_=0;
        subjectCount_=episodeCount_=0;active_=MaxEpisodes;previousAction_={};lastActionUs_=0;
        lost_=0;missedCallbacks_=0;missedEntries_=0;gateFrames_={};frame_=0;
        for(auto& f:missedTimes_)f.store(0,std::memory_order_relaxed);
        ++revision_;
    }
    void Frame(Id frame){
        std::lock_guard g(mutex_);Finish(0);Finish(1);frame_=frame;
    }
    void Open(const Subject& subject,Point p,Values v,Action action=Action::Other){
        std::lock_guard g(mutex_);
        if(!subject.scope||!subject.lease||!subject.generation||subject.scope.hostBoot!=host_||
           subject.scope.guestBoot!=guest_||p.frame!=frame_||!p.us)return;
        const unsigned seat=subject.physical?0:1;
        const auto index=Find(subject,seat);if(index==MaxSubjects)return;
        pending_[seat]={index,p,v};
        if(!subject.physical)return;
        if(active_<episodeCount_&&(episodes_[active_].subject!=index||p.us>lastActionUs_+TailUs)){
            auto& e=episodes_[active_];e.closed=e.subject==index&&e.last+MaxGapUs>=lastActionUs_+TailUs;
            active_=MaxEpisodes;previousAction_={};
        }
        if(action!=Action::Other){
            if(active_==MaxEpisodes||(previousAction_==Action::Other&&p.us>lastActionUs_+MaxGapUs)){
                if(active_<episodeCount_){auto& e=episodes_[active_];e.closed=e.subject==index&&p.us>=e.last&&p.us-e.last<=MaxGapUs;}
                Start(index,action,p.us,false);
            }
            lastActionUs_=p.us;
        }
        previousAction_=action;
    }
    void NativeEntry(Id lease,unsigned generation,Id us){
        std::unique_lock g(mutex_,std::try_to_lock);
        if(!g){++missedEntries_;return;}
        const auto index=current_[0];
        if(index>=subjectCount_||subjects_[index].lease!=lease||subjects_[index].generation!=generation){++missedEntries_;return;}
        // Each retail entry is distinct, including two vaults separated by a short plateau.
        if(active_<episodeCount_&&episodes_[active_].subject==index&&!episodes_[active_].nativeEntries&&
           us>=episodes_[active_].first&&us-episodes_[active_].first<=MaxGapUs){
            auto& e=episodes_[active_];e.action=Action::ClimbJump;++e.nativeEntries;lastActionUs_=lastNativeUs_=us;++revision_;
        }else{
            if(active_<episodeCount_){auto& e=episodes_[active_];e.closed=e.subject==index&&us>=e.last&&us-e.last<=MaxGapUs;}
            Start(index,Action::ClimbJump,us,true);
        }
    }
    void StockEvent(Id lease,unsigned generation,Id entryUs,Action action){
        if(action!=Action::Vault&&action!=Action::Clamber)return;
        std::unique_lock g(mutex_,std::try_to_lock);
        if(!g){++missedEntries_;return;}
        if(active_>=episodeCount_||lastNativeUs_!=entryUs){++missedEntries_;return;}
        auto& e=episodes_[active_];
        const auto& subject=subjects_[e.subject];
        if(e.action!=Action::ClimbJump||e.nativeEntries!=1||subject.lease!=lease||subject.generation!=generation){
            ++missedEntries_;return;
        }
        e.action=action;++revision_;
    }
    void SetResult(Id frame,bool placed,bool admitted,float target){
        std::lock_guard g(mutex_);auto& p=pending_[1];
        if(p.point.frame==frame){p.values.placed=placed;p.values.admitted=admitted;p.values.target=target;}
    }
    Token Attachment(unsigned seat,Id lease){
        std::unique_lock g(mutex_,std::try_to_lock);
        if(!g){LostCallback(callbackClock?callbackClock():0);return {};}
        const auto& p=pending_[seat];
        if(!p.point.frame||subjects_[p.subject].lease!=lease)return {};
        return {p.point.frame,lease,subjects_[p.subject].scope.look,seat};
    }
    void GroundWrite(Token token,Id us,Ground observed){
        std::unique_lock g(mutex_,std::try_to_lock);
        if(!g){LostCallback(us);return;}
        auto& p=pending_[1];
        if(token&&token.seat==1&&p.point.frame==token.frame&&subjects_[p.subject].lease==token.lease&&
           us>=p.point.us&&us>=p.groundUs){p.ground=observed;p.groundUs=us;}
    }
    void Post(Token token,Id us,float body,float rig){
        std::unique_lock g(mutex_,std::try_to_lock);
        if(!g){LostCallback(us);return;}
        auto& p=pending_[token.seat];
        if(!token||p.point.frame!=token.frame||subjects_[p.subject].lease!=token.lease||
           us<p.point.us||us<p.observedUs)return;
        p.observedUs=us;p.values.body=body;p.values.rig=rig;
        p.values.ground=p.groundUs&&p.groundUs<=us?p.ground:Ground{};
    }
    struct Snapshot {
        Id host{},guest{},lost{},missed{},missedEntries{},revision{};
        std::array<Id,std::size(Gates)> gateFrames{};
        std::vector<Id> missedTimes;
        std::vector<Subject> subjects;
        std::array<std::vector<Span>,2> spans;
        std::vector<Episode> episodes;
    };
    Snapshot Read(bool details){
        Snapshot s;
        // Size allocation stays on the status worker, outside the render callback lock.
        std::array<unsigned,2> sizes{};
        {std::lock_guard g(mutex_);for(unsigned i=0;i<2;++i)sizes[i]=static_cast<unsigned>(spans_[i].size());}
        if(details)for(unsigned i=0;i<2;++i)s.spans[i].reserve(sizes[i]+2);
        if(details)s.missedTimes.reserve(missedTimes_.size());
        s.subjects.reserve(MaxSubjects);s.episodes.reserve(MaxEpisodes);
        std::lock_guard g(mutex_);
        s.host=host_;s.guest=guest_;s.lost=lost_;s.missed=missedCallbacks_.load();s.revision=revision_;
        s.missedEntries=missedEntries_.load();s.gateFrames=gateFrames_;
        if(details)for(Id i=0;i<s.missed&&i<missedTimes_.size();++i)s.missedTimes.push_back(missedTimes_[i].load(std::memory_order_acquire));
        s.subjects.assign(subjects_.begin(),subjects_.begin()+subjectCount_);
        s.episodes.assign(episodes_.begin(),episodes_.begin()+episodeCount_);
        if(details)for(unsigned i=0;i<2;++i)s.spans[i].assign(spans_[i].begin(),spans_[i].end());
        return s;
    }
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
    std::array<Id,3> stock{};
    for(const auto& e:s.episodes){
        if(e.nativeEntries)stock[e.action==Action::Vault?0:e.action==Action::Clamber?1:2]+=e.nativeEntries;
    }
    o<<"],\"stockEntries\":{\"vault\":"<<stock[0]<<",\"clamber\":"<<stock[1]<<",\"unclassified\":"<<stock[2]<<"},\"episodes\":[";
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
            Number(o,v.ground.before);o<<',';Number(o,v.ground.requested);o<<',';Number(o,v.ground.after);o<<']';
        }o<<']';
    }
    o<<'}';
}
} // namespace standalone::player_traversal
