// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_performers.hpp"
#include "coop_revive_play_pins.hpp"
#include <sstream>

namespace standalone::coop_revive_play::performers {
enum GestureCall {Allocate,Play,Phase,Speed};
inline constexpr std::array<retail::Binding,4> GestureNatives{{
    {{"alloc-gesture-play-params",0x210ced0,0xe7,0xf93572faac1eefa0ULL},{"alloc-gesture-play-params registration",0x26ef70,0x50,0x976d207c27f23ea2ULL}},
    {{"gesture_",0x210d170,0x54d,0xa126d7899cb21c49ULL},{"gesture_ registration",0x26f060,0x50,0x52a0f18db60d3f08ULL}},
    {{"gesture-get-phase",0x210cfc0,0xf9,0x5d304c5f182f60beULL},{"gesture-get-phase registration",0x26efc0,0x50,0x9795b1550655d3f1ULL}},
    {{"set-animation-speed",0x187fb80,0x19c,0x1d6c535f5e0d6cd6ULL},{"set-animation-speed registration",0x208bb0,0x50,0xe6d6cea6c7e0b956ULL}}
}};
inline constexpr Id StockPatient=Sid("t2r-ally-revive-on-stomach--ellie"),StockHelper=Sid("t2r-ally-revive-on-stomach--jesse");
struct ReachAsset {Id clip,gesture;};
inline constexpr ReachAsset Reaches[]{
    {Sid("ellie-scav-tense-crouch-pickup-0cm-right-arm--move-fw-part"),Sid("ellie-scav-tense-crouch-pickup-0cm-right-arm--move-fw-part--gesture")},
    {Sid("ellie-scav-tense-crouch-pickup-60cm-right-arm--move-fw-part"),Sid("ellie-scav-tense-crouch-pickup-60cm-right-arm--move-fw-part--gesture")}
};
inline Show show;
inline std::atomic<Id> stockStarts[2]{},reachStarts[2]{},passiveStarts[2]{},armsHeld[2]{},exits{},cancelled{},stockRejected{},helperRestores{};
inline std::atomic<Id> patientStandRequests[2]{},patientStandReadbacks[2]{};
inline std::atomic<Id> patientMovementExits[2]{};
inline std::optional<retail::Native> helperBefore;
inline std::array<std::array<float,3>,2> exitOrigin{};
inline std::array<Body,2> Bodies(const Seats& s){
    std::array<Body,2> out{};
    for(unsigned i=0;i<2;++i)if(s.Current(i))out[i]={s.object[i],s.player[i].handle.slot,s.player[i].id,s.player[i].handle.generation};
    return out;
}
// This accessor uses the performer's own resident tables and the game's exact
// ProcessAnimSegment hierarchy test. No cross-character or global-asset fallback.
inline constexpr retail::Pin ResolvePin{"animation controller's registered clip",0x1444a80,0x43,0xe75bbd4e7b8b07d2ULL};
inline std::uintptr_t ResolveClip(std::uintptr_t controller,Id name){
    using Resolve=void*(__fastcall*)(std::uintptr_t,void*,Id);
    alignas(16) std::array<std::uintptr_t,4> result{};
    __try{
        const auto resolve=reinterpret_cast<Resolve>(verified+ResolvePin.rva);
        return resolve(controller,result.data(),name)==result.data()?result[2]:0;
    }__except(NR_FREEZE_FILTER(27,EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
inline float Resident(std::uintptr_t body,Id name){
    std::uintptr_t controller{},instance{},skeleton{},hierarchy{},data{};
    unsigned bodyHierarchy{},clipHierarchy{};std::uint16_t frames{};float fps{};Id found{};
    if(!verified||!body||!name||!mem::Read(body+0x1b8,controller)||!controller||
       !mem::Read(body+0x1c0,instance)||!instance||!mem::Read(instance+0x28,skeleton)||!skeleton||
       !mem::Read(skeleton+0x50,hierarchy)||!hierarchy||!mem::Read(hierarchy+4,bodyHierarchy)||!bodyHierarchy)return 0;
    const auto art=ResolveClip(controller,name);
    if(!art||!mem::Read(art+0x18,found)||!mem::Read(art+0x38,data)||!data||!mem::Read(data+4,clipHierarchy)||
       !mem::Read(data+0x22,frames)||!mem::Read(data+0x1c,fps))return 0;
    return Qualified(name,found,bodyHierarchy,clipHierarchy,frames,fps);
}
struct NativeCast {
    const Script& api;const Seats& seats;void* vm;
    bool Live(const Pair& p,unsigned i)const{
        const auto& b=p.seats[i];
        return seats.Current(i)&&b.object==seats.object[i]&&b.sid==seats.player[i].id&&
            b.generation==seats.player[i].handle.generation&&b.slot==seats.player[i].handle.slot;
    }
    bool Invoke(GestureCall call,std::initializer_list<Id> args,Id& result)const{
        Id output[2]{};
        if(!verified||!vm||!r15_context::OwnsIdleFrame()||!nr_enemy::GuardedNative(
            reinterpret_cast<nr_enemy::Native>(verified+GestureNatives[call].entry.rva),output,args.size(),args.begin(),vm))return false;
        result=output[0];return true;
    }
    bool Rate(Id actor,Id name,int layer,float speed)const{
        Id result{};return Invoke(Speed,{actor,std::bit_cast<std::uint32_t>(speed),static_cast<Id>(static_cast<std::int64_t>(layer)),name},result);
    }
    void ArmRate(const Show& s,float speed)const{
        const auto i=s.pair.Helper();if(!Live(s.pair,i)||!s.clip)return;
        // The stock speed event only addresses this exact clip on this layer.
        for(int layer:{-1,3,4,5,6,7,8,1,0})Rate(s.pair.seats[i].sid,s.clip,layer,speed);
    }
    template<class Work> bool On(const Pair& p,unsigned i,Work work)const{
        if(!Live(p,i))return false;
        if(input::IsLocalContext(seats.object[i]))return work();
        equipment::Context scope;return equipment::InScope(scope,seats.object[i],[&]{return Live(p,i)&&work();});
    }
    void CaptureStance(const Pair& p)const{
        std::optional<retail::Native> measured;
        const bool sampled=On(p,p.Helper(),[&]{measured=Stance(vm);return measured.has_value();});
        helperBefore=sampled?measured:std::nullopt;
    }
    bool PatientMoveInput(unsigned i)const{
        if(i!=0)return false;
        constexpr Id move=Sid("move");Id active{};
        return input::Invoke(input::Command,vm,&move,active)&&active==1;
    }
    bool StandPatient(const Pair& p,unsigned i,bool request,PatientStance& stance)const{
        return On(p,i,[&]{
            const auto& root=seats.root[i].v;
            const auto result=stance.Advance(Stance(vm),retail::Stand,request,root[0],root[2],
                [&]{return PatientMoveInput(i);},[&]{
                    if(!Control(vm,retail::Stand))return false;
                    ++patientStandRequests[i];return true;
                });
            if(result==RiseResult::Standing)++patientStandReadbacks[i];
            if(result==RiseResult::Moving)++patientMovementExits[i];
            return result!=RiseResult::Waiting;
        });
    }
    void RestoreHelper(const Show& s)const{
        const auto& p=s.pair;
        if(helperBefore&&((s.mode==Mode::StockPair&&!s.authored)||s.helperAdjusted)&&On(p,p.Helper(),[&]{
            const auto current=Stance(vm);
            return current&&(current==helperBefore||Control(vm,*helperBefore));
        }))++helperRestores;
        helperBefore.reset();
    }
    bool BasePose(const Pair& p,unsigned i,retail::Native stance,bool& adjusted)const{
        return On(p,i,[&]{
            if(Stance(vm)==stance)return true;
            if(!Control(vm,stance))return false;
            adjusted=true; // an accepted command may transition on the subsequent frame
            // player-force-* is a void command. The scoped actor's own posture
            // proves whether it actually took effect before we claim its pose.
            return Stance(vm)==stance;
        });
    }
    static Id Stock(const Pair& p,unsigned i){return p.patient==i?StockPatient:StockHelper;}
    bool TracksReady(Show& s)const{
        const auto assets=revive_tracks::Assets();
        for(unsigned i=0;i<2;++i){
            if(!Live(s.pair,i))return false;
            std::uintptr_t fg{},rig{};
            if(!mem::Read(s.pair.seats[i].object+0x1c0,fg)||!fg||!mem::Read(fg+0x28,rig))return false;
            s.rootScale[i]=revive_tracks::PlacementScale(verified,rig,assets.clips.front());
            if(!(s.rootScale[i]>0.f))return false;
        }
        return true;
    }
    void EmptyHands(Show& s)const{
        const auto helper=s.pair.Helper();
        On(s.pair,helper,[&]{
            const auto item=equipment::Selected(seats.player[helper].handle,seats.object[helper]);
            if(!item.valid||item.switching||!item.id)return false;
            const Id args[]{0,0};Id result{};
            if(!equipment::Invoke(equipment::InstantHolster,vm,2,args,result))return false;
            const auto current=equipment::Selected(seats.player[helper].handle,seats.object[helper]);
            if(current.valid&&!current.id)s.savedWeapon=item.id;
            return true;
        });
    }
    void ReturnWeapon(const Show& s)const{
        if(!s.savedWeapon||s.pair.Helper()!=0)return; // the owner's inventory supplies the observer's normal loadout
        On(s.pair,0,[&]{
            const auto current=equipment::Selected(seats.player[0].handle,seats.object[0]);Id result{};
            if(!current.valid||current.switching||current.id||!equipment::Invoke(equipment::Has,vm,1,&s.savedWeapon,result)||result!=1)return false;
            const Id args[]{s.savedWeapon,0,1};return equipment::Invoke(equipment::InstantDraw,vm,3,args,result);
        });
    }
    bool BeginTracks(Show& s)const{
        const auto choice=coop_revive::AttemptChoice(s.pair.attempt);
        if(!revive_tracks::Standing(choice))return false;
        const auto plan=revive_tracks::Prepare(revive_tracks::Assets());
        if(!plan||!TracksReady(s)){++revive_tracks::refused;return false;}
        for(unsigned i=0;i<2;++i)s.origin[i]=BodyRoot(seats.root[i]);
        s.anchor=s.origin[s.pair.patient];s.anchor.yaw=revive_tracks::FacingYaw(choice);
        if(s.mode==Mode::Reach)ArmRate(s,1.f);
        s.authored=plan;s.visualHold={};s.mode=Mode::StockPair;s.began=s.frameTime;s.next=0;
        s.exitLength=static_cast<Id>(std::lround(plan->duration[revive_tracks::Finish]*1000.f));
        EmptyHands(s);++revive_tracks::starts[s.pair.Helper()];return true;
    }
    bool BeginPair(Show& s,unsigned progress)const{
        CaptureStance(s.pair);
        if(coop_revive::AttemptChoice(s.pair.attempt))return BeginTracks(s);
        if(!Live(s.pair,0)||!Live(s.pair,1)||!helperBefore||helperBefore==retail::Prone)return false;
        for(unsigned i=0;i<2;++i){
            const auto clip=Stock(s.pair,i);
            const float resident=Resident(s.pair.seats[i].object,clip);
            if(std::abs(resident-9.f)>.04f||std::abs(api.Seconds(s.pair.seats[i].sid,clip)-resident)>.05f){++stockRejected;return false;}
        }
        const auto anchor=Reference(seats,s.pair.patient==1,false);
        if(!anchor)return false;
        const float phase=ExpectedPhase(progress);
        for(unsigned i=0;i<2;++i){
            Pose expected{};const auto& pos=seats.root[i].v;
            if(!api.Aligned(s.pair.seats[i].sid,Stock(s.pair,i),*anchor,phase,expected)||
               std::hypot(std::hypot(expected.position[0]-pos[0],expected.position[1]-pos[1]),expected.position[2]-pos[2])>.85f)return false;
        }
        const bool played=BeginBoth([&](unsigned order){const auto i=order?s.pair.patient:s.pair.Helper();return api.PlayLayer(s.pair.seats[i].sid,Stock(s.pair,i),&*anchor,phase,
            .18f,[&]{return Live(s.pair,0)&&Live(s.pair,1);});},[&](unsigned order){const auto i=order?s.pair.patient:s.pair.Helper();
                if(Live(s.pair,i))api.Fade(s.pair.seats[i].sid,Stock(s.pair,i),.12f);
            });
        if(!played)return false;
        ++stockStarts[s.pair.Helper()];s.next=0;return true;
    }
    bool MaintainPair(Show& s,unsigned progress,Id now)const{
        if(!Live(s.pair,0)||!Live(s.pair,1))return false;
        if(s.authored){s.progress=progress;if(now<s.next)return true;s.next=now+100;return TracksReady(s);}
        if(s.next&&now<s.next)return true;
        const bool first=!s.next;
        s.next=now+100;
        for(unsigned i=0;i<2;++i){
            const auto name=Stock(s.pair,i);const auto who=s.pair.seats[i].sid;
            const auto phase=api.CurrentPhase(who,name);
            // animate_ may enqueue until the next animation job; its acknowledged
            // native start gets one update. A missing clip thereafter releases both.
            if(!first&&(!phase||*phase<.01f||*phase>(HoldFrame+10.f)/StockFrames))return false;
            const float target=ExpectedPhase(progress);
            const float rate=phase&&*phase>=float(HoldFrame)/StockFrames?0.f:
                std::clamp(HoldSpeed+(phase?9.f*(target-*phase):0.f),0.f,1.25f);
            if(first||std::abs(s.rate[i]-rate)>.015f){
                if(!Rate(who,name,2,rate))return false;
                s.rate[i]=rate;
            }
        }
        return true;
    }
    void LeavePair(const Show& s)const{
        if(s.authored){revive_tracks::drawing.Release(s.frameTime,false);ReturnWeapon(s);return;}
        for(unsigned i=0;i<2;++i)if(Live(s.pair,i)){
            const auto who=s.pair.seats[i].sid,name=Stock(s.pair,i);Rate(who,name,2,1.f);api.Fade(who,name,.18f);
        }
    }
    bool ExitMovement(const Show& s)const{
        constexpr Id move=Sid("move");Id result{};
        if(input::Invoke(input::Command,vm,&move,result)&&result==1)return true;
        for(unsigned i=0;i<2;++i){
            if(!Live(s.pair,i))return true;
            const auto& o=exitOrigin[i];const auto& p=seats.root[i].v;
            if(std::hypot(p[0]-o[0],p[2]-o[2])>.30f)return true;
        }
        return false;
    }
    bool Finish(Show& s)const{
        if(s.authored){
            if(!TracksReady(s))return false;
            for(unsigned i=0;i<2;++i)std::copy_n(seats.root[i].v.begin(),3,exitOrigin[i].begin());
            if(ExitMovement(s))return false;
            if(s.reacquired)EmptyHands(s);
            ++revive_tracks::finishes;return true;
        }
        for(unsigned i=0;i<2;++i){
            if(!Live(s.pair,i)||!Rate(s.pair.seats[i].sid,Stock(s.pair,i),2,ExitSpeed))return false;
            std::copy_n(seats.root[i].v.begin(),3,exitOrigin[i].begin());
        }
        if(ExitMovement(s))return false;
        return true;
    }
    bool StartArm(Show& s,Id now)const{
        s.armSeen=0;
        const auto helper=s.pair.Helper();const auto& b=s.pair.seats[helper];
        while(s.attempt<std::size(Reaches)&&Live(s.pair,helper)){
            const auto item=Reaches[s.attempt++];const float duration=Resident(b.object,item.clip);
            if(duration<.25f||duration>6.f||std::abs(api.Seconds(b.sid,item.clip)-duration)>.06f)continue;
            Id allocation{},result{};std::array<std::uint8_t,0x90> readable{};
            if(!Invoke(Allocate,{},allocation)||!mem::Read(allocation,readable)||!mem::Write(allocation+0x20,std::uint16_t{})||
               !Live(s.pair,helper)||!Invoke(Play,{b.sid,item.gesture,allocation},result))continue;
            // gesture_ is void in retail. Never interpret its script tag as an actor or an instance.
            s.mode=Mode::Reach;s.clip=item.clip;s.gesture=item.gesture;s.grabAt=now+static_cast<Id>(duration*300.f);
            s.next=s.grabAt;s.held=false;s.phaseProbes=0;s.lastArmPhase=-1.f;++reachStarts[helper];return true;
        }
        s.mode=Mode::Stance;s.clip=s.gesture=s.next=0;return false;
    }
    void BeginFallback(Show& s,Id /*now*/,unsigned /*progress*/)const{
        s.authored.reset();s.savedWeapon=0;s.retryAt=s.frameTime+200;
        ++passiveStarts[s.pair.patient];s.attempt=0;s.armSeen=0;s.remoteBase=false;
    }
    void MaintainFallback(Show& s,Id now)const{
        const auto choice=coop_revive::AttemptChoice(s.pair.attempt);
        if(revive_tracks::Standing(choice)&&now>=s.retryAt){s.retryAt=now+200;if(BeginTracks(s))return;}
        // No receiving layer has taken ownership. Let the patient's original fall,
        // crawl, or held down pose continue on the physical player and its replica.
        ++revive_tracks::stancePreserved;
        if(!helperBefore)CaptureStance(s.pair);
        const bool helperBase=helperBefore&&BasePose(s.pair,s.pair.Helper(),
            choice==revive_tracks::ProneHelper||helperBefore==retail::Prone?retail::Prone:retail::Crouch,s.helperAdjusted);
        s.remoteBase=s.pair.Helper()==1&&helperBase;
        if(s.mode==Mode::Stance&&!s.attempt)StartArm(s,now);
        if(s.mode!=Mode::Reach||now<s.next||!Live(s.pair,s.pair.Helper()))return;
        Id raw{};const auto who=s.pair.seats[s.pair.Helper()].sid;
        const bool queried=Invoke(Phase,{who,s.gesture,UINT64_MAX},raw);
        auto phase=ReadPhase(queried,raw);
        if(!phase){
            for(int layer:{3,4,5,6,7,8,1,0}){
                // Recovery for an unanswered gesture controller, still pinned to
                // an exact live instance of the resident right-arm clip.
                const bool available=api.Invoke(bystander::clips::GetPhase,{who,static_cast<Id>(layer),s.clip},raw);
                phase=ReadPhase(available,raw);
                if(phase)break;
            }
        }
        s.armSeen=phase?now:0;
        const auto step=CheckArm(phase,s.lastArmPhase,++s.phaseProbes);
        if(step==ArmStep::Retry){ArmRate(s,1.f);StartArm(s,now);return;}
        if(step==ArmStep::Freeze||step==ArmStep::Confirm){
            ArmRate(s,0.f);s.lastArmPhase=*phase;
            if(step==ArmStep::Confirm){if(!s.held)++armsHeld[s.pair.Helper()];s.held=true;s.phaseProbes=0;}
        }
        s.next=now+(s.held?250:110);
    }
    void DrawTracks(Show& s,Id now)const{
        const auto assets=revive_tracks::Assets();
        const float hold=.001f*(s.exiting?float(coop_revive::HoldMs):s.visualHold.Observe(s.progress,coop_revive::HoldMs,now));
        const float ceiling=.001f*s.visualHold.Ceiling();
        const float exit=s.exiting?.001f*static_cast<float>(now-s.exitBegan):-1.f;
        const auto current=s.authored->AtTime(assets,hold,exit);
        const float elapsed=.001f*static_cast<float>(now-s.began),enter=s.authored->duration[revive_tracks::Enter];
        const auto previous=current.stage==revive_tracks::Finish?s.authored->AtTime(assets,5.f):s.authored->AtTime(assets,(std::max)(0.f,enter-.09f));
        const float mix=current.stage==revive_tracks::Finish?std::clamp(exit/.30f,0.f,1.f):
            current.stage==revive_tracks::Loop?std::clamp((hold-enter)/.35f,0.f,1.f):1.f;
        const float mixLimit=current.stage==revive_tracks::Loop?std::clamp((ceiling-enter)/.35f,0.f,1.f):1.f;
        const float mixSeconds=current.stage==revive_tracks::Finish?.30f:current.stage==revive_tracks::Loop?.35f:0.f;
        std::array<revive_tracks::Frame,2> frame{};std::array<Pose,2> placement{};std::array<bool,2> move{};
        for(unsigned i=0;i<2;++i){
            if(!Live(s.pair,i))return;
            const unsigned role=i==s.pair.patient?1:0;
            const auto id=current.id[role],old=previous.id[role];
            auto local=revive_tracks::At(assets.clips[id],current.phase[role]);
            if(mix<1.f)local=revive_tracks::Blend(revive_tracks::At(assets.clips[old],previous.phase[role]),local,mix);
            if(!revive_tracks::Valid(local))return;
            const auto target=revive_tracks::World(s.anchor,revive_tracks::AtScale(local,s.rootScale[i])),live=BodyRoot(seats.root[i]);
            if(!std::isfinite(target.x)||!std::isfinite(target.y)||!std::isfinite(target.z)||
               std::hypot(target.x-live.x,target.z-live.z)>3.f||std::abs(target.y-live.y)>.85f)return;
            const float glide=std::clamp(elapsed/.35f,0.f,1.f);
            const auto pos=revive_tracks::Blend(s.origin[i],target,glide);
            move[i]=std::hypot(pos.x-live.x,pos.z-live.z)>.001f||std::abs(pos.y-live.y)>.001f||
                std::abs(std::remainder(pos.yaw-live.yaw,2.f*revive_tracks::Pi))>.002f;
            placement[i].position={pos.x,pos.y,pos.z,1.f};placement[i].rotation={0.f,std::sin(.5f*pos.yaw),0.f,std::cos(.5f*pos.yaw)};
            // Twelve Weeks cuts a replicated helper's cold graph straight to the authored pose.
            const float weight=i==1&&role==0?1.f:std::clamp(elapsed/.30f,0.f,1.f);
            frame[i]={s.pair.seats[i].object,s.pair.seats[i].generation,id,old,s.pair.attempt,now,now+250,0,
                current.phase[role],previous.phase[role],mix,weight,
                revive_tracks::MaxPhase(*s.authored,assets,current,role,hold,ceiling),
                revive_tracks::Seconds(assets.clips[id]),mixLimit,mixSeconds,weight<1.f?.30f:0.f};
        }
        for(const auto i:{s.pair.Helper(),s.pair.patient})if(!Live(s.pair,i)||(move[i]&&!api.Place(s.pair.seats[i].sid,placement[i])))return;
        revive_tracks::drawing.Set(frame);
    }
    void Own(Show& s,Id now)const{
        if(s.authored){if(drawing.Active())drawing.store({});DrawTracks(s,now);return;}
        if(RemoteDrawable(s.mode,s.remoteBase,s.pair.Helper(),s.armSeen,now)&&Live(s.pair,1))
            drawing.store({s.pair.seats[1].object,s.pair.seats[1].generation,now+250});
        else if(drawing.Active())drawing.store({});
    }
    void Release(const Show& s,bool recovered)const{
        drawing.store({});
        if(s.authored){revive_tracks::drawing.Release(s.frameTime,s.blendOut&&Live(s.pair,0)&&Live(s.pair,1));ReturnWeapon(s);}
        else if(s.mode==Mode::StockPair)LeavePair(s);
        if(s.mode==Mode::Reach)ArmRate(s,1.f);
        // Unfreezing only the exact reach allows the native gesture to blend out.
        // clear-gesture(-1) would also evict the next unrelated interaction.
        RestoreHelper(s);
        if(recovered)++exits;else ++cancelled;
    }
};
inline std::string Status(){
    std::ostringstream out;
    out<<"{\"stockOwnerHelper\":"<<stockStarts[0]<<",\"stockRemoteHelper\":"<<stockStarts[1]
       <<",\"reachOwnerHelper\":"<<reachStarts[0]<<",\"reachRemoteHelper\":"<<reachStarts[1]
       <<",\"passiveOwnerPatient\":"<<passiveStarts[0]<<",\"passiveRemotePatient\":"<<passiveStarts[1]
       <<",\"heldOwnerArm\":"<<armsHeld[0]<<",\"heldRemoteArm\":"<<armsHeld[1]
       <<",\"remoteNativeFrames\":"<<observedNative<<",\"confirmedExits\":"<<exits<<",\"cancelled\":"<<cancelled
       <<",\"residentPairRejected\":"<<stockRejected<<",\"helperStanceRestored\":"<<helperRestores
       <<",\"authoredOwnerHelper\":"<<revive_tracks::starts[0]<<",\"authoredRemoteHelper\":"<<revive_tracks::starts[1]
       <<",\"authoredOwnerDraws\":"<<revive_tracks::draws[0]<<",\"authoredRemoteDraws\":"<<revive_tracks::draws[1]
       <<",\"authoredRigRefusals\":"<<revive_tracks::refused<<",\"authoredFinishes\":"<<revive_tracks::finishes
       <<",\"patientPosePreserved\":"<<revive_tracks::stancePreserved
       <<",\"ownerPatientStandRequests\":"<<patientStandRequests[0]<<",\"remotePatientStandRequests\":"<<patientStandRequests[1]
       <<",\"ownerPatientStandReadbacks\":"<<patientStandReadbacks[0]<<",\"remotePatientStandReadbacks\":"<<patientStandReadbacks[1]
       <<",\"ownerPatientMovementExits\":"<<patientMovementExits[0]<<",\"remotePatientMovementExits\":"<<patientMovementExits[1]<<'}';
    return out.str();
}
}
