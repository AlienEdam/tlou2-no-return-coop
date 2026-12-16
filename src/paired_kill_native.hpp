// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "paired_kill_cache.hpp"
#include "infected_matcher_program.hpp"
#include "bystander_native.hpp"
#include "retail_pins.hpp"

namespace standalone::paired_kill::native {
namespace mem=native_join::native;
namespace by=bystander::native;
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
inline constexpr auto memoryRead=[](U at,auto& v){return mem::Read(at,v);};
inline std::optional<Controller> Current(const Actor& actor,U body,bool player){
    return Stable([&]()->std::optional<Controller>{
        if(!actor.Matches(body))return {};
        Controller c{};mem::Handle h{};U table{},agent{},data{},method{},owner{};
        if(player){
            if(!mem::Read(body,table)||table!=mem::game+tw_player_locator::PlayerVtable||
               !mem::Read(body+0x3108,c.owner)||!c.owner||!mem::Read(c.owner,table)||
               table!=mem::game+tw_player_paired::ControllerTable||!mem::Read(c.owner+0x118,owner)||
               owner!=body||!mem::Read(c.owner+0x130,h))return {};
        }else{
            if(!mem::Read(body,table)||!mem::Read(table+melee_getter::Slot,method)||
               method!=mem::game+melee_getter::NpcGetter||!mem::Read(body+0x1bc8,agent)||!agent||
               !mem::Read(agent+8,data)||!data||!mem::Read(data+0x28,c.owner)||!c.owner||
               !mem::Read(c.owner,table)||!mem::Read(table+0xe8,method)||
               method!=mem::game+melee_getter::NpcControllerAction||!mem::Read(c.owner+0x18,h))return {};
        }
        if(h.slot||h.generation){
            c.instance=mem::Resolve(h);c.generation=h.generation;
            if(!c.instance||!Resident(c,memoryRead)||mem::Resolve(h)!=c.instance)return {};
        }
        if(!actor.Matches(body))return {};
        return c;
    });
}
inline bool Bind(Role& role,const Actor& who,U body,const Controller& c){
    const auto h=Primary(body,mem::game+guest_combat::HealthVtable,memoryRead);
    if(!h||!who.Matches(body))return false;
    role.id=who.id;role.slot=who.handle.slot;role.generation=who.handle.generation;role.body=body;
    role.owner=c.owner;role.instance=c.instance;role.controller=c.name;role.allocation=c.generation;
    role.pool=h->pool;role.hp=h->hp;role.mode=h->mode;
    return true;
}
inline bool Recheck(const Role& expected,bool player){
    const auto who=guest_combat::Identify(expected.body);
    if(who.id!=expected.id||who.handle.slot!=expected.slot||who.handle.generation!=expected.generation)return false;
    const auto c=Current(who,expected.body,player);
    Role actual{};
    return c&&Bind(actual,who,expected.body,*c)&&expected.SameIdentity(actual);
}
inline bool Verified(const Pair& pair){
    return pair.room.scope==enemies::scopeVersion.load()&&mem::Player(pair.copy)==pair.victim.body&&
        Recheck(pair.attacker,false)&&Recheck(pair.victim,true)&&mem::Player(pair.copy)==pair.victim.body;
}
inline bool ZeroOwner(U pool,Role& out,unsigned& seat,int& hp){
    for(unsigned i=0;i<2;++i){
        const U body=mem::Player(i);U current{};
        if(!body||!mem::Read(body+0x610,current)||current!=pool)continue;
        const auto who=guest_combat::Identify(body);
        const auto c=Current(who,body,true);
        if(!c||!Bind(out,who,body,*c)||out.pool!=pool||!Recheck(out,true)||mem::Player(i)!=body)return false;
        seat=i+1;hp=out.hp;return true;
    }
    return false;
}
inline void Track(Role& role){
    role.phase=-1;role.seconds=0;role.track=role.sampler=0;
    const auto cursor=Stable([&]{
        return CursorAt(role.body,role.clip,memoryRead,[](Cursor& c,bool& absolute){
            infected_matcher::BoundSample b{};
            if(!infected_matcher::ReadBoundSample(c.instance,b,memoryRead))return false;
            c.art=b.art;c.sampler=b.player;c.phase=b.time;absolute=b.absolute;return true;
        });
    });
    if(!cursor)return;
    role.phase=cursor->phase;role.seconds=cursor->seconds;role.track=cursor->instance;role.sampler=cursor->sampler;
}
inline void Handback(U scope,const bystander::Stage& stage,U began);
inline void Install(U base){
    image=base;stamp=&Stamp;verify=&Verified;readZero=&ZeroOwner;
    by::traceKillStage=&Receipt;by::traceHandback=&Handback;
    constexpr Native taps[]{&Tap<0>,&Tap<1>,&Tap<2>,&Tap<3>};
    for(unsigned i=0;i<4;++i){
        const auto& pin=retail::paired_kill::Pins[i];
        // Skip unsupported live entries before registering a pin. Once admitted,
        // all startup checks and the shared patch-span guard remain authoritative.
        const auto status=ObserveEntry([&]{return pin_match::Strict(base+pin.rva,pin.size,pin.expected);},
            [&]{return pin_match::Matches(base,pin);},[&]{
                return MH_CreateHook(reinterpret_cast<void*>(base+pin.rva),reinterpret_cast<void*>(taps[i]),
                                     reinterpret_cast<void**>(&originals[i]))==MH_OK;
            });
        if(status==Observer::Created)installed.fetch_or(1u<<i);
    }
}
struct Watch {
    Pair p{};
    Actor npc{},player{};
    U last{},exitAt{};
    ModeHistory modes{};
    bool gap{},result{},tail{},closed{};
};
inline U interval{};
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
            journal.Put(row,Match::Body,verify);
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
inline void ModeChange(Watch& w,const Pair& p){
    const int was=w.modes.last;
    if(!w.modes.Observe(p.attacker.pool,p.attacker.mode))return;
    Emit(Kind::ModeRead,p,p.attacker.mode,was);
    if(w.modes.Back())Emit(Kind::Restore,p,p.attacker.mode,was);
}
inline void Result(Watch& w,U name,U enemy){
    if(w.result)return;
    w.result=true;
    Emit(Kind::Successor,w.p,name,enemy);
    Emit(Kind::Struggle,w.p,name,Outcome(static_cast<unsigned>(r28_grab::Classify(name))));
}
inline void Handback(U scope,const bystander::Stage& stage,U began){
    auto& w=watches[1];const auto& p=w.p;
    if(!w.last||w.closed||!HandedBack(p,scope,stage.action,stage.stage,began)||p.move!=stage.move||
       p.hostId!=stage.target.host||p.guestId!=stage.target.guest||
       p.spawner!=stage.target.spawner||p.occurrence!=stage.target.occurrence)return;
    const auto error=GetLastError();
    if(Verified(p)){
        if(!w.result&&!p.victim.instance)Result(w,0,0);
        Emit(Kind::VisualEnd,p);
        w.closed=true;
    }
    SetLastError(error);
}
inline void Gap(Watch& w){
    if(!w.last)return;
    if(!w.gap)Emit(Kind::Gap,w.p);
    w.gap=true;w.modes={};
}
inline void Lose(unsigned seat){
    auto& w=watches[seat];
    if(w.last)Emit(Kind::Lost,w.p);
    Clear(seat);
}
inline void Tail(unsigned seat,const Room& room,U now){
    auto& w=watches[seat];
    if(!w.last)return;
    const auto& old=w.p.attacker;
    if(w.p.room!=room||now<w.last||now-w.last>3000||!w.npc.Matches(old.body)){
        Lose(seat);return;
    }
    const auto body=mem::Player(seat);
    if(body&&(body!=w.p.victim.body||!w.player.Matches(body))){Lose(seat);return;}
    const auto a=Current(w.npc,old.body,false);
    const auto v=body?Current(w.player,body,true):std::optional<Controller>{};
    Role next{},victim{};
    if(!a||!Bind(next,w.npc,old.body,*a)||(body&&(!v||!Bind(victim,w.player,body,*v)))){
        Gap(w);return;
    }
    if(next.pool!=old.pool||old.owner!=next.owner||
       (body&&(victim.pool!=w.p.victim.pool||victim.owner!=w.p.victim.owner))){
        Lose(seat);return;
    }
    const bool departed=body&&!victim.SameController(w.p.victim);
    if(departed)Result(w,v->name,a->name);
    const bool changed=!old.SameController(next);
    if(changed&&old.instance&&!w.exitAt){
        Emit(Kind::Exit,w.p,a->name,v?v->name:0);w.exitAt=now;
    }
    if((changed&&next.instance)||(departed&&victim.instance)){Lose(seat);return;}
    if(!changed&&!w.exitAt&&old.instance&&!w.gap&&!w.closed){
        Pair tail=w.p;tail.attacker=next;tail.attacker.clip=old.clip;
        tail.victim.phase=-1;tail.victim.seconds=0;
        const auto at=Stamp(Kind::Tail);
        Track(tail.attacker);
        if(!at.frame||!old.track||!tail.attacker.track||Restart(old,tail.attacker)||
           room.scope!=enemies::scopeVersion.load()||at.frame!=enemies::WaveFrame()||
           !Recheck(next,false)||mem::Player(seat)!=body||(body&&!Recheck(victim,true))){
            Gap(w);return;
        }
        tail.sampleFrame=at.frame;tail.sampleUs=at.us;
        if(!w.tail||tail.sampleFrame!=w.p.sampleFrame)Emit(Kind::Tail,tail);
        w.tail=true;w.p=tail;
    }else if(!w.exitAt&&!w.closed){
        // An empty or unreadable controller cannot witness a visual handback.
        Gap(w);return;
    }
    if(!w.gap&&Recheck(next,false)){
        Pair observed=w.p;observed.attacker.mode=next.mode;observed.attacker.hp=next.hp;
        ModeChange(w,observed);
    }else Gap(w);
}
inline void Poll(const Room& room,unsigned seat,U now){
    auto& w=watches[seat];
    const auto body=mem::Player(seat);
    if(!body){Tail(seat,room,now);return;}
    const auto player=guest_combat::Identify(body);
    const auto v=Current(player,body,true);
    if(!v){Gap(w);return;}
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
        (!seat&&!FreshOwner(f->sequence,by::traceOwnerPublished,by::source.actors.attackerBody==body))))f=nullptr;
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
    const auto a=Current(npc,enemy,false);
    if(!a){Gap(w);return;}
    const std::array<bystander::ActorRow,2> cast{{
        {enemy,npc.id,npc.handle.slot,npc.handle.generation},
        {body,player.id,player.handle.slot,player.handle.generation}}};
    const bool registered=rows&&bystander::RegisteredPair(seen,*v,cast);
    const bool linked=ordered&&victim_roots::SameHandle(roles[0],npc.handle)&&a&&a->instance&&
        (static_cast<const Action&>(*a)==static_cast<const Action&>(*v)||(a->lineage.Valid()&&a->lineage==v->lineage));
    Pair p{};p.room=room;p.copy=seat!=0;p.registered=registered||linked;
    if(f){
        Signed(p,*f);
        p.playing=seat&&by::active.playing&&by::active.scope==room.scope&&by::active.stage.action==p.action&&
            by::active.stage.stage==p.stage&&by::active.actors.attackerBody==body&&by::active.actors.defenderBody==enemy&&
            by::active.actors.attacker==player&&by::active.actors.defender==npc;
        p.visual=p.playing?by::active.began:0;
        const auto proof=f->move.roles.proof;
        const bool owner=!seat&&by::source.player==static_cast<const Action&>(*v)&&by::source.actors.defender==npc&&(proof==bystander::RoleProof::RegisteredRows||proof==bystander::RoleProof::SeparateControllers);
        if(!p.registered&&!p.playing&&!owner){Tail(seat,room,now);return;}
    }else{
        if(!p.registered){Tail(seat,room,now);return;}
        const auto def=v->definition;
        const auto read=enemy_animation::Family(enemy)==2?victim_roots::HumanRoleClip:victim_roots::RoleClip;
        read(def,1,p.victim.clip);
        if(!linked||!read(a->definition,0,p.attacker.clip))
            read(def,0,p.attacker.clip);
        nr_enemy::View view{};
        const bool inspected=enemies::book.TryObserveLocal(npc.id,view);
        p.move=v->name;p.enemyMove=a?a->name:0;
        if(view.key.id==npc.id&&view.key.run==room.run&&view.key.encounter==room.encounter){
            p.hostId=room.host?npc.id:view.peerId;p.guestId=room.host?view.peerId:npc.id;
            p.spawner=view.key.spawner;p.occurrence=view.key.occurrence;
        }else if(!inspected&&w.last&&!w.exitAt&&w.p.room==room&&w.npc==npc&&w.player==player&&
                 w.p.victim.instance==v->instance&&w.p.victim.allocation==v->generation){
            p.hostId=w.p.hostId;p.guestId=w.p.guestId;p.spawner=w.p.spawner;p.occurrence=w.p.occurrence;
        }
    }
    const auto at=Stamp(Kind::Sample);
    if(!p.move||!at.frame||!Bind(p.victim,player,body,*v)||!Bind(p.attacker,npc,enemy,*a)){
        Gap(w);return;
    }
    Track(p.attacker);Track(p.victim);
    if(!Verified(p)||at.frame!=enemies::WaveFrame()||(registered&&tw_player_paired::detail::Observe(mem::game,body,true)!=seen)||
       Current(player,body,true)!=v||Current(npc,enemy,false)!=a){
        Gap(w);return;
    }
    p.sampleUs=at.us;p.sampleFrame=at.frame;
    const bool same=w.last&&!w.gap&&!w.exitAt&&!w.closed&&!w.tail&&w.p.Same(p)&&
        !Restart(w.p.attacker,p.attacker)&&!Restart(w.p.victim,p.victim);
    if(same&&w.p.sampleFrame==at.frame)return;
    if(!same){
        if(w.last){
            const bool sameBodies=w.p.room==room&&w.npc==npc&&w.player==player;
            if(sameBodies&&!w.gap&&!w.exitAt&&!w.closed){
                if(!w.p.victim.SameController(p.victim))Result(w,v->name,a->name);
                if(w.p.attacker.instance&&!w.p.attacker.SameController(p.attacker))
                    Emit(Kind::Exit,w.p,a->name,v->name);
            }
            if(!w.exitAt&&!w.closed)Emit(Kind::Lost,w.p);
        }
        w={};w.npc=npc;w.player=player;
        npcSlots[seat]=npc.handle.slot;watched[seat*2]=body;watched[seat*2+1]=enemy;
    }
    p.interval=same?w.p.interval:++interval;
    ModeChange(w,p);
    w.p=p;w.last=now;
    Emit(same?Kind::Sample:Kind::Start,p);
    if(!same){
        const auto known=Outcome(static_cast<unsigned>(r28_grab::Classify(p.move)));
        if(known)Emit(Kind::Struggle,p,p.move,known);
    }
}
inline void Poll(void* context,bool held){
    if(!context||held||!r15_context::OwnsIdleFrame())return;
    const auto error=GetLastError();
    const auto& link=by::traceKillLink;const auto scope=enemies::scopeVersion.load();
    const auto room=Where(link,scope);const auto now=GetTickCount64();
    for(unsigned i=0;i<2;++i){
        if(!scope||scope!=by::scriptScope||!link.hostBoot||!link.joinBoot||!link.run||!link.encounter||!enemies::worldActive||!native_join::shared.actorAllowed){
            if(watches[i].last){Emit(Kind::Lost,watches[i].p);Clear(i);}
        }else Poll(room,i,now);
    }
    SetLastError(error);
}
}
