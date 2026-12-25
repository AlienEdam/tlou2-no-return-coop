#pragma once
#include "perception_native.hpp"
#include "awareness.hpp"
#include "guest_combat.hpp"
#include "coop_revive_target.hpp"
#include "melee_query.hpp"
#include "runner_approach.hpp"
#include "human_fire_contacts.hpp"
#include "human_state_native.hpp"
#include "lib/method6/enemy/attack_moves.hpp"
#include "lib/method6/enemy/stage_moves.hpp"
#include "lib/method6/enemy/grab_moves.hpp"
#include "lib/method6/enemy/sync_moves.hpp"
#include "lib/method6/enemy/hub_mirror.hpp"

namespace standalone::r17_perception {
using Actor=guest_combat::Actor;
struct NativePreference {
    enemies::Game& game;
    bool selectingHost{},humanHost{};
    static std::uintptr_t Body(const Actor& a){
        const auto body=native_join::native::Resolve(a.handle);
        return a.Matches(body)?body:0;
    }
    static bool Live(const Actor& a){return a.id&&Body(a);}
    static bool ReadPreference(const Actor& a,std::uintptr_t& component,Id& selected){
        const auto body=Body(a);
        return body&&nr_enemy::Read(body+0x3060,component)&&component&&nr_enemy::Read(component+0x30,selected);
    }
    bool PreferPlayer(const Actor& npc,const Actor& desired,std::uintptr_t expected,Id prior){
        std::uintptr_t component{};Id current{},result{};
        if(!Live(desired)||!ReadPreference(npc,component,current)||component!=expected||current!=prior)return false;
        if(selectingHost)++(humanHost?humanHostWrites:hostWrites);else ++requested;
        return Query(game,Prefer,{npc.id,desired.id},result);
    }
    static bool RestorePreference(const Actor& npc,std::uintptr_t component,Id selected,const Actor& previous){
        std::uintptr_t currentComponent{};Id current{};
        const auto restore=previous.id?Body(previous):0;
        if((previous.id&&!restore)||!ReadPreference(npc,currentComponent,current)||component!=currentComponent||current!=selected)return false;
        using Set=void(__fastcall*)(void*,void*);
        __try{reinterpret_cast<Set>(enemies::base+ClearPreference.rva)(reinterpret_cast<void*>(component),reinterpret_cast<void*>(restore));}
        __except(NR_FREEZE_FILTER(157, r15_context::NativeException(GetExceptionCode()))){return false;}
        if(ReadPreference(npc,currentComponent,current)&&currentComponent==component&&current==previous.id)++restored;
        return true;
    }
};
inline bool Root(std::uintptr_t body,Vec& pos,float& yaw){
    nr_enemy::pose::NativePose p{};
    if(!enemy_animation::ReadRoot(body,p))return false;
    pos={p.position[0],p.position[1],p.position[2]};
    const auto& q=p.rotation;
    yaw=std::atan2(2.f*(q[3]*q[1]+q[0]*q[2]),1.f-2.f*(q[1]*q[1]+q[0]*q[0]));
    return nr_runner::Valid(pos)&&std::isfinite(yaw);
}
inline bool HitReaction(Id move){
    return nr_enemy::hub::HitReaction(move)||move==nr_runner::Sid("infected-hr-chest-back-upward-a")||
        move==nr_runner::Sid("infected-hr-hip-back-left-from-right-a")||move==nr_runner::Sid("infected-hr-head-back-center-a");
}
inline bool Available(enemies::Game& game,Id npc,const melee_query::Reading& move){
    namespace ia=nr_enemy::interaction;
    Id finisher{};
    if(!move.valid||!Query(game,InFinisher,{npc},finisher)||finisher)return false;
    if(!move.move)return true;
    if(ia::GrabMove(move.move)||ia::GrabSuccess(move.move))return false;
    if(!move.attacker||!move.defender)return true;
    if(move.attacker!=npc)return move.defender==npc&&!ia::frames::SyncMove(move.move)&&HitReaction(move.move);
    if(ia::AttackMove(move.move)||ia::StageMove(move.move))return true;
    Id loose{};return Query(game,UnsyncedAttack,{npc},loose)&&loose==1;
}
// Read when this human's own contact record of P2 last heard P2.
inline bool HeardPartner(std::uintptr_t body,const Actor& npc,const Actor& p1,const Actor& p2,std::int64_t& tick){
    const auto identity=[](const Actor& a,std::uintptr_t at){return human_fire::ev::Identity{at,a.handle.slot,a.id,a.handle.generation};};
    human_fire::ev::Subject who{identity(npc,body),identity(p1,NativePreference::Body(p1)),identity(p2,NativePreference::Body(p2)),1,1};
    if(!who)return false;
    human_fire::Contacts contacts{};human_fire::Decision row{};
    if(!human_fire::Walk(enemies::base,who,contacts,row)||!row.p2.clocks)return false;
    tick=row.p2.heard;return true;
}
struct HumanTargetSample {
    int target{-1}, seen{-1};
    Id move{};
    HostApproach hostChoice{};
    bool ownsHost{},ownsGuest{},distanceOnly{};
    bool operator==(const HumanTargetSample&)const=default;
};
struct EnemySense {
    Key key{};Actor npc{},p1{},p2{};Id sampled{};
    nr_runner::Threat threat{};Ray ray{},answered{};Preference<Actor> preference{};bool closeOwned{},rescuePreference{};unsigned lastDown{};
    // Only log a new human state when a decision operand changes category.
    std::optional<HumanTargetSample> lastHuman;
    runner_approach::HumanObservations observations{};
    HumanFollowup followup{};
    partner_fire::Notice notice{};
    void CancelObservation(){
        observations={};followup={};
    }
};
class HostTargeting {
    std::array<EnemySense,encounter_join::MaxEnemies> slots_{};
    std::array<Noise,2> noise_{};
    std::array<Vec,2> players_{};
    std::array<bool,2> loud_{};
    std::array<Actor,2> owners_{};
    Id scope_{},playerSample_{};
    bool hasRay_{},hasPreference_{},ready_{};
    unsigned submittedThisFrame_{};

    bool Release(EnemySense& slot,NativePreference& api,PreferenceAudit* audit=nullptr){
        slot.followup.Cancel();
        if(slot.preference.component&&!slot.preference.Release(api,audit))return false;
        if(slot.closeOwned){slot.closeOwned=false;++closeReleased;}
        slot.rescuePreference=false;
        return true;
    }
    template<class Eyes> bool Players(const Eyes& eyes,Id now){
        if(owners_!=eyes.owners){owners_=eyes.owners;noise_={};playerSample_=0;}
        if(playerSample_&&now==playerSample_)return true;
        float yaw{};
        for(unsigned i=0;i<2;++i){
            if(!Root(eyes.bodies[i],players_[i],yaw))return false;
            loud_[i]=noise_[i].Sample(eyes.owners[i].id,eyes.owners[i].handle.generation,players_[i],now);
        }
        playerSample_=now;return true;
    }
public:
    void Forget(unsigned index){
        if(index<slots_.size())slots_[index].CancelObservation();
    }
    void Interrupt(){
        for(auto& s:slots_)if(s.followup.peer)s.CancelObservation();
    }
    // Runs on every admitted script frame so a result is consumed before the
    // retail two-frame collision buffer reuses its ticket. Sensing below is slower.
    void Frame(enemies::Game& game,bool activeHost,Id scope,Id now){
        ready_=false;submittedThisFrame_=0;
        if(!activeHost&&!hasRay_&&!hasPreference_){if(scope_)Interrupt();scope_=0;playerSample_=0;owners_={};return;}
        const bool reset=!activeHost||scope!=scope_;
        if(!CanUseProcessManager(enemies::base)){if(reset)Interrupt();++lockWait;return;}
        NativePreference api{game};
        if(reset){owners_={};playerSample_=0;noise_={};scope_=activeHost?scope:0;}
        if(hasRay_||hasPreference_||reset){
            hasRay_=hasPreference_=false;
            for(auto& s:slots_){
                if(reset||s.key.host==0){
                    const bool released=Release(s,api);
                    if(released)s={};
                    else{s.ray={};s.answered={};s.key={};hasPreference_=true;}
                    continue;
                }
                if(s.preference.component&&(now<s.sampled||now-s.sampled>900))Release(s,api);
                hasPreference_|=s.preference.component!=0;
                if(!s.ray.pending)continue;
                if(!NativePreference::Live(s.npc)||!NativePreference::Live(s.p2)){s.ray={};s.answered={};continue;}
                PollRay(game,enemies::base,s.ray,now);
                if(!s.ray.pending&&s.ray.answered==now){s.answered=s.ray;++rayAnswered;if(s.ray.clear)++rayClear;}
                hasRay_|=s.ray.pending;
            }
        }
        ready_=activeHost&&!game.Faulted();
    }
    template<class Eyes,class Current,class SensesStanding>
    void Sample(unsigned index,enemies::Game& game,const nr_enemy::View& v,const nr_enemy::Link& link,const nr_enemy::Binding& binding,
                const Actor& npc,const Eyes& eyes,unsigned& aware,unsigned sharedAware,Id now,bool ordinary,unsigned down,Current current,SensesStanding sensesStanding){
        if(!ready_||index>=slots_.size()||!link.host){Forget(index);return;}
        const auto family=enemy_animation::Family(binding.actor);if(!family){Forget(index);return;}
        auto& s=slots_[index];NativePreference api{game};
        const Key key{link.hostBoot,link.joinBoot,npc.id,v.key.spawner,v.key.run,v.key.encounter,v.key.book,npc.handle.generation,v.key.occurrence};
        if(s.key!=key||s.npc!=npc||s.p1!=eyes.owners[0]||s.p2!=eyes.owners[1]){
            s.CancelObservation();
            if(!Release(s,api))return;
            s={};s.key=key;s.npc=npc;s.p1=eyes.owners[0];s.p2=eyes.owners[1];
        }
        // A patient or rescue episode overrides the usual proximity/aggro preference.
        // A fresh down transition releases a retained patient immediately, before throttling.
        const bool changed=s.lastDown!=down;s.lastDown=down;
        auto& follow=s.followup;
        if(follow.peer!=v.peerId||now<s.sampled)s.observations={};
        const bool humanPoll=follow.Begin(link.host,ordinary,family,v.peerId,down,changed,now<s.sampled);
        if(!humanPoll||changed){s.observations.pending=0;s.observations.last.reset();}
        if(down||s.rescuePreference){
            const auto patient=[&](const Actor& a){return ((down&1)&&a==s.p1)||((down&2)&&a==s.p2);};
            if(patient(s.preference.prior))s.preference.prior={};
            if((patient(s.preference.selectedPlayer)||(!down&&s.rescuePreference))&&!Release(s,api))return;
            if(down){
                s.ray={};s.answered={};s.threat={};
                if(!changed&&s.sampled&&now>=s.sampled&&now-s.sampled<180)return;
                s.sampled=now;
                if(down==3||!current())return;
                const auto& standing=(down&1)?s.p2:s.p1;
                const auto& injured=(down&1)?s.p1:s.p2;
                const bool sensed=sensesStanding((down&1)?1u:0u);
                if(!current())return;
                if(!sensed){if(s.rescuePreference)Release(s,api);return;}
                api.selectingHost=(down&2)!=0;
                s.preference.Select(api,npc,injured,standing,now);
                if(patient(s.preference.prior))s.preference.prior={};
                s.rescuePreference=s.preference.Tracks(standing);
                hasPreference_|=s.preference.component!=0;
                return;
            }
        }
        if(!changed&&s.sampled&&now>=s.sampled&&now-s.sampled<180)return;
        s.sampled=now;
        const bool capture=humanPoll&&human_state::enabled.load(std::memory_order_relaxed);
        runner_approach::HumanPoll poll{{link.hostBoot,link.joinBoot,npc.id,v.peerId,link.run,link.encounter,
            v.key.book,v.key.occurrence,true,v.key.spawner},npc.handle.generation,now};
        auto& reading=poll.state;
        const auto owner=[&]{return s.preference.Tracks(s.p1)?1u:s.preference.Tracks(s.p2)?2u:0u;};
        reading.aware=aware;reading.shared=sharedAware;reading.priorOwner=owner();reading.closeOwned=s.closeOwned;
        auto* audit=capture?&reading.preference:nullptr;
        const auto finish=[&](std::string_view reason){
            if(reading.requested!=2)follow.Cancel();
            if(humanPoll&&human_fire::observePoll)human_fire::observePoll(binding.actor,poll);
            if(!capture){s.observations={};return;}
            reading.reason=reason;reading.owner=owner();reading.pendingRay=s.ray.pending;
            runner_approach::humanDecisions.Record(s.observations,poll);
        };
        const auto release=[&]{return Release(s,api,audit);};
        if(!Players(eyes,now))return finish("player pose failed");
        if(!current())return finish("stale life");
        Vec origin{};float yaw{};
        if(!Root(binding.actor,origin,yaw))return finish("enemy pose failed");
        const float d1=std::sqrt(nr_runner::Norm2(nr_runner::Sub(players_[0],origin)));
        const float d2=std::sqrt(nr_runner::Norm2(nr_runner::Sub(players_[1],origin)));
        const auto p1=eyes.owners[0],p2=eyes.owners[1];
        const bool closeHost=HostApproachEnabled(ordinary,nr_runner::Runner(v.key.spawner),family);
        api.humanHost=family==2;
        const bool holdsHost=s.preference.Tracks(p1);
        const auto subject=runner_approach::enabled.load(std::memory_order_relaxed)?runner_approach::Identify(link,v,now):std::nullopt;
        const auto record=[&](int target,int seen,Id move,bool distanceOnly){
            if(ordinary&&family==2&&human_state::enabled.load(std::memory_order_relaxed)){
                const HumanTargetSample sample{target,seen,move,CloseHostApproach(closeHost,holdsHost,target,
                    seen>=0&&(seen&1),move,d1,d2),holdsHost,s.preference.Tracks(p2),distanceOnly};
                if(s.lastHuman!=sample&&current()){
                    const runner_approach::Subject human{link.hostBoot,link.joinBoot,npc.id,v.peerId,link.run,link.encounter,
                        v.key.book,v.key.occurrence,true,v.key.spawner};
                    if(runner_approach::humanTargets.Sample(human,now,GetTickCount64(),d1,d2,target,seen,move,
                        sample.ownsGuest,distanceOnly,holdsHost))s.lastHuman=sample;
                }
            }
            if(subject&&current())runner_approach::journal.Sample(*subject,now,GetTickCount64(),d1,d2,target,seen,move,s.preference.Tracks(p2),distanceOnly);
        };
        if(!std::isfinite(d1)||!std::isfinite(d2)){release();return finish("invalid distance");}
        if(humanPoll){poll.d1=std::lround(d1*1000.);poll.d2=std::lround(d2*1000.);}
        const bool human=ordinary&&family==2;
        if(d2>SenseRange&&!human&&!(closeHost&&(d1<=2.f||holdsHost))){
            record(-1,-1,0,true);release();return finish("distance only");
        }
        Id target{},seen1{},seen2{};
        const bool haveTarget=nr_enemy::Adapter(enemies::base,game.context).Target(binding,target);
        const auto move=melee_query::Read(game,npc.id);
        const int role=target==p1.id?1:target==p2.id?2:target?3:0;
        reading.target=haveTarget?role:-1;reading.targetId=haveTarget?target:0;
        reading.moveRead=move.valid?int(move.move!=0):-1;reading.move=move.move;
        const auto sight=[&](Id player,Id& value,int& seen){
            const bool ok=Query(game,CanSee,{npc.id,player},value);
            seen=ok?int(value!=0):-1;return ok;
        };
        if(!haveTarget||!move.valid||!sight(p1.id,seen1,reading.see1)||!sight(p2.id,seen2,reading.see2)){
            if(!game.Faulted())record(haveTarget?role:-1,-1,move.valid?move.move:0,false);
            ++refused;return finish("read failed");
        }
        ++samples;
        if(target==p1.id)++sampledP1;else if(target==p2.id)++sampledP2;else if(target)++sampledOther;else ++sampledNone;
        const unsigned seen=(seen1?1u:0u)|(seen2?2u:0u);
        record(role,seen,move.move,false);
        if(holdsHost&&role==1)++(api.humanHost?humanHostReadbacks:hostTargetReadbacks);
        const auto hostChoice=CloseHostApproach(closeHost,holdsHost,role,seen1!=0,move.move,d1,d2);
        const auto available=[&]{
            const auto ok=Available(game,npc.id,move);
            reading.available=ok?1:game.Faulted()?-1:0;return ok;
        };
        if(hostChoice==HostApproach::HoldMove)return finish("P1 move");
        if(hostChoice!=HostApproach::Original){
            if(!available()||!current()){++heldAction;return finish(reading.available==1?"stale life":"P1 unavailable");}
            if(hostChoice==HostApproach::Prefer){
                if(s.preference.Tracks(p2)&&!release())return finish("release failed");
                if(!current())return finish("stale life");
                api.selectingHost=true;
                reading.requested=1;
                const auto decision=s.preference.Select(api,npc,p2,p1,now,audit);
                hasPreference_|=s.preference.component!=0;
                if(decision==PreferenceResult::Acquired)++(api.humanHost?humanHostVerified:hostVerified);
                else if(decision==PreferenceResult::Refused)++refused;
                return finish("close P1");
            }
            if(!release())return finish("release failed");
        }
        const float range=PartnerRange(human,seen2!=0);
        if(d2>range){if(DropDistant(human,now,s.preference.until))release();return finish("P2 distant");}
        const bool reach=nr_runner::FacingReach(nr_runner::Sub(players_[1],origin),yaw);
        const bool sighted=nr_runner::Runner(v.key.spawner)||family==2;
        const bool cone=sighted&&(reach||nr_runner::ViewCone(origin,players_[1],yaw));
        const bool rayCurrent=cone&&CurrentRay(s.answered,key,p2.id,p2.handle.generation,origin,players_[1],now,reach?320:450,reach?.16f:1.f);
        const bool clear=rayCurrent&&s.answered.clear,blocked=rayCurrent&&!s.answered.clear;
        reading.reach=reach;
        reading.ray=!cone?"skipped":clear?"clear":blocked?"blocked":s.ray.pending?"pending":
            s.ray.posted&&!s.ray.answered?"unanswered":s.answered.answered?"stale":"none";
        const auto close=CloseTarget(s.closeOwned,sighted&&(!target||target==p1.id||target==p2.id),seen2!=0,clear,blocked,reach,d1,d2);
        const unsigned evidence=(loud_[0]?1u:0u)|(loud_[1]?2u:0u)|(clear?4u:0u)|(blocked?8u:0u)|(reach?16u:0u);
        if(runner_trace::Runner(npc.id))runner_trace::Push(runner_trace::Kind::Target,role,npc.id,target,move.move,
            {d1,d2,static_cast<float>(seen),static_cast<float>(aware),s.preference.component?1.f:0.f,
             static_cast<float>(sharedAware),static_cast<float>(evidence),static_cast<float>(close)});
        if(!available()){++heldAction;release();return finish("unavailable");}
        if((!seen2||reach)&&cone&&!s.ray.pending&&submittedThisFrame_<4&&current()&&
           KickRay(game,enemies::base,s.ray,key,npc.id,p2.id,p2.handle.generation,origin,players_[1],now)){
            ++submittedThisFrame_;++raySubmitted;hasRay_=true;
        }
        const unsigned independentlyAware=IndependentAwareness(aware,sharedAware);
        auto fire=partner_fire::Cause::None;
        if(human){
            std::int64_t tick{};
            const bool read=HeardPartner(binding.actor,npc,p1,p2,tick);
            s.notice.Heard(read,tick,now,partner_fire::shotAt.load(std::memory_order_relaxed),p2.handle.generation);
            fire=s.notice.Now(now,partner_fire::hits.At(scope_,npc.id,npc.handle.generation,p2.handle.generation),(independentlyAware&2)!=0);
            reading.fire=partner_fire::Names[unsigned(fire)];
        }
        const bool sensed2=Perceived(seen2!=0,clear,loud_[1],(independentlyAware&2)!=0,d2);
        const bool fired=!sensed2&&fire!=partner_fire::Cause::None;
        // Gunfire alone must not beat a P1 this human also knows and who is closer.
        const bool perceived1=Perceived(seen1!=0,false,loud_[0],(independentlyAware&1)!=0,d1)||(fired&&(independentlyAware&1));
        const bool perceived2=sensed2||fired;
        if(perceived2)++sawGuest;
        if(perceived2&&!(aware&2)&&s.threat.Alert(key,p2.id,p2.handle.generation,now,true,target==p2.id,seen1!=0,d1,d2)&&current()){
            Id result{};
            if(Query(game,r15_awareness::Pins[2],{npc.id,p2.id,3},result)&&current()&&
               Query(game,r15_awareness::Pins[0],{npc.id,p2.id},result)&&result){aware|=2;++alerts;}
        }
        if(game.Faulted())return finish("query failed");
        if(!current())return finish("stale life");
        if(reach&&blocked){++closeOccluded;release();return finish("blocked");}
        if(close==CloseDecision::Release){release();return finish("leave close P2");}
        if(close!=CloseDecision::PreferGuest&&nr_runner::ChooseOpponent(perceived1,perceived2,d1,d2,KeepsPartner(s.preference.component!=0,fired),range)!=2){
            if(now>=s.preference.until)release();
            return finish(perceived2?"distance margin":"P2 undetected");
        }
        reading.requested=2;
        const auto decision=s.preference.Select(api,npc,p1,p2,now,audit);
        if(humanPoll){
            const HumanChallenge challenge{role,static_cast<int>(seen),move.move,d1,d2,
                s.closeOwned||close==CloseDecision::PreferGuest,reach,blocked};
            reading.retry=CheckPreference<false>(follow.challenge,challenge,now,decision,s.preference,api,npc,p1,p2,current);
            follow.mismatch.Advance(now,decision,s.preference.component,role==1&&s.preference.Tracks(p2));
            if(follow.mismatch.acquired)poll.mismatchMs=now-follow.mismatch.acquired;
        }
        hasPreference_|=s.preference.component!=0;
        if(close==CloseDecision::PreferGuest&&(decision==PreferenceResult::Acquired||decision==PreferenceResult::Renewed)){
            if(!s.closeOwned)++closeAcquired;
            s.closeOwned=true;
        }else if(!s.preference.component)s.closeOwned=false;
        if(decision==PreferenceResult::Acquired)++confirmed;
        else if(decision==PreferenceResult::Stock)++externalPreference;
        else if(decision==PreferenceResult::Refused)++refused;
        finish(close==CloseDecision::PreferGuest?"close P2":"prefer P2");
    }
};
inline HostTargeting host;
}
