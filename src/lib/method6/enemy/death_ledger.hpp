#pragma once
#include "activity.hpp"
#include "combat_observer.hpp"
namespace nr_death {
using Clock=std::uint64_t;
using Ref=nr_combat_capture::ActorRef;
struct Shot {
    nr_enemy::Link link{};nr_enemy::Key key{};Ref actor{};std::uint64_t request{},weapon{};float amount{};unsigned kind{};Clock at{};
    nr_impact::Contact contact{};nr_combat_capture::Identity shooter{};bool presented{},head{};float priorHealth{};
};
class LocalPrediction {
    struct Victim {nr_enemy::Key key{};Ref ref{};float sampled{},remaining{};Clock at{};};
    SRWLOCK lock_=SRWLOCK_INIT;nr_enemy::Link scene_{};std::array<Victim,128> victims_{};
public:
    bool Hit(const nr_combat_capture::LocalBullet& h,Clock now){
        if(h.link.host||!h.key||!h.victim.identity||!h.component||!h.link.Fresh(now)||!(h.hp>0)||!std::isfinite(h.hp))return false;
        const float damage=h.hasEffective?h.effective:h.requested;
        if(!std::isfinite(damage)||!(damage>0))return false;
        AcquireSRWLockExclusive(&lock_);
        if(!scene_.Same(h.link)){victims_={};scene_=h.link;}
        Victim* slot=nullptr;auto* oldest=&victims_[0];
        for(auto& v:victims_){if(v.key==h.key){slot=&v;break;}if(v.at<oldest->at)oldest=&v;}
        if(!slot)slot=oldest;
        if(slot->key!=h.key||slot->ref.identity!=h.victim.identity||slot->ref.entry!=h.victim.entry||
           now<slot->at||now-slot->at>650||h.hp>slot->sampled+.01f)*slot={h.key,h.victim,h.hp,h.hp,now};
        const float hp=(std::min)(h.hp,slot->remaining);
        const bool pending=hp+.01f<h.hp;
        const bool lethal=hp>0&&(h.lethal||((!h.queried||pending)&&damage>=hp));
        slot->remaining=lethal||hp<=0?0.f:(std::max)(.01f,hp-damage);slot->sampled=h.hp;slot->at=now;
        ReleaseSRWLockExclusive(&lock_);return lethal;
    }
};
inline LocalPrediction prediction;
class Ledger {
    SRWLOCK lock_=SRWLOCK_INIT;nr_enemy::Link link_{};
    struct Body {nr_enemy::Key key{};Ref actor{};Shot hostKill{};Clock nativeDeathAt{};};
    std::array<Body,128> bodies_{};
    unsigned hostKillCount_{};
    std::array<Shot,192> shots_{};unsigned next_{};
    std::array<Shot,16> finishers_{},done_{};unsigned finisherCursor_{},doneCursor_{};
public:
    void Link(const nr_enemy::Link& l){
        AcquireSRWLockExclusive(&lock_);if(!l.Same(link_)||l.host!=link_.host){bodies_={};shots_={};finishers_={};done_={};next_=0;hostKillCount_=0;}link_=l;ReleaseSRWLockExclusive(&lock_);
    }
    template<class Targets>void Bodies(const Targets& targets,const nr_enemy::Link& l){
        AcquireSRWLockExclusive(&lock_);
        if(l.Same(link_)&&l.host==link_.host)for(const auto& t:targets)if(t.key&&t.handle&&t.identity){
            Body* place=nullptr;
            for(auto& b:bodies_){if(b.key.spawner==t.key.spawner&&b.key.occurrence==t.key.occurrence){place=&b;break;}if(!place&&!b.key)place=&b;}
            if(place&&(place->key!=t.key||place->actor.entry!=t.handle||place->actor.identity!=t.identity)){
                if(place->hostKill.key)--hostKillCount_;
                *place={t.key,{t.handle,t.identity}};
            }
        }
        ReleaseSRWLockExclusive(&lock_);
    }
    Shot Find(std::uint64_t spawner,std::uint16_t occurrence,const nr_enemy::Link& l){
        Shot out;AcquireSRWLockShared(&lock_);
        if(l.Same(link_)&&l.host==link_.host)for(auto& b:bodies_)if(b.key.spawner==spawner&&b.key.occurrence==occurrence){out.link=l;out.key=b.key;out.actor=b.actor;break;}
        ReleaseSRWLockShared(&lock_);return out;
    }
    bool RecordHostKill(const nr_combat_capture::LocalBullet& hit,float priorHealth,Clock now){
        bool stored=false;AcquireSRWLockExclusive(&lock_);
        if(hit.link.host&&link_.host&&hit.link.Same(link_)&&hit.key)for(auto& b:bodies_)if(b.key==hit.key&&
           b.actor.entry==hit.victim.entry&&b.actor.identity==hit.victim.identity){
            if(!b.hostKill.key){
                b.hostKill={link_,b.key,b.actor,0,hit.weapon,hit.requested,hit.head?nr_impact::HostHeadKill:nr_impact::HostBodyKill,
                    now,hit.hostContact,hit.shooter,true,hit.head,priorHealth};
                ++hostKillCount_;stored=true;
            }
            break;
        }
        ReleaseSRWLockExclusive(&lock_);return stored;
    }
    Shot TakeHostKill(const nr_enemy::Link& l,const nr_enemy::Key& key={}){
        Shot out;AcquireSRWLockExclusive(&lock_);
        if(hostKillCount_&&l.host&&link_.host&&l.Same(link_))for(auto& b:bodies_)
            if(b.hostKill.key&&(!key||b.key==key)){out=b.hostKill;b.hostKill={};--hostKillCount_;break;}
        ReleaseSRWLockExclusive(&lock_);return out;
    }
    void Record(Shot s){
        if(!s.key||!s.request||!s.actor.identity)return;
        AcquireSRWLockExclusive(&lock_);if(link_.Same(s.link)&&link_.host==s.link.host)shots_[next_++%shots_.size()]=s;ReleaseSRWLockExclusive(&lock_);
    }
    Shot Claim(const nr_activity::Event& e,const nr_enemy::Link& l,Clock t){
        Shot out;AcquireSRWLockExclusive(&lock_);
        if(l.Same(link_)&&!l.host&&e.host)for(auto& s:shots_){
            const bool matches=e.kind==nr_activity::Kind::ImpactSurvived?s.kind==nr_impact::DeathMode:
                s.kind==e.mode||(s.kind==nr_impact::DeathMode&&e.mode==1);
            if(s.request==e.request&&matches&&s.key.spawner==e.spawner&&s.key.occurrence==e.occurrence&&
               s.link.Same(l)&&t>=s.at&&t-s.at<=(s.kind==4?13000u:s.kind==nr_impact::DeathMode?6000u:4000u)){out=s;s={};break;}
        }
        ReleaseSRWLockExclusive(&lock_);return out;
    }
    bool ExpiredImpact(const nr_enemy::Link& l,Clock t,Shot& out){
        bool found=false;AcquireSRWLockExclusive(&lock_);
        if(!l.host&&l.Same(link_))for(auto& s:shots_)if(s.kind==nr_impact::DeathMode&&!s.presented&&
            t>=s.at&&t-s.at>=nr_impact::WaitMs){
            if(t-s.at<=nr_impact::WaitMs+500){out=s;found=true;}s.presented=true;if(found)break;
        }
        ReleaseSRWLockExclusive(&lock_);return found;
    }
    void Move(std::uint64_t spawner,std::uint16_t occ,std::uint64_t token,bool host,Clock t){
        AcquireSRWLockExclusive(&lock_);
        if(link_.Fresh(t)&&link_.host==host)for(const auto& b:bodies_)if(b.key.spawner==spawner&&b.key.occurrence==occ){
            Shot s{link_,b.key,b.actor,token,0,0,4,t};
            if(host)finishers_[finisherCursor_++%finishers_.size()]=s;
            else shots_[next_++%shots_.size()]=s;break;
        }
        ReleaseSRWLockExclusive(&lock_);
    }
    Shot HostFinisher(std::uintptr_t health,Clock t){
        Shot found;AcquireSRWLockShared(&lock_);
        for(const auto& s:finishers_)if(s.request&&link_.host&&link_.Fresh(t)&&s.link.Same(link_)&&t>=s.at&&t-s.at<=12000){
            const auto actor=nr_combat_capture::Resolve(s.actor);std::uintptr_t actual{};
            if(actor&&nr_combat_capture::Read(actor+0x610,actual)&&actual==health&&s.at>=found.at)found=s;
        }
        ReleaseSRWLockShared(&lock_);return found;
    }
    void Finished(const Shot& s){AcquireSRWLockExclusive(&lock_);if(s.link.Same(link_))done_[doneCursor_++%done_.size()]=s;ReleaseSRWLockExclusive(&lock_);}
    void DrainFinished(std::array<Shot,16>& batch){AcquireSRWLockExclusive(&lock_);batch=done_;done_={};ReleaseSRWLockExclusive(&lock_);}
    void NativeDeathStarted(const Shot& shot,Clock now){
        AcquireSRWLockExclusive(&lock_);
        if(!link_.host&&shot.link.Same(link_))for(auto& b:bodies_)if(b.key==shot.key&&b.actor.entry==shot.actor.entry&&b.actor.identity==shot.actor.identity){
            b.nativeDeathAt=now;break;
        }
        ReleaseSRWLockExclusive(&lock_);
    }
    bool Pending(std::uint64_t actor,Clock t){
        bool pending=false;AcquireSRWLockShared(&lock_);
        // npc-alive can remain true while an already lethal stock reaction plays.
        // The book continues polling the NPC and can finish a genuinely stuck death after the window.
        if(!link_.host)for(const auto& b:bodies_)if(b.nativeDeathAt&&b.actor.identity.id==actor&&t>=b.nativeDeathAt&&t-b.nativeDeathAt<2500){
            pending=true;break;
        }
        for(auto& s:shots_)if(s.request&&s.actor.identity.id==actor&&t>=s.at&&
            t-s.at<(s.kind==nr_impact::DeathMode&&!s.presented?nr_impact::WaitMs:330u)){pending=true;break;}
        ReleaseSRWLockShared(&lock_);return pending;
    }
};
inline Ledger ledger;
inline std::atomic<std::uint64_t> hostShooterKills{},hostShooterDecisions{},hostShooterReplays{},hostShooterFallbacks{},hostShooterAlreadyDead{},hostShooterHealthReconciles{};
inline std::atomic<std::uint64_t> impactRequests{},hostImpactDeaths{},guestImpactDeaths{},impactSurvived{},impactTimeouts{},impactFallbacks{};
inline std::atomic<std::uint64_t> markers{},confirmed{},fallbacks{},framesSent{},framesDrawn{},framesReceived{},rigMisses{};
}
