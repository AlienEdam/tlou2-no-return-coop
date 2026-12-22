// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "victim_camera_view.hpp"
#include "grab_replay_native.hpp"

namespace standalone::victim_camera {
namespace tracks=paired_down::native;
// A registered row is independent of a playing sampler. Never synthesize a
// participant from the grab replay. Every lookup below is a guarded read.
inline Pair Observe(Id body,bool clocks){
    Pair p{};
    const auto seen=tw_player_paired::detail::Observe(mem::game,body,true);
    if(seen.state==tw_player_paired::State::Unverified)return {};
    if(seen.state!=tw_player_paired::State::Paired||seen.rows[1].process.live!=body){
        p.readable=!seen.action.live;return p;
    }
    const auto enemy=seen.rows[0].process.live;
    if(!enemy||enemy==body||enemy==mem::Player(1))return {};
    const auto player=guest_combat::Identify(body),npc=guest_combat::Identify(enemy);
    const auto victim=tracks::Current(player,body,true);
    const std::array<bystander::ActorRow,2> order{{
        {enemy,npc.id,npc.handle.slot,npc.handle.generation},
        {body,player.id,player.handle.slot,player.handle.generation}}};
    if(!victim||!bystander::RegisteredPair(seen,*victim,order))return {};
    p.action=victim->name;p.allocation=victim->generation;p.enemy=npc.id;p.generation=npc.handle.generation;
    const auto def=victim->definition;
    Id category{};
    if(!def||!mem::Read(def+0x10,category))return {};
    p.finisher=category==nr_runner::Sid("melee-npc-synced-finisher");
    if(!clocks&&!p.finisher)return {};
    if(layout&&p.finisher)for(unsigned i=0;i<2;++i){
        Id ref{},type{},word{};
        if(mem::Read(def+0x110+8*i,ref)&&ref>=0x10008&&mem::Read(ref-8,type)&&
           type==nr_runner::Sid("melee-camera-info")&&mem::Read(ref,word)){
            p.refs[i]=ref;p.info[i]=word;
        }
    }
    const auto attacker=tracks::Current(npc,enemy,false);
    if(attacker&&attacker->instance){
        p.otherAction=attacker->name;p.otherAllocation=attacker->generation;
        const auto ordered=[&](Id action){
            std::array<mem::Handle,4> roles{};
            return mem::Read(action+0x1108,roles)&&roles[0]==npc.handle&&roles[1]==player.handle&&
                victim_roots::NoActor(roles[2])&&victim_roots::NoActor(roles[3]);
        };
        p.registered=paired_down::Linked(*victim,*attacker)&&ordered(victim->instance)&&ordered(attacker->instance);
        if(p.registered&&clocks){
            if(victim_roots::RoleClip(def,1,p.clips[0])&&victim_roots::RoleClip(attacker->definition,0,p.clips[1])){
                const auto a=tracks::Sample(body,p.clips[0]),b=tracks::Sample(enemy,p.clips[1]);
                if(a)p.phases[0]=a->phase;
                if(b)p.phases[1]=b->phase;
                p.contributing=a&&b;
            }
            bystander::Pose a{},b{};
            if(bystander::native::Displayed(player,body,a)&&bystander::native::Displayed(npc,enemy,b)){
                std::copy_n(a.position.begin(),3,p.victim.begin());
                std::copy_n(b.position.begin(),3,p.attacker.begin());p.roots=true;
            }
        }
    }
    p.readable=p.registered;
    if(tracks::Current(player,body,true)!=victim||tracks::Current(npc,enemy,false)!=attacker||
       tw_player_paired::detail::Observe(mem::game,body,true)!=seen||body!=mem::Player(0))return {};
    return p;
}
inline void Frame(Id now){
    const ErrorScope preserve;
    if(!journal.enabled)return;
    const auto player=mem::Player(0);
    if(!player)return;
    const bool live=journal.Live(now);
    if(!live){
        const auto seen=tw_player_paired::detail::Observe(mem::game,player,true);
        if(seen.state!=tw_player_paired::State::Paired||seen.rows[1].process.live!=player)return;
    }
    Row r{};Id body{};r.seat=Physical(body);
    if(!r.seat||body!=player)return;
    r.tick=now;r.pair=Observe(body,live);Stamp(r);
    if(r.pair.finisher){r.kind=Kind::Detected;journal.Put(r);}
    if(journal.Live(now)){
        const auto& playback=grab_replay::native::driver.play;
        const auto& request=playback.request;
        if(!r.pair.registered&&request.local&&playback.mask==3&&request.cast.playerSlot==r.seat.slot&&
           request.cast.playerGeneration==r.seat.generation){
            r.pair.clips=request.cue.move.clips;
            for(unsigned i=0;i<2;++i)r.pair.phases[i]=playback.issued[i].phase;
        }
        r.kind=Kind::Pair;journal.Put(r);
        if(layout){
            r.kind=Kind::Manager;Manager(Viewport(body).manager,r.view);journal.Put(r);
        }
    }
}
inline void Configure(Id base){
    if(!journal.enabled&&!camera_history::On())return;
    layout=base&&std::all_of(CameraPins.begin(),CameraPins.end(),[&](auto pin){
        return pin_match::Strict(base+pin.rva,pin.size,pin.expected);
    });
    if(!journal.enabled)return;
    details=&Observe;tap=&Tap;beforeSet=&BeforeSet;rendered=&Render;stamp=&Stamp;paired_kill::cameraObserver=&Health;
}
inline void Status(std::ostream& out){
    if(!journal.enabled)return;
    out<<",\"victimCamera\":";Json(out,journal.Read(),layout);
}
}
