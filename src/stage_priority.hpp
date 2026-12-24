#pragma once
#include "hit_types.hpp"
#include <array>
#include <atomic>
#include <mutex>
#include <sstream>

namespace standalone::stage_priority {
using Id=std::uint64_t;
using hits::Target;
enum class Winner : unsigned { Unknown, Enemy, Partner };
inline Winner First(Id partner,Id enemy){
    if(!partner||!enemy)return Winner::Unknown;
    return partner<enemy?Winner::Partner:Winner::Enemy;
}
// A victim-owned human opening is published at the successful stock return.
// The receiver already subtracted its signed queue age, rounded down to 4 ms.
// Compare both ends of that interval. An ambiguous order keeps the local fight.
inline Winner HumanOpening(Id seen,Id localStart,double transit){
    if(!(transit>0&&transit<=250)||!localStart)return Winner::Unknown;
    const auto delay=static_cast<Id>(transit+.5);
    if(seen<=delay+3)return Winner::Unknown;
    const auto latest=seen-delay;
    const auto winner=First(latest,localStart);
    return First(latest-3,localStart)==winner?winner:Winner::Unknown;
}
// Keep the native action on equal millisecond stamps. Both stamps use the host clock.
struct Verdict {
    Target target{};
    Id wire{},partnerEpisode{},enemyEpisode{},enemyMove{},partnerStart{},enemyStart{};
    std::uint32_t partnerGeneration{};
    Winner winner()const{return First(partnerStart,enemyStart);}
    bool operator==(const Verdict&)const=default;
};
// A stock constructor can be observed at multiple nested call sites. Keep its first
// successful return for the lifetime of that exact allocation and room.
class Births {
    struct Row {Id scope{},instance{},generation{},tick{};};
    std::array<Row,256> rows_{};
    std::mutex lock_;
public:
    void Note(Id scope,Id instance,Id generation,Id tick){
        if(!scope||!instance||!generation||!tick)return;
        std::unique_lock lock(lock_,std::try_to_lock);
        if(!lock)return;
        auto& r=rows_[generation%rows_.size()];
        if(r.scope!=scope||r.instance!=instance||r.generation!=generation)r={scope,instance,generation,tick};
    }
    Id At(Id scope,Id instance,Id generation){
        std::unique_lock lock(lock_,std::try_to_lock);
        if(!lock)return 0;
        const auto& r=rows_[generation%rows_.size()];
        return r.scope==scope&&r.instance==instance&&r.generation==generation?r.tick:0;
    }
};
inline Births births;
struct Entry {Verdict verdict{};Id through{};};
inline constexpr Id Lifetime=500;
// The stage generation belongs to an animation. The handles below identify
// its performers across phases and body-address changes. Never send local slots.
struct FightIdentity {
    Id book{},copySlot{},copyGeneration{},enemySlot{},enemyGeneration{},action{},generation{};
    Id copyId{},physicalSlot{},physicalGeneration{},physicalId{},targetBody{};
    bool operator==(const FightIdentity&)const=default;
    explicit operator bool()const{return book&&copySlot&&copyGeneration&&enemySlot&&enemyGeneration&&action&&generation;}
};
struct Tracks {
    Id playerClip{},targetMove{},targetClip{},playerGeneration{},targetGeneration{};
    bool operator==(const Tracks&)const=default;
};
struct Edge {FightIdentity identity{};Id root{},previous{};Tracks tracks{};};
class Decisions {
    mutable std::mutex lock_;
    Id scope_{},sequence_{},journalCount_{};
    bool host_{};
    struct Start {Target target{};Id episode{},phase{},move{},tick{};};
    std::array<Start,128> starts_{};
    unsigned next_{};
    std::array<Entry,16> active_{};
    struct Fight {Verdict first{};Edge edge{};Id wire{},phase{},move{},at{};};
    std::array<Fight,128> fights_{};
    void ClearTarget(Target target){
        for(auto& f:fights_)if(f.first.target==target)f={};
        for(auto& e:active_)if(e.verdict.target==target)e={};
        for(auto& e:direction_)if(e.verdict.target==target)e={};
    }
    // Display alone remembers a contested start beyond the wire snapshot.
    std::array<Entry,128> direction_{};
    std::array<Verdict,256> journal_{};
    void Remember(const Verdict& v){journal_[journalCount_++%journal_.size()]=v;}
public:
    std::atomic<Id> activeScope{},hostScope{};
    void Route(Id scope,bool host){
        if(activeScope.load(std::memory_order_relaxed)==scope&&(!scope||bool(hostScope.load(std::memory_order_relaxed))==host))return;
        std::lock_guard lock(lock_);
        if(scope==scope_&&host==host_)return;
        activeScope=0;hostScope=host?scope:0;
        scope_=scope;host_=host;starts_={};active_={};fights_={};direction_={};sequence_=0;next_=0;activeScope=scope;
    }
    // Age in the signed packet is elapsed time since the owner published the edge.
    // The measured one-way transit maps that publication onto the host's clock.
    void Received(Id scope,Target target,Id episode,Id phase,Id move,Id received,Id age,double transit){
        if(!scope||!target||!episode||!move||!(transit>0&&transit<=250)||received<=age+Id(transit+.5))return;
        std::lock_guard lock(lock_);
        if(scope!=scope_||!host_)return;
        for(const auto& r:starts_)if(r.target==target&&r.episode==episode&&r.phase==phase&&r.move==move)return;
        starts_[next_++%starts_.size()]={target,episode,phase,move,received-age-Id(transit+.5)};
    }
    Verdict Decide(Id scope,Target target,Id wire,Id episode,Id phase,Id move,
                   Id enemyEpisode,Id enemyMove,Id enemyStart,Id now,std::uint32_t partnerGeneration=0,Edge edge={}){
        std::lock_guard lock(lock_);
        if(!scope||scope!=scope_||!host_||!wire||!target)return {};
        Id start{};
        for(const auto& r:starts_)if(r.target==target&&r.episode==episode&&r.phase==phase&&r.move==move){start=r.tick;break;}
        Verdict v{target,wire,episode,enemyEpisode,enemyMove,start,enemyStart,partnerGeneration};
        Entry* slot=nullptr;
        for(auto& e:active_){
            if(e.verdict.target==target){slot=&e;break;}
            if(!slot&&e.through<=now)slot=&e;
        }
        if(!slot||(slot->verdict.target==target&&slot->verdict.wire>wire))return {};
        if(edge.identity&&edge.root&&episode&&enemyEpisode&&enemyMove&&move){
            auto* f=&fights_.front();
            for(auto& candidate:fights_){
                if(candidate.first.target==target){f=&candidate;break;}
                if(candidate.at<f->at)f=&candidate;
            }
            const auto& prior=f->first;
            if(prior.target==target&&wire<f->wire)return {};
            const bool same=prior.target==target&&prior.partnerEpisode==episode&&prior.enemyEpisode==enemyEpisode&&
                prior.enemyMove==enemyMove&&edge.identity==f->edge.identity;
            if(same){
                const bool repeat=phase==f->phase&&move==f->move&&edge.previous==f->edge.previous&&edge.tracks==f->edge.tracks;
                const bool next=wire>f->wire&&phase==f->phase+1&&edge.previous==f->move;
                if(edge.root!=f->edge.root||(!repeat&&!next))return {};
                v.partnerStart=prior.partnerStart;v.enemyStart=prior.enemyStart;
            }else{
                if(prior.target==target)ClearTarget(target);
                if(v.winner()!=Winner::Unknown)f->first=v;
            }
            if(v.winner()!=Winner::Unknown){
                f->edge=edge;f->wire=wire;f->phase=phase;f->move=move;f->at=now;
            }
        }
        if(slot->verdict!=v)Remember(v);
        *slot={v,now+Lifetime};
        if(v.winner()!=Winner::Unknown){
            auto* oldest=&direction_.front();
            for(auto& e:direction_){
                if(e.verdict.target==target){oldest=&e;break;}
                if(e.through<oldest->through)oldest=&e;
            }
            *oldest=*slot;
        }
        return v;
    }
    Entry Find(Id scope,bool host,Id local,Id now)const{
        std::unique_lock lock(lock_,std::try_to_lock);
        if(lock&&scope&&scope==scope_&&host==host_)
            for(const auto& e:active_)if(e.through>now&&(host?e.verdict.target.hostId:e.verdict.target.guestId)==local)return e;
        return {};
    }
    void Released(Id scope,Target target){
        std::lock_guard lock(lock_);
        if(scope&&scope==scope_&&target)ClearTarget(target);
    }
    void PlayerEnded(Id scope,Target target,Id episode,Id wire,Id phase,Id move,Id root){
        std::lock_guard lock(lock_);
        if(!scope||scope!=scope_||!host_)return;
        for(const auto& f:fights_)if(f.first.target==target&&f.first.partnerEpisode==episode&&
            f.wire<wire&&f.phase==phase&&f.move==move&&f.edge.root==root){ClearTarget(target);break;}
    }
    void AttackEnded(Id scope,Target target,Id episode){
        if(!episode||hostScope!=scope)return;
        std::lock_guard lock(lock_);
        if(scope==scope_){
            for(auto& f:fights_)if(f.first.target==target&&f.first.enemyEpisode==episode)f={};
            for(auto& e:active_)if(e.verdict.target==target&&e.verdict.enemyEpisode==episode)e={};
            for(auto& e:direction_)if(e.verdict.target==target&&e.verdict.enemyEpisode==episode)e={};
        }
    }
    bool AllowsDirection(Id scope,Target target,bool ownerHost,Id started)const{
        if(!scope||hostScope!=scope)return true;
        std::unique_lock lock(lock_,std::try_to_lock);
        if(!lock||scope!=scope_)return false;
        for(const auto& e:direction_)if(e.verdict.target==target&&started<e.through)
            return !ownerHost&&e.verdict.winner()==Winner::Partner;
        return true;
    }
    std::array<Entry,16> Snapshot(Id scope,Id now)const{
        std::lock_guard lock(lock_);
        auto out=active_;
        for(auto& e:out)if(!scope||scope!=scope_||!host_||e.through<=now||e.verdict.winner()==Winner::Unknown)e={};
        return out;
    }
    bool Receive(Id scope,Id sequence,const std::array<Entry,16>& entries){
        std::lock_guard lock(lock_);
        if(!scope||scope!=scope_||host_||!sequence)return false;
        if(sequence<=sequence_)return true;
        sequence_=sequence;
        for(const auto& e:entries)if(e.through){
            bool known=false;
            for(const auto& old:active_)if(old.verdict==e.verdict){known=true;break;}
            if(!known)Remember(e.verdict);
        }
        active_=entries;return true;
    }
    std::string Json()const{
        decltype(journal_) rows;Id total{};
        {std::lock_guard lock(lock_);rows=journal_;total=journalCount_;}
        std::ostringstream s;s<<"{\"total\":"<<total<<",\"rows\":[";
        const auto first=total>rows.size()?total-rows.size():0;
        for(Id i=first;i<total;++i){
            const auto& v=rows[i%rows.size()];
            s<<(i==first?"":",")<<"{\"wire\":"<<v.wire<<",\"spawner\":"<<v.target.spawner
             <<",\"ordinal\":"<<v.target.occurrence<<",\"hostId\":"<<v.target.hostId<<",\"guestId\":"<<v.target.guestId
             <<",\"partnerEpisode\":"<<v.partnerEpisode<<",\"enemyEpisode\":"<<v.enemyEpisode
             <<",\"enemyMove\":"<<v.enemyMove<<",\"partnerStartHostMs\":"<<v.partnerStart
             <<",\"enemyStartHostMs\":"<<v.enemyStart<<",\"winner\":\""
             <<(v.winner()==Winner::Partner?"partner":v.winner()==Winner::Enemy?"enemy":"unknown")<<"\"}";
        }
        s<<"]}";return s.str();
    }
};
inline Decisions decisions;
inline std::atomic<double> measuredTransitMs{};
}

