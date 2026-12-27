// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "prone_query.hpp"
#include "stuck_arrow.hpp"
#include "coop_revive_pose.hpp"
#include "victim_camera.hpp"
#include "interaction_history.hpp"
#include "coop_revive_performers.hpp"
#include "coop_revive_ring_native.hpp"
#include "coop_revive_interact.hpp"
#include "coop_revive_play_pins.hpp"
#include "coop_revive_track_pins.hpp"
#include "bystander_clips.hpp"
#include "equipment_native.hpp"
#include "guest_hit_owners.hpp"
#include <bit>
#include <Xinput.h>

namespace standalone::coop_revive_play {
namespace mem=native_join::native;
namespace input=tw_player_inputs::detail;
using Actor=guest_combat::Actor;
using Pose=bystander::Pose;
using Script=bystander::clips::Script;
inline constexpr Id Sid(std::string_view name){return enemy_ping_stock::sid(name);}
namespace performers {inline bool VerifyGestures(std::uintptr_t image);}
inline std::uintptr_t verified{};
inline void WarmDonor(Id now){
    static constexpr std::uint16_t index=[]{
        for(std::uint16_t i=0;i<std::size(nr::AppearancePackages);++i)
            if(std::string_view(nr::AppearancePackages[i])=="base-female-skel")return i;
        return std::uint16_t{UINT16_MAX};
    }();
    static_assert(index<std::size(nr::AppearancePackages));
    std::uintptr_t registry{},manager{};
    if(!mem::Read(verified+nr::profile::AssetRegistry,registry)||!equipment::Pointer(registry)||
       !mem::Read(verified+nr::profile::AssetManager,manager)||!equipment::Pointer(manager))return;
    static revive_tracks::DonorRequest request;
    static std::optional<native_join::appearance::NativeAssets> packages;
    request.Poll(now,registry,manager,[&]{packages.emplace(verified);},[&]{return packages->Want(index)==1;},
        [&]{return packages->State(nr::AppearancePackages[index])==2;},[&]{return revive_tracks::ResidentDonor(verified);});
}
inline bool Verify(std::uintptr_t image){
    if(!image||!bystander::clips::Verify(image)||!input::Matches(image,input::ContextPlayer)||
       !coop_revive_ring::retail::Verify(image)||!coop_revive_interact::Verify(image)||!performers::VerifyGestures(image)||!revive_tracks::Verify(image))return false;
    for(const auto& n:retail::Natives)if(!input::Matches(image,n.entry)||!input::Matches(image,n.registration))return false;
    verified=image;return true;
}
inline HoldInput holding;
inline std::uint16_t PadButtons(Id now){
    using GetPad=DWORD(WINAPI*)(DWORD,XINPUT_STATE*);
    static const auto query=[]()->GetPad{
        for(const auto* dll:{L"xinput1_4.dll",L"xinput1_3.dll",L"xinput9_1_0.dll"}){
            if(auto module=GetModuleHandleW(dll)){
                const auto fn=GetProcAddress(module,"XInputGetState");
                if(fn)return std::bit_cast<GetPad>(fn);
            }
        }
        return nullptr;
    }();
    static DWORD slot=XUSER_MAX_COUNT;
    static Id probeAt{};
    if(query){
        XINPUT_STATE state{};
        if(slot<XUSER_MAX_COUNT&&query(slot,&state)==ERROR_SUCCESS)return state.Gamepad.wButtons;
        slot=XUSER_MAX_COUNT;
        if(now>=probeAt){
            probeAt=now+2000;
            for(DWORD i=0;i<XUSER_MAX_COUNT;++i){
                if(query(i,&state)==ERROR_SUCCESS){slot=i;return state.Gamepad.wButtons;}
            }
        }
    }
    return 0;
}
struct Seats {
    std::array<Actor,2> player{};
    std::array<std::uintptr_t,2> object{};
    std::array<native_join::Body,2> root{};
    std::uint32_t run{};
    float metres=-1.f;
    bool interactHeld{};
    const char* inputSource{"not-polled"};
    bool gotPress{},mappedPress{},gotHold{},mappedHold{},keyLatch{},padLatch{};
    bool Current(unsigned i)const{
        return i<2&&object[i]&&player[i].handle==mem::Seat(i)&&player[i].Matches(object[i])&&
           (i==0||animation::OwnedEncounterPartner(player[i].handle,object[i],run));
    }
};
template<class Work> inline bool OnOwner(const Seats& s,Work work){
    if(!s.Current(0)||!r15_context::OwnsIdleFrame())return false;
    if(input::IsLocalContext(s.object[0]))return work();
    // The first service callback in a frame may belong to a different player.
    // Reuse the retail actor-context token and verify its restoration.
    equipment::Context scope;
    return equipment::InScope(scope,s.object[0],[&]{return s.Current(0)&&work();});
}
inline Seats Sample(void* vm,std::uint32_t run,Id now,bool pollInteract){
    Seats s{};s.run=run;
    if(!vm||!run||!verified||verified!=mem::game||input::image!=verified||!r15_context::OwnsIdleFrame()){s.inputSource="VM unavailable";holding={};return s;}
    for(unsigned i=0;i<2;++i){
        const auto seat=mem::Seat(i);
        const auto object=mem::Resolve(seat);
        const auto who=guest_combat::Identify(object);
        native_join::Body b{};
        if(!who.id||who.handle!=seat||!animation::ReadWorldBody(object,b)||!native_join::ValidBody(b)||
           !who.Matches(object)||mem::Seat(i)!=seat||(i==1&&!animation::OwnedEncounterPartner(seat,object,run)))continue;
        s.object[i]=object;s.player[i]=who;s.root[i]=b;
    }
    if(!s.Current(0)||!s.Current(1)||s.object[0]==s.object[1]){s.inputSource="seat unavailable";holding={};return s;}
    const auto& a=s.root[0].v;const auto& b=s.root[1].v;
    s.metres=std::hypot(std::hypot(a[0]-b[0],a[1]-b[1]),a[2]-b[2]);
    DWORD foreground{};if(pollInteract)GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
    if(pollInteract)s.inputSource="window not foreground";
    if(pollInteract&&foreground==GetCurrentProcessId()){
        const bool sampled=OnOwner(s,[&]{
            constexpr Id hold=Sid("interact-hold"),press=Sid("interact");
            Id held{},active{};
            const bool gotHold=input::Invoke(input::Command,vm,&hold,held);
            const bool gotPress=input::Invoke(input::Command,vm,&press,active);
            s.interactHeld=holding.Read(gotPress&&active==1,gotHold&&held==1,
                                       (GetAsyncKeyState('E')&0x8000)!=0,PadButtons(now));
            s.inputSource="sampled";s.gotPress=gotPress;s.mappedPress=gotPress&&active==1;
            s.gotHold=gotHold;s.mappedHold=gotHold&&held==1;
            s.keyLatch=holding.keyboard;s.padLatch=holding.button!=0;
            return true;
        });
        if(!sampled){s.inputSource="owner context unavailable";holding={};s.interactHeld=false;}
    }else holding={};
    return s;
}
inline bool Control(void* vm,retail::Native n,std::initializer_list<Id> arguments={}){
    Id result[2]{};
    const bool answer=nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(verified+retail::Natives[n].entry.rva),
                                   result,arguments.size(),arguments.begin(),vm);
    if(n==retail::Commands&&arguments.size()&&*arguments.begin()==Sid("camera"))
        victim_camera::Request(victim_camera::Kind::Command,0,0,retail::Natives[n].entry.rva,
            0,arguments.size(),nullptr,nullptr,nullptr,answer);
    return answer;
}
inline std::optional<retail::Native> Stance(void* vm){
    return performers::ReadStance(retail::Prone,retail::Crouch,retail::Stand,[&](retail::Native stance)->std::optional<bool>{
        Id value{};
        if(!input::Invoke(stance==retail::Prone?input::Prone:input::Crouch,vm,nullptr,value)||value>1)return {};
        return value==1;
    });
}
inline stuck_arrow::Clear arrows; // Script thread only.
inline std::atomic<Id> arrowsRemoved{},arrowsRefused{};
// Both commands act on the script's current player, so the caller owns that context.
inline void ClearArrow(void* vm,const Seats& s,bool down,Id now){
    const bool cleared=arrows.Tick(down&&s.Current(0),now,[&]()->std::optional<bool>{
        Id controller{},value[2]{};
        if(!input::IsLocalContext(s.object[0])||!mem::Read(s.object[0]+0x3218,controller)||!controller||
           !nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(verified+retail::Natives[retail::ArrowStuck].entry.rva),
                                    value,0,nullptr,vm)||value[0]>1)return {};
        return value[0]==1;
    },[&]{return Control(vm,retail::RemoveArrows);});
    arrowsRemoved=arrows.removed;arrowsRefused=arrows.refused;
    if(cleared)history_log::Keep(history_log::Bite,"patient arrow","player generation",{s.player[0].id,s.player[0].handle.generation},"removed while down");
}
inline revive_tracks::Root BodyRoot(const native_join::Body& body){
    const auto& v=body.v;
    return {v[0],v[1],v[2],std::atan2(2.f*(v[7]*v[5]+v[4]*v[6]),1.f-2.f*(v[4]*v[4]+v[5]*v[5]))};
}
inline std::uint16_t HelperFacing(void* vm,const Seats& seats){
    std::uint16_t choice{};
    if(!seats.interactHeld||!seats.Current(1))return 0;
    OnOwner(seats,[&]{
        const auto stance=Stance(vm);if(!stance)return false;
        const auto h=BodyRoot(seats.root[0]),p=BodyRoot(seats.root[1]);
        choice=revive_tracks::Facing(h.x-p.x,h.z-p.z,h.yaw,*stance==retail::Prone);return true;
    });
    return choice;
}
inline std::optional<Pose> Reference(const Seats& s,bool giving,bool offsetHelper=false){
    if(s.metres<0||!s.Current(0)||!s.Current(1))return {};
    const auto& p=s.root[giving?1:0].v;const auto& h=s.root[giving?0:1].v;
    const float yaw=std::atan2(2.f*(p[7]*p[5]+p[4]*p[6]),1.f-2.f*(p[5]*p[5]+p[6]*p[6]));
    const auto a=Anchor({p[0],p[1],p[2]},{h[0],h[1],h[2]},yaw,offsetHelper);
    if(!a.valid)return {};
    Pose pose;pose.position={a.at[0],a.at[1],a.at[2],1.f};
    pose.rotation={0.f,std::sin(a.yaw*.5f),0.f,std::cos(a.yaw*.5f)};
    return pose;
}
// The two roles, performer-qualified stock clips and stock partial-arm fallback
// share the existing owner-authoritative rescue episode.
}
#include "coop_revive_cast.hpp"
namespace standalone::coop_revive_play {
namespace performers {
inline bool VerifyGestures(std::uintptr_t image){
    return input::Matches(image,ResolvePin)&&std::all_of(GestureNatives.begin(),GestureNatives.end(),[&](const auto& binding){
        return input::Matches(image,binding.entry)&&input::Matches(image,binding.registration);
    });
}
}
struct Playback {
    Sequence stages;
    Tune tune{};
    Actor owner{};
    Id binding{},fallClip{},fallEpisode{};
    performers::FallLife fallLife{};
    std::array<performers::PatientRise,2> rise{};
    Motion played=Free;
};
inline Playback playback;
inline Seats lastSeats;
inline std::atomic<Id> prompts{},qualifiedFalls{},proneFalls{};
inline void ProneEvent(const Playback& p,const Seats& seats,const char* event){
    if(!seats.Current(0)||p.owner!=seats.player[0]){prone_query::Clear();return;}
    const auto& h=p.owner.handle;
    prone_query::Player({enemies::scopeVersion.load(),p.owner.id,h.slot,h.generation},p.fallEpisode,event);
    history_log::Keep(history_log::Bite,"patient posture","player generation episode",{p.owner.id,h.generation,p.fallEpisode},event);
}
inline void StopFall(Playback& p,const Seats& seats,const Script& api){
    if(p.fallClip&&seats.Current(0)&&p.owner==seats.player[0])api.Fade(p.owner.id,p.fallClip,.15f);
    if(p.fallClip)ProneEvent(p,seats,"fall ended");
    p.fallClip=0;
}

inline void PoseFrame(void* vm,const Seats& s,const coop_revive::View& view,Id now){
    auto& p=playback;
    Script api{verified,vm};
    performers::NativeCast cast{api,s,vm};
    const auto bodies=performers::Bodies(s);
    if(!view.binding||p.binding!=view.binding||p.owner!=s.player[0]){
        StopFall(p,s,api);
        performers::show.Stop(cast,false);
        revive_tracks::drawing.Release(now,false);
        p={};p.owner=s.player[0];p.binding=view.binding;
    }
    lastSeats=s;
    if(view.localEpisode!=p.fallEpisode)p.tune.fallMs=700;
    const auto motion=p.stages.Select(view,now,p.tune);
    // An early button press changes the rescue phase but does not end the fall.
    // The ordinary graph continues to evaluate under the two authored body tracks.
    if(p.fallClip&&!p.fallLife.Keep(view,p.fallEpisode,now))StopFall(p,s,api);
    if(performers::FirstDown(view,p.fallEpisode)){
        // The first observed injury and the first accepted hold can share a frame.
        // Start or adopt the physical fall before a rescue layer can claim the body.
        p.fallEpisode=view.localEpisode;
        ProneEvent(p,s,"down");
        const auto posture=Stance(vm);
        constexpr Id fall=Sid("npc-nw-idle-hr-stun-bomb-bw");
        const float seconds=posture&&*posture!=retail::Prone?performers::Resident(s.object[0],fall):0.f;
        if(seconds>.2f&&seconds<20.f&&std::abs(api.Seconds(s.player[0].id,fall)-seconds)<.06f){
            const auto phase=api.CurrentPhase(s.player[0].id,fall);
            const bool present=performers::AdoptFall(phase);
            if(present||api.PlayLayer(s.player[0].id,fall,nullptr,0.f,.18f,[&]{return s.Current(0);})){
                const auto remaining=static_cast<Id>(seconds*(present?1.f-*phase:1.f)*1000.f);
                p.fallClip=fall;p.fallLife={now+p.tune.fallMs,now+remaining,view.beingHelped||view.restorePending};++qualifiedFalls;
            }
        }
        if(!p.fallClip){p.tune.fallMs=0;++proneFalls;
            ProneEvent(p,s,"no fall clip");}
    }
    const performers::Pair patients{view.binding,0,bodies};
    for(unsigned i=0;i<2;++i)
        p.rise[i].Tick(view,i,bodies[i],now,[&](bool request){return cast.StandPatient(patients,i,request,p.rise[i].stance);});
    performers::show.Tick(view,bodies,now,cast,p.rise[performers::show.pair.patient].Rising(now));
    if(view.terminal||!view.binding){p={};return;}
    ClearArrow(vm,s,view.localDown,now);
    if(view.localDown){
        if(view.beingHelped||view.restorePending)Control(vm,retail::Commands,{Sid("camera")});
        else Control(vm,retail::Commands,{Sid("camera"),Sid("move")});
        const bool standby=performers::PatientStandby(view,performers::show.mode,p.fallClip!=0);
        if(standby||view.stockCheck){
            const auto posture=Stance(vm);
            if(standby&&posture!=retail::Prone){
                ProneEvent(p,s,"force prone requested");
                const bool invoked=Control(vm,retail::Prone);
                const auto after=invoked?Stance(vm):std::nullopt;
                const char* result=!invoked?"force prone failed":after==retail::Prone?"prone observed":
                    !after?"prone readback unavailable":"invoked, prone unconfirmed";
                ProneEvent(p,s,result);
                grab_replay::RecordPose(view.stockCheck,false,true,result);
            }else{
                grab_replay::RecordPose(view.stockCheck,view.deferFall,false,
                    !posture?"unavailable":posture==retail::Prone?"prone":"not prone");
            }
        }
    }else if(view.helping){
        Control(vm,retail::Commands,{Sid("camera"),Sid("interact"),Sid("interact-hold")});
    }
    p.played=motion;
}
inline void Present(void* vm,const Seats& s,const coop_revive::View& view,Id now){
    if(!vm||!verified||!r15_context::OwnsIdleFrame())return;
    revive_tracks::drawing.Expire(now);
    if(view.terminal||!view.binding)revive_tracks::drawing.Release(now,false);
    if(!s.Current(0)){
        coop_revive_ring::Clear(vm);
        coop_revive_interact::Clear();
        performers::drawing.store({});
        const Script api{verified,vm};
        StopFall(playback,lastSeats,api);
        prone_query::Clear();
        if(performers::show.mode!=performers::Mode::Off){
            performers::NativeCast cast{api,lastSeats,vm};
            performers::show.Stop(cast,false);
        }
        revive_tracks::drawing.Release(now,false);playback={};lastSeats={};return;
    }
    // A respawn can replace the physical seat without a down or a rescue.
    const auto& local=s.player[0];
    prone_query::Seat({enemies::scopeVersion.load(),local.id,local.handle.slot,local.handle.generation});
    if(view.negotiated&&view.binding&&!view.terminal&&s.Current(1))WarmDonor(now);
    if(!view.localDown&&!view.remoteDown&&!view.helping&&!view.beingHelped&&
       !coop_revive_ring::Active()&&!coop_revive_interact::visible.patient&&
       playback.played==Free&&!playback.rise[0].NeedsFrame(view.localRescuedEpisode)&&
       (!view.negotiated||!playback.rise[1].NeedsFrame(view.remoteRescuedEpisode))&&performers::show.mode==performers::Mode::Off&&!performers::show.releasedUntil&&
       (!playback.stages.touched||now<playback.stages.touched||now-playback.stages.touched>=1000))return;
    if(!OnOwner(s,[&]{
        if(!view.bitePose)PoseFrame(vm,s,view,now);
        const auto ring=MarkerFor(view,s.Current(1));
        const auto& patient=s.player[ring.seat];
        if(coop_revive_ring::Present(vm,ring,patient.handle,patient.id))++prompts;
        const auto hint=s.Current(1)?coop_revive_interact::For(view):coop_revive_interact::Hint::Hidden;
        coop_revive_interact::Present(s.player[1].handle,s.player[1].id,hint);
        return true;
    })){coop_revive_interact::Clear();revive_tracks::drawing.Release(now,false);}
}
}
