#pragma once
#include "hit_visual_channel.hpp"
#include "hit_visual_emitters.hpp"
#include "audio_identity.hpp"
#include "enemy_wound_fiber.hpp"

namespace standalone::hit_visuals {
using Body=r15_audio::identity::Body;
using Ptr=std::uintptr_t;
struct Contact {
    hits::Scope scope{}; Body shooter{},victim{};Id weapon{};Vec point{};
    Ptr projectile{};bool host{};
    bool operator==(const Contact&)const=default;
};
struct Attack {Ptr projectile{},descriptor{},victim{};};
inline enemy_wound_fiber::Slot<Attack> bullet;
inline enemy_wound_fiber::Slot<Id> pellet;
struct Measured {
    Contact source{};Impact impact{};hits::Target target{};
    Id ticket{},trace{},damage{},at{},closed{},pelletJoint{};
    bool hasPellet{},sealed{},overflow{};unsigned children{},queries{};
    std::vector<Component> parts;
    std::vector<Component> candidates;
    unsigned candidateSequence{};bool mainQueued{};
};
class Owner {
    mutable std::mutex mutex_;std::vector<Measured> rows_;Id serial_{};
    Channel& channel_;
    bool watchSpawns_{};
    Measured* Open(Contact c,Id now,bool fromPellet){
        std::erase_if(rows_,[&](const Measured& r){
            if(now<r.at||now-r.at<enemy_wounds::LifetimeMs)return false;
            for(const auto& c:r.candidates)hit_candidates::Refuse(c.candidate.group,hit_candidates::Expired);
            return true;
        });
        if(c.projectile){
            Measured* only=nullptr;
            for(auto& r:rows_)if(r.source==c&&now>=r.at&&now-r.at<WindowMs&&!r.sealed&&
                (fromPellet?!r.hasPellet:r.trace==0)){
                if(only)return nullptr;
                only=&r;
            }
            if(only)return only;
        }
        if(rows_.size()>=256||!c.shooter||!c.victim||!c.weapon)return nullptr;
        rows_.emplace_back();auto& r=rows_.back();r.source=c;r.at=now;r.ticket=++serial_;return &r;
    }
    Measured* Find(Id trace,Id ticket){
        auto it=std::find_if(rows_.begin(),rows_.end(),[&](const Measured& r){return ticket?r.ticket==ticket:trace&&r.trace==trace;});
        return it==rows_.end()?nullptr:&*it;
    }
    static Key HitKey(const Measured& r){return {r.source.scope,r.target,r.damage,r.source.victim.generation,r.source.host};}
public:
    explicit Owner(Channel& c,bool watchSpawns=false):channel_(c),watchSpawns_(watchSpawns){}
    Id Pellet(Contact c,Id now,Id joint=0){
        if(!c.projectile||!channel_.Enabled(c.scope,now))return 0;
        std::lock_guard lock(mutex_);auto* r=Open(c,now,true);
        if(!r)return 0;if(watchSpawns_)OpenWindow(r->ticket,0,now,c.point,c.victim.entry,c.victim.generation);
        r->hasPellet=true;r->pelletJoint=joint;if(!r->impact.joint)r->impact.joint=joint;return r->ticket;
    }
    void Begin(Id trace,Contact c,Impact i,Id now){
        if(!trace||!channel_.Enabled(c.scope,now))return;
        std::lock_guard lock(mutex_);auto* r=Open(c,now,false);
        if(r){if(watchSpawns_&&(i.located||r->hasPellet))OpenWindow(r->ticket,trace,now,c.point,c.victim.entry,c.victim.generation);
            r->trace=trace;r->impact=i;if(!r->impact.joint)r->impact.joint=r->pelletJoint;}
    }
    Id ProjectileJoint(Id trace,Body shooter,Body victim,Id weapon,const Vec& point){
        std::lock_guard lock(mutex_);
        const auto* r=Find(trace,0);
        if(!r||r->sealed||r->source.host||r->source.shooter!=shooter||r->source.victim!=victim||
           r->source.weapon!=weapon||r->source.point!=point)return 0;
        return r->impact.joint;
    }
    Id Hit(Id trace,hits::Scope scope,hits::Target target,Id damage,hits::HealthChange hp){
        std::lock_guard lock(mutex_);auto* r=Find(trace,0);
        if(!r||r->source.scope!=scope||!target||!damage||!hp.Valid()||r->sealed||
           r->source.victim.id!=(r->source.host?target.hostId:target.guestId)||(r->damage&&r->damage!=damage))return 0;
        r->target=target;r->damage=damage;r->impact.hp=hp;
        if(watchSpawns_)SignWindow(r->ticket,HitKey(*r));
        return r->impact.joint;
    }
    void Query(Id ticket,bool complete){
        std::lock_guard lock(mutex_);if(auto* r=Find(0,ticket);r&&!r->sealed){
            if(!complete)++r->queries;else if(r->queries)--r->queries;}
    }
    void End(Id trace,Id now){std::lock_guard lock(mutex_);if(auto* r=Find(trace,0);r&&!r->closed)r->closed=now;}
    std::optional<enemy_wounds::CaptureResult> Stock(Id trace,Id ticket,Body shooter,Body victim,const Component& c,Id now,unsigned parentOrdinal=0){
        Channel::Deliveries batch;
        std::lock_guard lock(mutex_);auto* r=Find(trace,ticket);if(!r)return {};
        if(r->source.shooter!=shooter||r->source.victim!=victim||!Valid(c))return enemy_wounds::CaptureResult{0,"stock visual provenance differs"};
        if(r->sealed){
            if(parentOrdinal&&parentOrdinal<=MaxComponents&&c.kind==Kind::Blood&&
               std::get<1>(c.stock).kind==enemy_wound_blood::Kind::WorldDecal&&r->children<65535){
                auto key=HitKey(*r);key.child=(parentOrdinal<<16)|++r->children;
                const bool queued=channel_.Queue(key,r->impact,{c},r->at,now,batch);
                return enemy_wounds::CaptureResult{0,queued?"witnessed child of sealed emitter":"child unavailable",queued};
            }
            channel_.Rejected(HitKey(*r),r->impact,now,"late stock component after seal",batch);
            return enemy_wounds::CaptureResult{0,"late stock component after seal"};}
        if(r->parts.size()>=MaxComponents){r->overflow=true;return enemy_wounds::CaptureResult{0,"stock component capacity exceeded"};}
        r->parts.push_back(c);return enemy_wounds::CaptureResult{0,"stock component retained on physical hit",true,unsigned(r->parts.size())};
    }
    struct Binding {Id ticket{};Body shooter{},victim{};bool atImpact{};};
    Binding CandidateBinding(Id group,hits::Scope scope,Vec world,Body ownerBody,Id now,Id trace=0,Id ticket=0,Body frameBody={}){
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){hit_candidates::Refuse(group,hit_candidates::Busy);return {};}
        Binding match{};bool window=false,foreignOwner=false;
        for(const auto& row:rows_){
            const auto& c=row.source;
            if(c.scope!=scope||now<row.at||now-row.at>CandidateMs||
               (ticket&&row.ticket!=ticket)||(trace&&row.trace!=trace)||(frameBody&&c.victim!=frameBody))continue;
            window=true;
            float squared{};for(unsigned n=0;n<3;++n){const auto d=c.point[n]-world[n];squared+=d*d;}
            // Detached, ownerless calls have only the measured impact as their spatial witness.
            const bool knownOwner=ownerBody&&(ownerBody==c.victim||ownerBody==c.shooter);
            const float limit=ticket||trace||frameBody||knownOwner?4.f:.0001f;
            if(!(squared<=limit)&&!(squared<=4.f&&CompanionAtImpact(row.ticket,now,group,c.point)))continue;
            if(ownerBody&&!knownOwner){foreignOwner=true;continue;}
            if(match.ticket){hit_candidates::Refuse(group,hit_candidates::Ambiguous);return {};}
            match={row.ticket,c.shooter,c.victim,squared<=.0001f};
        }
        if(!match.ticket&&(window||trace||ticket))hit_candidates::Refuse(group,foreignOwner?hit_candidates::OwnerUnknown:hit_candidates::Unbound);
        return match;
    }
    void Candidate(Binding binding,const hit_candidates::Recipe& f,Id now){
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock){hit_candidates::Refuse(f.group,hit_candidates::Busy);return;}
        auto* r=Find(0,binding.ticket);
        if(!r||binding.shooter!=r->source.shooter||binding.victim!=r->source.victim||
           now<r->at||now-r->at>CandidateMs||!hit_candidates::Valid(f)){
            hit_candidates::Refuse(f.group,hit_candidates::Unbound);return;
        }
        if(r->candidateSequence+r->candidates.size()>=MaxComponents){hit_candidates::Refuse(f.group,hit_candidates::Capacity);return;}
        Component c{};c.kind=Kind::Candidate;c.candidate=f;
        r->candidates.push_back(c);++hit_candidates::counts[hit_candidates::Index(f.group)].captured;
    }
    void Seal(Id now){
        Channel::Deliveries batch;
        std::lock_guard lock(mutex_);
        for(auto& r:rows_)if(!r.sealed&&r.closed&&r.damage&&now>=r.closed&&now-r.closed>=WindowMs&&(!r.queries||now-r.closed>=100)){
            r.sealed=true;
            if(r.overflow)channel_.Rejected(HitKey(r),r.impact,now,"stock component capacity exceeded",batch);
            else r.mainQueued=channel_.Queue(HitKey(r),r.impact,std::move(r.parts),r.at,now,batch);
        }
        for(auto& r:rows_)if(!r.candidates.empty()&&(r.sealed||(now>=r.at&&now-r.at>=enemy_wounds::LifetimeMs))){
            for(const auto& c:r.candidates){
                if(!r.mainQueued){hit_candidates::Refuse(c.candidate.group,hit_candidates::Expired);continue;}
                auto key=HitKey(r);key.child=0xffff0000u|++r.candidateSequence;
                channel_.Queue(key,r.impact,{c},r.at,now,batch);
            }
            r.candidates.clear();
        }
    }
};
inline Owner owner(channel,true);

// Retail copies this specific query's user data before returning. The completion receives
// those same bytes, including the originating stock clock, both native handles and geometry.
struct QueryKey {std::array<std::uint8_t,0xc5> bytes{};bool operator==(const QueryKey&)const=default;};
class QueryOrigins {
    struct Entry {QueryKey data;Id ticket,at;bool ambiguous;};
    std::mutex mutex_;std::vector<Entry> rows_;
public:
    void Submitted(const QueryKey& data,Id ticket,Id now){
        std::lock_guard lock(mutex_);
        std::erase_if(rows_,[&](const Entry& r){return now>=r.at&&now-r.at>=enemy_wounds::LifetimeMs;});
        auto it=std::find_if(rows_.begin(),rows_.end(),[&](const Entry& e){return e.data==data;});
        if(it!=rows_.end()){it->ambiguous=true;it->at=now;return;}
        if(rows_.size()<256)rows_.push_back({data,ticket,now,false});
    }
    Id Take(const QueryKey& data,Id now){
        std::lock_guard lock(mutex_);for(auto& e:rows_)if(e.data==data){
            if(e.ambiguous||now<e.at||now-e.at>=enemy_wounds::LifetimeMs)return 0;
            e.ambiguous=true;return e.ticket;}
        return 0;
    }
};
inline QueryOrigins queries;
}
