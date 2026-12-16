// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "paired_kill_trace.hpp"
#include "bystander_native.hpp"
#include "retail_pins.hpp"

namespace standalone::paired_kill::native {
namespace mem=native_join::native;
namespace by=bystander::native;
namespace pd=player_dodge;
using Actor=guest_combat::Actor;
using Action=victim_roots::Action;
using Native=nr_enemy::Native;
inline Row Stamp(Kind kind){
    Row r{};r.kind=kind;r.us=enemy_motion::Micros(tw_movement::NowMs());
    r.frame=enemies::WaveFrame();r.segment=segment.load();r.pair.room.scope=enemies::scopeVersion.load();
    return r;
}
inline Room Where(const nr_enemy::Link& link,U scope){
    return {scope,link.hostBoot,link.joinBoot,link.run,link.encounter,link.host};
}
inline void Signed(Pair& p,const bystander::Frame& f){
    const auto& s=f.move;
    p.action=s.action;p.stage=s.stage;p.wire=f.sequence;p.move=s.move;p.enemyMove=s.enemyMove;
    p.spawner=s.target.spawner;p.occurrence=s.target.occurrence;p.hostId=s.target.host;p.guestId=s.target.guest;
    p.victim.clip=s.clips[0];p.attacker.clip=s.clips[1];p.victim.seconds=s.seconds[0];p.attacker.seconds=s.seconds[1];
}
inline void Receipt(const nr_enemy::Link& link,U scope,const bystander::Frame& f,bool copy){
    if(f.move.victim||!f.move.action)return;
    const auto error=GetLastError();
    auto r=Stamp(f.released?Kind::Release:Kind::Signed);
    r.pair.room=Where(link,scope);r.pair.copy=copy;Signed(r.pair,f);
    r.value=f.move.solved;r.extra=f.move.ticket.infectedWire;journal.Put(r);
    SetLastError(error);
}
inline Native originals[4]{};
// Observe requests before stock dispatch. The VM return pointer and last-error
// contract are untouched, even if the ring is full or registration has not run.
template<unsigned I> U* __fastcall Tap(U* result,U count,const U* args,void* vm){
    const auto error=GetLastError();
    U actor{},key{},data{};
    if constexpr(I<2){
        if(count&&args)mem::Read(reinterpret_cast<U>(args),data);
        Request(I?Kind::KillQuiet:Kind::Kill,Match::Physical,0,data,count,_ReturnAddress());
    }else if(count>=2&&args&&mem::Read(reinterpret_cast<U>(args)+8,key)){
        if constexpr(I==2){
            const bool killed=key==nr_runner::Sid("melee-killed");
            if((killed||key==nr_runner::Sid("pre-finisher-vulnerability"))&&mem::Read(reinterpret_cast<U>(args),actor)){
                if(count>=3)mem::Read(reinterpret_cast<U>(args)+16,data);
                Request(killed?Kind::Fact:Kind::SavedMode,killed?Match::Entity:Match::Attacker,actor,key,data,_ReturnAddress());
            }
        }else if(mem::Read(reinterpret_cast<U>(args),actor)){
            if(count>=3)mem::Read(reinterpret_cast<U>(args)+16,data);
            Request(Kind::Mode,Match::Attacker,actor,key,data,_ReturnAddress());
        }
    }
    SetLastError(error);
    return originals[I](result,count,args,vm);
}
inline void Install(U base){
    image=base;stamp=&Stamp;by::traceKillStage=&Receipt;
    constexpr Native taps[]{&Tap<0>,&Tap<1>,&Tap<2>,&Tap<3>};
    for(unsigned i=0;i<4;++i){
        const auto& pin=retail::paired_kill::Pins[i];
        if(pin_match::Matches(base,pin)&&MH_CreateHook(reinterpret_cast<void*>(base+pin.rva),
           reinterpret_cast<void*>(taps[i]),reinterpret_cast<void**>(&originals[i]))==MH_OK)installed.fetch_or(1u<<i);
    }
}
struct Watch {
    Pair p{};
    Actor npc{},player{};
    U first{},last{},exitAt{};
    ModeHistory modes{};
    U successor{};
};
inline std::array<Watch,2> watches{};
inline std::array<std::atomic<U>,4> watched{};
inline std::array<std::atomic<U>,2> npcSlots{};
inline void Draw(U body,mem::Handle job={}){
    if(job.slot){
        if(job.slot!=npcSlots[0].load(std::memory_order_relaxed)&&job.slot!=npcSlots[1].load(std::memory_order_relaxed))return;
        const auto error=GetLastError();body=mem::Resolve(job);SetLastError(error);
    }
    if(!body)return;
    for(const auto& watchedBody:watched){
        if(body!=watchedBody.load(std::memory_order_relaxed))continue;
        const auto error=GetLastError();
        auto row=Stamp(Kind::Draw);const auto who=guest_combat::Identify(body);
        bystander::Pose pose{};
        if(row.frame&&who.id&&(!job.slot||victim_roots::SameHandle(job,who.handle))&&
           by::Displayed(who,body,pose)&&row.frame==enemies::WaveFrame()){
            row.subject=body;row.value=who.handle.generation;row.extra=who.id;
            row.xyz={pose.position[0],pose.position[1],pose.position[2]};
            journal.Put(row,Match::Body);
        }
        SetLastError(error);break;
    }
}
inline void Clear(unsigned seat){
    npcSlots[seat]=0;
    watched[seat*2]=0;watched[seat*2+1]=0;watches[seat]={};
}
inline void Emit(Kind kind,const Pair& p,U value=0,U extra=0){
    auto r=Stamp(kind);r.pair=p;r.value=value;r.extra=extra;journal.Put(r);
}
inline void Bind(Role& role,const Actor& who,U body,const std::optional<Action>& a){
    role.id=who.id;role.generation=who.handle.generation;role.body=body;
    role.instance=a?a->instance:0;role.controller=a?a->name:0;role.allocation=a?a->generation:0;
    U pool{},vt{};
    if(mem::Read(body+0x610,pool)&&pool&&mem::Read(pool,vt)&&vt==mem::game+guest_combat::HealthVtable){
        role.pool=pool;
        int v{};
        if(mem::Read(pool+0x40,v))role.hp=v;
        if(mem::Read(pool+0x70,v))role.mode=v;
    }
}
inline void Track(const bystander::clips::Script& game,Role& role){
    if(!role.clip)return;
    if(!bystander::Duration(role.seconds))role.seconds=game.Seconds(role.id,role.clip);
    role.phase=game.CurrentPhase(role.id,role.clip).value_or(-1.f);
}
inline void ModeChange(Watch& w,const Pair& p){
    if(!p.attacker.pool||p.attacker.pool!=w.p.attacker.pool)return;
    const int was=w.modes.last;
    if(!w.modes.Observe(p.attacker.mode)||was<0)return;
    Emit(Kind::ModeRead,p,p.attacker.mode,was);
    if(w.modes.Back()&&p.attacker.mode!=4)Emit(Kind::Restore,p,p.attacker.mode,was);
}
inline void Result(const Pair& p,U name){
    const auto result=r28_grab::Classify(name);
    if(result==r28_grab::Phase::Escape||result==r28_grab::Phase::Terminal)
        Emit(Kind::Struggle,p,name,static_cast<U>(result));
}
inline void Tail(unsigned seat,const Room& room,U now){
    auto& w=watches[seat];
    if(!w.first)return;
    if(w.p.room!=room||now<w.last||now-w.last>3000||!w.npc.Matches(w.p.attacker.body)){
        if(!w.exitAt)Emit(Kind::Lost,w.p);
        Clear(seat);return;
    }
    const auto a=pd::StageController(w.npc,w.p.attacker.body);
    // The player can disappear first. Continue reading the same attacker's pool.
    const bool live=w.player.Matches(w.p.victim.body)&&mem::Player(seat)==w.p.victim.body;
    const auto v=live?pd::StageController(w.player,w.p.victim.body):std::optional<Action>{};
    Role next{};Bind(next,w.npc,w.p.attacker.body,a);
    if(!w.npc.Matches(w.p.attacker.body)||room.scope!=enemies::scopeVersion.load())return;
    // Keep the last track sample and its timestamp on exit. New controllers
    // are separate evidence, never substituted into that sample.
    auto last=w.p;
    if(next.pool&&next.pool==last.attacker.pool){
        last.attacker.mode=next.mode;last.attacker.hp=next.hp;
        ModeChange(w,last);
    }
    if(v&&v->name&&v->name!=w.p.victim.controller&&v->name!=w.successor){
        w.successor=v->name;Emit(Kind::Successor,last,v->name,a?a->name:0);
        Result(last,v->name);
    }
    if(w.exitAt)return;
    const auto& old=w.p.attacker;
    if(old.instance&&(!a||(a->instance==old.instance&&a->generation==old.allocation&&a->name==old.controller)))return;
    Emit(old.instance?Kind::Exit:Kind::VisualEnd,last,a?a->name:0,v?v->name:0);
    w.exitAt=now;npcSlots[seat]=0;watched[seat*2]=0;watched[seat*2+1]=0;
}
inline void Poll(const bystander::clips::Script& game,const Room& room,unsigned seat,U now){
    auto& w=watches[seat];
    const auto body=mem::Player(seat);
    if(!body){Tail(seat,room,now);return;}
    const auto player=guest_combat::Identify(body);
    const auto v=pd::StageController(player,body);
    if(!v){Tail(seat,room,now);return;}
    std::array<mem::Handle,4> roles{};
    const bool slots=v->instance&&mem::Read(v->instance+0x1108,roles);
    const bool ordered=slots&&victim_roots::SameHandle(roles[1],player.handle)&&roles[0].slot&&
        roles[0].generation&&victim_roots::NoActor(roles[2])&&victim_roots::NoActor(roles[3]);
    // Registration rows can precede the mirrored process slots.
    const auto seen=v->instance?tw_player_paired::detail::Observe(mem::game,body,true):
                                tw_player_paired::detail::Observation{};
    const bool rows=seen.state==tw_player_paired::State::Paired&&seen.rows[1].process.live==body&&
        seen.action.live==v->instance&&seen.action.generation==v->generation&&seen.rows[0].process.live;
    const auto* f=seat?(by::current?&by::current->frame:nullptr):&by::source.last;
    if(f&&(!f->sequence||f->released||f->move.victim||!f->move.action||
        (!seat&&by::source.actors.attackerBody!=body)))f=nullptr;
    U enemy=rows?seen.rows[0].process.live:ordered?mem::Resolve(roles[0]):0;
    if(!enemy&&f){
        if(!seat)enemy=by::source.actors.defenderBody;
        else if(by::active.scope==room.scope&&by::active.stage.action==f->move.action&&
                by::active.stage.target==f->move.target)enemy=by::active.actors.defenderBody;
    }
    if(!enemy||enemy==body||enemy==mem::Player(1-seat)){Tail(seat,room,now);return;}
    const auto npc=guest_combat::Identify(enemy);
    if(!npc.id||!player.id||!npc.Matches(enemy)||!player.Matches(body)){Tail(seat,room,now);return;}
    if(f&&((room.host?f->move.target.host:f->move.target.guest)!=npc.id||
           ((ordered||rows)&&v->name!=f->move.move)))f=nullptr;
    const auto a=pd::StageController(npc,enemy);
    const std::array<bystander::ActorRow,2> cast{{
        {enemy,npc.id,npc.handle.slot,npc.handle.generation},
        {body,player.id,player.handle.slot,player.handle.generation}}};
    const bool registered=rows&&bystander::RegisteredPair(seen,*v,cast);
    const bool linked=ordered&&victim_roots::SameHandle(roles[0],npc.handle)&&a&&a->instance&&
        (*a==*v||(a->lineage.Valid()&&a->lineage==v->lineage));
    Pair p{};p.room=room;p.copy=seat!=0;p.registered=registered||linked;
    if(f){
        Signed(p,*f);
        p.playing=seat&&by::active.playing&&by::active.scope==room.scope&&by::active.stage.action==p.action&&
            by::active.stage.stage==p.stage&&by::active.actors.attackerBody==body&&by::active.actors.defenderBody==enemy;
        const auto proof=f->move.roles.proof;
        const bool owner=!seat&&(proof==bystander::RoleProof::RegisteredRows||proof==bystander::RoleProof::SeparateControllers);
        if(!p.registered&&!p.playing&&!owner){Tail(seat,room,now);return;}
    }else{
        if(!p.registered){Tail(seat,room,now);return;}
        const auto def=tw_player_dodge_root::CurrentDefinition(*v);
        const auto read=enemy_animation::Family(enemy)==2?victim_roots::HumanRoleClip:victim_roots::RoleClip;
        read(def,1,p.victim.clip);
        if(!linked||!read(tw_player_dodge_root::CurrentDefinition(*a),0,p.attacker.clip))
            read(def,0,p.attacker.clip);
        nr_enemy::View view{};
        const bool inspected=enemies::book.TryObserveLocal(npc.id,view);
        p.move=v->name;p.enemyMove=a?a->name:0;
        if(view.key.id==npc.id&&view.key.run==room.run&&view.key.encounter==room.encounter){
            p.hostId=room.host?npc.id:view.peerId;p.guestId=room.host?view.peerId:npc.id;
            p.spawner=view.key.spawner;p.occurrence=view.key.occurrence;
        }else if(!inspected&&w.first&&!w.exitAt&&w.p.room==room&&w.npc==npc&&w.player==player&&
                 w.p.victim.instance==v->instance&&w.p.victim.allocation==v->generation){
            p.hostId=w.p.hostId;p.guestId=w.p.guestId;p.spawner=w.p.spawner;p.occurrence=w.p.occurrence;
        }
    }
    Bind(p.victim,player,body,v);Bind(p.attacker,npc,enemy,a);
    if(!p.move){Tail(seat,room,now);return;}
    const bool same=w.first&&!w.exitAt&&w.p.Same(p);
    if(same&&w.p.sampleFrame&&w.p.sampleFrame==enemies::WaveFrame())return;
    if(same&&w.p.attacker.clip==p.attacker.clip&&w.p.victim.clip==p.victim.clip){
        if(!p.attacker.seconds)p.attacker.seconds=w.p.attacker.seconds;
        if(!p.victim.seconds)p.victim.seconds=w.p.victim.seconds;
    }
    const auto at=Stamp(Kind::Sample);
    Track(game,p.attacker);Track(game,p.victim);
    if(room.scope!=enemies::scopeVersion.load()||!npc.Matches(enemy)||!player.Matches(body)||
       at.frame!=enemies::WaveFrame()||(registered&&tw_player_paired::detail::Observe(mem::game,body,true)!=seen)||
       pd::StageController(player,body)!=v||pd::StageController(npc,enemy)!=a)return;
    p.sampleUs=at.us;p.sampleFrame=at.frame;
    if(!same){
        const bool continuing=w.first&&!w.exitAt&&w.p.room==room&&p.attacker.SameBody(w.p.attacker)&&
            p.victim.SameBody(w.p.victim)&&p.attacker.pool==w.p.attacker.pool;
        if(w.first&&!w.exitAt)Emit(continuing?Kind::Successor:Kind::Lost,w.p,p.move,p.enemyMove);
        if(!continuing){w={};w.modes.Observe(p.attacker.mode);}
        w.successor=0;
        w.first=now;w.npc=npc;w.player=player;
        npcSlots[seat]=npc.handle.slot;watched[seat*2]=body;watched[seat*2+1]=enemy;
    }
    if(same&&w.p.attacker.instance&&a&&
       (a->instance!=w.p.attacker.instance||a->generation!=w.p.attacker.allocation)){
        Emit(Kind::Exit,w.p,a->name,v->name);
    }
    ModeChange(w,p);
    w.p=p;w.last=now;
    Emit(same?Kind::Sample:Kind::Start,p);
    if(!same)Result(p,p.move);
}
inline void Poll(void* context,bool held){
    if(!context||held||!r15_context::OwnsIdleFrame())return;
    const auto error=GetLastError();
    const auto& link=by::traceKillLink;const auto scope=enemies::scopeVersion.load();
    const auto room=Where(link,scope);const auto now=GetTickCount64();
    for(unsigned i=0;i<2;++i){
        if(!scope||scope!=by::scriptScope||!link.hostBoot||!link.joinBoot||!link.run||!link.encounter||!enemies::worldActive||!native_join::shared.actorAllowed){
            if(watches[i].first){Emit(Kind::Lost,watches[i].p);Clear(i);}
        }else Poll({mem::game,context},room,i,now);
    }
    SetLastError(error);
}
}
