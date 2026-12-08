// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_backpack.hpp"
#include "lib/join-run/assets.hpp"
#include "bystander_clips.hpp"
#include "encounter_spawn_native.hpp"

namespace standalone::partner_backpack {
template<class Game> void MeasureGround(unsigned seat,std::uint64_t now,Game& game){
    using namespace drawing;
    namespace ray=enemy_ping_hud;
    struct Cast {bool pending{};Target target{};Point at{};float top{},bottom{};ray::CastTicket ticket{};};
    static Cast casts[2]{};static std::uint64_t next[2]{};
    auto& c=casts[seat];
    const auto target=targets[seat].load();
    if(!watched[seat].load()||now>=target.until){c={};return;}
    if(c.pending){
        if(!SameDrawBinding(target.binding,c.target.binding)||target.object!=c.target.object)c={};
        else{
            float fraction{};std::uint64_t hit{};const auto status=game.GroundHit(c.ticket,fraction,hit);
            if(status==ray::PhysicsPhase::Waiting)return;
            bool playerOrBag=false;
            if(hit&&status==ray::PhysicsPhase::Previous)for(const auto& seatTarget:targets){
                const auto b=seatTarget.load().binding;
                for(const auto object:{b.actor,b.prop}){
                    std::uint64_t id{};if(object&&mem::Read(object+0xc0,id)&&id==hit)playerOrBag=true;
                }
            }
            if(status==ray::PhysicsPhase::Previous&&!playerOrBag){
                c.at[1]=std::lerp(c.top,c.bottom,fraction);
                floors[seat].store({target.binding.actor,target.object,target.binding.owner.generation,now,c.at});
            }
            c={};
        }
    }
    if(now<next[seat])return;
    next[seat]=now+55;
    const auto sample=latest[seat].load();native_join::Body root{};std::uint64_t id{};
    if(!sample.sample.drawn||now<sample.tick||now-sample.tick>120||!SameDraw(target,sample.target)||
       !RenderWorld(target.binding.actor,root)||!mem::Read(target.binding.actor+0xc0,id)||!id)return;
    const auto p=sample.sample.world;
    c.target=target;c.at=p;c.top=root.v[1]+.40f;c.bottom=root.v[1]-1.5f;
    c.pending=game.CastGround({p[0],c.top,p[2]},{p[0],c.bottom,p[2]},id,c.ticket);
}
inline void ServiceDrawnBag(Handle local,Handle peer,std::uint64_t now,void* vm,native_join::appearance::NativeAssets& assets){
    const auto r=playRequest.load();
    const auto note=[&](evidence::Gate gate){
        if(r.binding||r.bag.art)evidence::Note(gate,PlayEvent(r));
    };
    if(!drawTrackPeer.load()||!inventoryPeer.load()||!negotiated.load()){note(evidence::Gate::Capability);return;}
    note(evidence::Gate::ServiceSeen);
    if(!vm||!r15_context::OwnsIdleFrame()){note(evidence::Gate::VmUnavailable);return;}
    if(r.binding&&now<r.until)assets.ObserveInventoryBanks(r.bag.art,now);
    if(encounter_spawn::available){
        encounter_spawn::Game ground(vm);MeasureGround(0,now,ground);MeasureGround(1,now,ground);
    }
    static const bool scripts=bystander::clips::Verify(mem::game);
    if(!scripts){note(evidence::Gate::Scripts);return;}
    const auto live=[&]{
        if(!r.binding){note(evidence::Gate::NoBinding);return false;}
        const auto fresh=playRequest.load();
        if(r.binding!=fresh.binding||!SameInstance(r.bag,fresh.bag)||r.sample.clip!=fresh.sample.clip||
           !(fresh.sample.loose||fresh.sample.stage==backpack_track::Stage::Opening)){note(evidence::Gate::RequestChanged);return false;}
        if(GetTickCount64()>=fresh.until){note(evidence::Gate::Expired);return false;}
        if(!Same(local,mem::Seat(0))||!Same(peer,mem::Seat(1))){note(evidence::Gate::ActorRebound);return false;}
        if(!SameInstance(r.bag,Bound(peer))||
           !PrivatePartner(ControllerOrProp(local),r.bag)){note(evidence::Gate::PrivateBinding);return false;}
        if(r97_players::ExclusiveFrame(r.bag.actor)||r97_players::Held(r.bag.actor,now)||
           !revive_tracks::drawing.AllowsOrdinary(1,r.bag.actor,peer.generation,now)){note(evidence::Gate::Occupied);return false;}
        return true;
    };
    const bystander::clips::Script api{mem::game,vm};std::uint64_t id{};
    if(!live()){
        if(layer.playing&&SameInstance(layer.bag,Bound(peer))&&PrivatePartner(ControllerOrProp(local),layer.bag)&&
           mem::Read(layer.bag.prop+0xc0,id)&&id)api.Fade(id,layer.playing,.08f);
        if(layer.skinWindow)probe_skin::End(layer.skinWindow);
        layer={};clipProof.store({});return;
    }
    if(!mem::Read(r.bag.prop+0xc0,id)||!id){note(evidence::Gate::NoEntity);return;}
    const auto play=[&](std::uint64_t clip,float phase,float blend){
        using namespace backpack_track;
        // Twelve Weeks probes the owner's twin, the Abby stance twin, and then
        // these stock fallbacks. Some playable props report zero for every duration.
        constexpr std::array<std::array<std::uint64_t,3>,3> fallback{{
            {Sid("abby-stand^craft-intro--backpack"),Sid("abby-crouch-craft-intro--backpack"),Sid("backpack-intro")},
            {Sid("abby-crouch-craft-idle--backpack"),Sid("abby-crouch-craft-generic^idle--backpack"),Sid("backpack-loop")},
            {Sid("abby-stand^craft-outro--backpack"),Sid("abby-crouch-craft-outro--backpack"),Sid("backpack-outro")}}};
        const auto twin=std::find_if(Clips.begin(),Clips.end(),[&](auto c){return c.prop==clip;});
        if(twin==Clips.end()){evidence::Note(evidence::Gate::NoTwin,PlayEvent(r,clip));return false;}
        const auto stage=static_cast<unsigned>(twin->stage)-1;
        const auto& fb=fallback[stage];
        const auto abby=Clips[BankSize+(twin-Clips.begin())%BankSize].prop;
        const std::array candidates{clip,abby,fb[0],fb[1],fb[2]};
        auto& pick=layer.resolved[twin-Clips.begin()];
        if(!pick){
            for(auto it=candidates.begin();it!=candidates.end();++it){
                if(std::find(candidates.begin(),it,*it)==it&&api.Seconds(id,*it)>0){pick=*it;break;}
            }
            if(!pick){pick=clip;evidence::Note(evidence::Gate::NoDuration,PlayEvent(r,clip));}
        }
        if(!api.PlayLayer(id,pick,nullptr,phase,blend,live)){
            evidence::Note(evidence::Gate::NativePlayRefused,PlayEvent(r,pick));return false;
        }
        layer.playing=pick;return true;
    };
    const auto readJoint=[&](LidSample& sample){
        if(!Lid(r,sample))return false;
        // Capture the phase on the submitted private entity only at probe endpoints.
        if(layer.playing&&live())sample.nativePhase=api.CurrentPhase(id,layer.playing).value_or(-1.f);
        return true;
    };
    ConfirmClip(layer,r,now,play,readJoint,live);
}
}
