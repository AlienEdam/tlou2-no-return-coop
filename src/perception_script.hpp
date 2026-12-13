#pragma once
#include "perception_native.hpp"
#include "awareness.hpp"
#include "guest_combat.hpp"
#include "coop_revive_target.hpp"
#include "melee_query.hpp"
#include "runner_approach.hpp"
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

    bool Release(EnemySense& slot,NativePreference& api){
        if(slot.preference.component&&!slot.preference.Release(api))return false;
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
    // Runs on every admitted script frame so a result is consumed before the
    // retail two-frame collision buffer reuses its ticket. Sensing below is slower.
    void Frame(enemies::Game& game,bool activeHost,Id scope,Id now){
        ready_=false;submittedThisFrame_=0;
        if(!activeHost&&!hasRay_&&!hasPreference_){scope_=0;playerSample_=0;owners_={};return;}
        const bool reset=!activeHost||scope!=scope_;
        if(!CanUseProcessManager(enemies::base)){++lockWait;return;}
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
        if(!ready_||index>=slots_.size()||!link.host)return;
        const auto family=enemy_animation::Family(binding.actor);if(!family)return;
        auto& s=slots_[index];NativePreference api{game};
        const Key key{link.hostBoot,link.joinBoot,npc.id,v.key.spawner,v.key.run,v.key.encounter,v.key.book,npc.handle.generation,v.key.occurrence};
        if(s.key!=key||s.npc!=npc||s.p1!=eyes.owners[0]||s.p2!=eyes.owners[1]){
            if(!Release(s,api))return;
            s={};s.key=key;s.npc=npc;s.p1=eyes.owners[0];s.p2=eyes.owners[1];
        }
        // A patient or rescue episode overrides the usual proximity/aggro preference.
        // A fresh down transition releases a retained patient immediately, before throttling.
        const bool changed=s.lastDown!=down;s.lastDown=down;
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
        if(!Players(eyes,now)||!current())return;
        Vec origin{};float yaw{};
        if(!Root(binding.actor,origin,yaw))return;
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
        if(!std::isfinite(d1)||!std::isfinite(d2)){Release(s,api);return;}
        if(d2>24.f&&!(closeHost&&(d1<=2.f||holdsHost))){
            record(-1,-1,0,true);Release(s,api);return;
        }
        Id target{},seen1{},seen2{};
        const bool haveTarget=nr_enemy::Adapter(enemies::base,game.context).Target(binding,target);
        const auto move=melee_query::Read(game,npc.id);
        const int role=target==p1.id?1:target==p2.id?2:target?3:0;
        if(!haveTarget||!move.valid||!Query(game,CanSee,{npc.id,p1.id},seen1)||!Query(game,CanSee,{npc.id,p2.id},seen2)){
            if(!game.Faulted())record(haveTarget?role:-1,-1,move.valid?move.move:0,false);
            ++refused;return;
        }
        ++samples;
        if(target==p1.id)++sampledP1;else if(target==p2.id)++sampledP2;else if(target)++sampledOther;else ++sampledNone;
        const unsigned seen=(seen1?1u:0u)|(seen2?2u:0u);
        record(role,seen,move.move,false);
        if(holdsHost&&role==1)++(api.humanHost?humanHostReadbacks:hostTargetReadbacks);
        const auto hostChoice=CloseHostApproach(closeHost,holdsHost,role,seen1!=0,move.move,d1,d2);
        if(hostChoice==HostApproach::HoldMove)return;
        if(hostChoice!=HostApproach::Original){
            if(!Available(game,npc.id,move)||!current()){++heldAction;return;}
            if(hostChoice==HostApproach::Prefer){
                if(s.preference.Tracks(p2)&&!Release(s,api))return;
                if(!current())return;
                api.selectingHost=true;
                const auto decision=s.preference.Select(api,npc,p2,p1,now);
                hasPreference_|=s.preference.component!=0;
                if(decision==PreferenceResult::Acquired)++(api.humanHost?humanHostVerified:hostVerified);
                else if(decision==PreferenceResult::Refused)++refused;
                return;
            }
            if(!Release(s,api))return;
        }
        if(d2>24.f){Release(s,api);return;}
        const bool reach=nr_runner::FacingReach(nr_runner::Sub(players_[1],origin),yaw);
        const bool sighted=nr_runner::Runner(v.key.spawner)||family==2;
        const bool cone=sighted&&(reach||nr_runner::ViewCone(origin,players_[1],yaw));
        const bool rayCurrent=cone&&CurrentRay(s.answered,key,p2.id,p2.handle.generation,origin,players_[1],now,reach?320:450,reach?.16f:1.f);
        const bool clear=rayCurrent&&s.answered.clear,blocked=rayCurrent&&!s.answered.clear;
        const auto close=CloseTarget(s.closeOwned,sighted&&(!target||target==p1.id||target==p2.id),seen2!=0,clear,blocked,reach,d1,d2);
        const unsigned evidence=(loud_[0]?1u:0u)|(loud_[1]?2u:0u)|(clear?4u:0u)|(blocked?8u:0u)|(reach?16u:0u);
        if(runner_trace::Runner(npc.id))runner_trace::Push(runner_trace::Kind::Target,role,npc.id,target,move.move,
            {d1,d2,static_cast<float>(seen),static_cast<float>(aware),s.preference.component?1.f:0.f,
             static_cast<float>(sharedAware),static_cast<float>(evidence),static_cast<float>(close)});
        if(!Available(game,npc.id,move)){++heldAction;Release(s,api);return;}
        if((!seen2||reach)&&cone&&!s.ray.pending&&submittedThisFrame_<4&&current()&&
           KickRay(game,enemies::base,s.ray,key,npc.id,p2.id,p2.handle.generation,origin,players_[1],now)){
            ++submittedThisFrame_;++raySubmitted;hasRay_=true;
        }
        const unsigned independentlyAware=IndependentAwareness(aware,sharedAware);
        const bool perceived1=Perceived(seen1!=0,false,loud_[0],(independentlyAware&1)!=0,d1);
        const bool perceived2=Perceived(seen2!=0,clear,loud_[1],(independentlyAware&2)!=0,d2);
        if(perceived2)++sawGuest;
        if(perceived2&&!(aware&2)&&s.threat.Alert(key,p2.id,p2.handle.generation,now,true,target==p2.id,seen1!=0,d1,d2)&&current()){
            Id result{};
            if(Query(game,r15_awareness::Pins[2],{npc.id,p2.id,3},result)&&current()&&
               Query(game,r15_awareness::Pins[0],{npc.id,p2.id},result)&&result){aware|=2;++alerts;}
        }
        if(game.Faulted()||!current())return;
        if(reach&&blocked){++closeOccluded;Release(s,api);return;}
        if(close==CloseDecision::Release){Release(s,api);return;}
        if(close!=CloseDecision::PreferGuest&&nr_runner::ChooseOpponent(perceived1,perceived2,d1,d2,s.preference.component!=0)!=2){
            if(now>=s.preference.until)Release(s,api);
            return;
        }
        const auto decision=s.preference.Select(api,npc,p1,p2,now);
        hasPreference_|=s.preference.component!=0;
        if(close==CloseDecision::PreferGuest&&(decision==PreferenceResult::Acquired||decision==PreferenceResult::Renewed)){
            if(!s.closeOwned)++closeAcquired;
            s.closeOwned=true;
        }else if(!s.preference.component)s.closeOwned=false;
        if(decision==PreferenceResult::Acquired)++confirmed;
        else if(decision==PreferenceResult::Stock)++externalPreference;
        else if(decision==PreferenceResult::Refused)++refused;
    }
};
inline HostTargeting host;
}
