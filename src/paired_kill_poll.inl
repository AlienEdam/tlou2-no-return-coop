// SPDX-License-Identifier: GPL-3.0-only
// Included inside the native observer and its synthetic memory fixture.
inline void Signed(Pair& p,const bystander::Frame& f){
    const auto& s=f.move;
    p.action=s.action;p.stage=s.stage;p.wire=f.sequence;p.move=s.move;p.enemyMove=s.enemyMove;
    p.spawner=s.target.spawner;p.occurrence=s.target.occurrence;p.hostId=s.target.host;p.guestId=s.target.guest;
    p.victim.clip=s.clips[0];p.attacker.clip=s.clips[1];p.victim.seconds=s.seconds[0];p.attacker.seconds=s.seconds[1];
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
    role.lineage=c.lineage.id;role.step=c.lineage.step;role.context=c.lineage.context;
    role.pool=h->pool;role.hp=h->hp;role.fraction=h->fraction;role.mode=h->mode;
    return true;
}
inline bool Recheck(const Role& expected,bool player){
    const auto who=guest_combat::Identify(expected.body);
    if(who.id!=expected.id||who.handle.slot!=expected.slot||who.handle.generation!=expected.generation)return false;
    const auto c=Current(who,expected.body,player);
    Role actual{};
    return c&&Bind(actual,who,expected.body,*c)&&expected.SameIdentity(actual);
}
// Both resident controllers must currently name the same ordered cast.
// Early registration on the player alone is evidence, never a playback clock.
inline bool Names(const Role& owner,const Pair& p){
    std::array<mem::Handle,4> slots{};
    return owner.instance&&mem::Read(owner.instance+0x1108,slots)&&
        slots[0].slot==p.attacker.slot&&slots[0].generation==p.attacker.generation&&
        slots[1].slot==p.victim.slot&&slots[1].generation==p.victim.generation&&
        victim_roots::NoActor(slots[2])&&victim_roots::NoActor(slots[3]);
}
inline bool Verified(const Pair& pair){
    return pair.registered&&pair.Mutual()&&Names(pair.attacker,pair)&&Names(pair.victim,pair)&&
        pair.room.scope==enemies::scopeVersion.load()&&mem::Player(pair.copy)==pair.victim.body&&
        Recheck(pair.attacker,false)&&Recheck(pair.victim,true)&&mem::Player(pair.copy)==pair.victim.body;
}
inline bool ZeroOwner(U pool,Role& out,unsigned& seat,int& hp){
    for(unsigned i=0;i<2;++i){
        const U body=mem::Player(i);U current{};
        if(!body||!mem::Read(body+0x610,current)||current!=pool)continue;
        const auto who=guest_combat::Identify(body);
        const auto c=Current(who,body,true);
        if(!c||!Bind(out,who,body,*c)||out.hp<0||out.pool!=pool||!Recheck(out,true)||mem::Player(i)!=body)return false;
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
// The cached poll predates dispatch. Re-read both selected samplers without
// publishing an end or silently advancing the cached poll.
inline PlaybackCheck RequestPlayback(const Pair& p,std::array<float,2>& phases){
    auto a=p.attacker,v=p.victim;
    Track(a);Track(v);
    if(!Verified(p))return PlaybackCheck::IdentityLost;
    phases={a.phase,v.phase};
    const auto changed=[](const Role& old,const Role& now){
        return old.track&&now.track&&(old.track!=now.track||old.sampler!=now.sampler);
    };
    if(changed(p.attacker,a)||changed(p.victim,v))return PlaybackCheck::Changed;
    if((a.phase>=0&&a.phase<p.attacker.phase)||(v.phase>=0&&v.phase<p.victim.phase))
        return PlaybackCheck::Rewound;
    if(!a.track||!v.track||!p.attacker.track||!p.victim.track)return PlaybackCheck::Missing;
    return PlaybackCheck::Checked;
}
struct Watch {
    Pair p{};
    Actor npc{},player{};
    U last{},exitAt{};
    ModeHistory modes{};
    bool gap{},result{},tail{},closed{},replaced{};
};
inline U interval{};
inline std::array<Watch,2> watches{};
inline std::array<std::atomic<U>,4> watched{};
inline std::array<std::atomic<U>,2> npcSlots{};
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
}
inline void Result(Watch& w,U name,U enemy){
    if(w.result||w.gap)return;
    w.result=true;
    if(w.closed||w.exitAt||w.tail){
        // Retain the original interval only as a reference. A later action
        // cannot establish why the pair ended.
        auto raw=w.p;raw.registered=false;
        Emit(Kind::Successor,raw,name,enemy);
        return;
    }
    Emit(Kind::Successor,w.p,name,enemy);
    Emit(Kind::Struggle,w.p,name,Outcome(static_cast<unsigned>(r28_grab::Classify(name))));
}
inline void Handback(U scope,const bystander::Stage& stage,U began){
    auto& w=watches[1];const auto& p=w.p;
    if(!w.last||w.gap||w.closed||!HandedBack(p,scope,stage.action,stage.stage,began)||p.move!=stage.move||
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
    if(w.gap){
        Pair raw{};raw.room=room;raw.copy=seat!=0;raw.attacker=next;raw.victim=victim;
        Emit(Kind::Separate,raw,v?v->name:0,a->name);
        Clear(seat);return;
    }
    if(next.pool!=old.pool||old.owner!=next.owner||
       (body&&(victim.pool!=w.p.victim.pool||victim.owner!=w.p.victim.owner))){
        Lose(seat);return;
    }
    if(room.scope!=enemies::scopeVersion.load()||!Recheck(next,false)||mem::Player(seat)!=body||
       (body&&!Recheck(victim,true))){Gap(w);return;}
    const bool departed=body&&!victim.SameController(w.p.victim);
    if(departed)Result(w,v->name,a->name);
    const bool changed=!old.SameController(next);
    if(changed&&old.instance&&!w.exitAt){
        Emit(Kind::Exit,w.p,a->name,v?v->name:0);w.exitAt=now;
    }
    if(w.exitAt&&next.instance){
        // The replacement cannot speak for the old action or its protection.
        // Keep only the bounded opportunity to observe the victim leaving.
        if(!w.replaced){Emit(Kind::Lost,w.p);w.replaced=true;w.modes={};}
        if(w.result)Clear(seat);
        return;
    }
    if(w.replaced){if(w.result)Clear(seat);return;}
    if(!changed&&!w.exitAt&&old.instance&&!w.gap&&!w.closed){
        Pair tail=w.p;tail.registered=false;tail.attacker=next;tail.attacker.clip=old.clip;
        tail.victim.phase=-1;tail.victim.seconds=0;
        const auto at=Stamp(Kind::Tail);
        Track(tail.attacker);
        // Missing tail playback closes the clock, not the independently
        // rechecked controller and component observations.
        if(!old.track||!tail.attacker.track||Restart(old,tail.attacker)){
            tail.attacker.phase=-1;tail.attacker.seconds=0;
            tail.attacker.track=tail.attacker.sampler=0;
        }
        if(!at.frame||room.scope!=enemies::scopeVersion.load()||at.frame!=enemies::WaveFrame()||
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
        Pair observed=w.p;
        if(w.exitAt){observed.attacker=next;observed.registered=false;}
        observed.attacker.mode=next.mode;observed.attacker.hp=next.hp;
        observed.attacker.fraction=next.fraction;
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
    if(v->name==::standalone::grab_replay::standingMove)
        ::standalone::history_log::Keep(::standalone::history_log::Bite,"stock slots",
            "scope seat player generation actionTag allocation move read holderSlotTag holderGeneration victimSlotTag victimGeneration",
            {room.scope,seat,player.id,player.handle.generation,::standalone::obs::Tag(v->instance),v->generation,v->name,slots,
             ::standalone::obs::Tag(roles[0].slot),roles[0].generation,::standalone::obs::Tag(roles[1].slot),roles[1].generation});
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
    // A replacement attacker cannot witness the old attacker's exit or mode.
    // Verify the victim independently, even for a one-sided new cast.
    if(w.last&&!w.gap&&!w.result&&w.p.room==room&&w.player==player&&w.npc!=npc&&
       now>=w.last&&now-w.last<=3000&&w.p.victim.body==body){
        Role next{};
        if(Bind(next,player,body,*v)&&next.owner==w.p.victim.owner&&next.pool==w.p.victim.pool&&
           !next.SameController(w.p.victim)&&Recheck(next,true)&&mem::Player(seat)==body&&
           room.scope==enemies::scopeVersion.load()){
            auto raw=w.p;raw.registered=false;
            Emit(Kind::Successor,raw,v->name,0);w.result=true;
        }
    }
    const auto a=Current(npc,enemy,false);
    if(!a){Gap(w);return;}
    const std::array<bystander::ActorRow,2> cast{{
        {enemy,npc.id,npc.handle.slot,npc.handle.generation},
        {body,player.id,player.handle.slot,player.handle.generation}}};
    const bool registered=rows&&bystander::RegisteredPair(seen,*v,cast);
    Pair p{};p.room=room;p.copy=seat!=0;
    const auto at=Stamp(Kind::Sample);
    if(!at.frame||!Bind(p.victim,player,body,*v)||!Bind(p.attacker,npc,enemy,*a)){
        Gap(w);return;
    }
    p.move=v->name;p.enemyMove=a->name;
    if(Names(p.victim,p))p.victim.partner=npc.id;
    if(Names(p.attacker,p))p.attacker.partner=player.id;
    p.registered=p.Mutual();
    if(!p.registered){
        if(!rows&&!ordered){Tail(seat,room,now);return;}
        // A readable empty NPC action ends the old playback even while the
        // victim still lists its cast. Follow only that attacker's component.
        if(w.last&&w.p.room==room&&w.npc==npc&&w.player==player&&
           !w.gap&&(w.closed||w.exitAt||!w.p.attacker.SameController(p.attacker)||
                   !w.p.victim.SameController(p.victim))){
            Tail(seat,room,now);
            if((w.exitAt&&!w.replaced)||w.gap||w.closed)return;
        }else if(w.last)Lose(seat);
        Emit(Kind::Cast,p,registered,ordered);
        return;
    }
    if(f&&(v->name!=f->move.move||(f->move.enemyMove&&a->name!=f->move.enemyMove)))f=nullptr;
    if(f){
        Signed(p,*f);
        p.playing=seat&&by::active.playing&&by::active.scope==room.scope&&by::active.stage.action==p.action&&
            by::active.stage.stage==p.stage&&by::active.actors.attackerBody==body&&by::active.actors.defenderBody==enemy&&
            by::active.actors.attacker==player&&by::active.actors.defender==npc;
        p.visual=p.playing?by::active.began:0;
    }else{
        nr_enemy::View view{};
        const bool inspected=enemies::book.TryObserveLocal(npc.id,view);
        if(view.AdmitsBody(npc.id,npc.handle.slot,npc.handle.generation)&&view.key.id==npc.id&&view.key.run==room.run&&view.key.encounter==room.encounter){
            p.hostId=room.host?npc.id:view.peerId;p.guestId=room.host?view.peerId:npc.id;
            p.spawner=view.key.spawner;p.occurrence=view.key.occurrence;
        }else if(!inspected&&w.last&&!w.exitAt&&w.p.room==room&&w.npc==npc&&w.player==player&&
                 w.p.victim.instance==v->instance&&w.p.victim.allocation==v->generation){
            p.hostId=w.p.hostId;p.guestId=w.p.guestId;p.spawner=w.p.spawner;p.occurrence=w.p.occurrence;
        }
    }
    // Neither a signed clip nor the other performer's definition supplies a local clock.
    p.attacker.clip=p.victim.clip=0;
    const auto read=enemy_animation::Family(enemy)==2?victim_roots::HumanRoleClip:victim_roots::RoleClip;
    U clip{};
    if(read(a->definition,0,clip))p.attacker.clip=clip;
    if(read(v->definition,1,clip))p.victim.clip=clip;
    Track(p.attacker);Track(p.victim);
    if((rows&&!registered)||!Verified(p)||at.frame!=enemies::WaveFrame()||(registered&&tw_player_paired::detail::Observe(mem::game,body,true)!=seen)||
       Current(player,body,true)!=v||Current(npc,enemy,false)!=a){
        Gap(w);return;
    }
    p.sampleUs=at.us;p.sampleFrame=at.frame;
    // Handback closes timing even if the two original handles remain live
    // for another poll. Keep the independent cleanup watch.
    if(w.last&&w.closed&&!w.gap&&w.p.room==room&&w.npc==npc&&w.player==player&&
       w.p.attacker.SameController(p.attacker)&&w.p.victim.SameController(p.victim)&&
       (!p.attacker.track||!Restart(w.p.attacker,p.attacker))&&
       (!p.victim.track||!Restart(w.p.victim,p.victim))){
        Tail(seat,room,now);return;
    }
    const bool same=w.last&&!w.gap&&!w.exitAt&&!w.closed&&!w.tail&&w.p.Same(p)&&
        !Restart(w.p.attacker,p.attacker)&&!Restart(w.p.victim,p.victim);
    if(same&&w.p.sampleFrame==at.frame)return;
    if(!same){
        if(w.last){
            const bool sameBodies=w.p.room==room&&w.npc==npc&&w.player==player;
            if(sameBodies&&!w.gap){
                if(!w.p.victim.SameController(p.victim))Result(w,v->name,a->name);
                if(!w.exitAt&&w.p.attacker.instance&&!w.p.attacker.SameController(p.attacker))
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
