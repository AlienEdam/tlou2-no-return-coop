// SPDX-License-Identifier: GPL-3.0-only
namespace standalone::paired_down::native {
namespace by=bystander::native;
namespace hp=coop_revive_health;
namespace vr=victim_roots;
struct Cast {
    U scope{},binding{};
    Actor victim{},npc{};
    nr_enemy::Key key{};
    U peer{};
    std::array<Controller,2> actions{};
    std::array<U,2> clips{};
    bool operator==(const Cast&)const=default;
};
struct Pending {
    Cast cast{};
    Wait wait{};
    std::array<Track,2> clocks{};
    hp::Pair original{};
    Death death{};
    U release{};
    bool settling{};
};
// Workers publish an immutable decision. The VM alone advances the two
// clocks. A reader pins retired records without waiting on another thread.
struct Entry {Pending initial;Entry* next{};};
inline std::atomic<Entry*> live{};
// Only the first candidate consults the roster. Concurrent copies of the same
// lethal request follow its decision even before publication. On refusal the
// first callback still carries that injury through ordinary health handling.
inline std::atomic<std::shared_ptr<const Pending>> admitting{};
inline std::atomic<unsigned> readers{};
struct Read {
    const Entry* entry;
    Read(){++readers;entry=live.load();}
    ~Read(){--readers;}
    Read(const Read&)=delete;
};
inline Entry* retired{};
inline Pending progress{};
inline void Retire(U now){
    lastWait=now>=progress.wait.since?now-progress.wait.since:0;
    auto* old=live.exchange(nullptr);
    old->next=retired;retired=old;progress={};
}
inline void Collect(){
    if(!readers.load())while(retired){auto* old=retired;retired=old->next;delete old;}
}
inline bool Names(const Action& a,const Cast& cast){
    std::array<mem::Handle,4> slots{};
    return a.instance&&mem::Read(a.instance+0x1108,slots)&&
        vr::SameHandle(slots[0],cast.npc.handle)&&vr::SameHandle(slots[1],cast.victim.handle)&&
        vr::NoActor(slots[2])&&vr::NoActor(slots[3]);
}
inline bool Identify(U event,U body,Cast& cast,Witness& witness){
    mem::Handle attacker{};
    float raw{};
    if(!event||!body||body!=hp::ownerBody.load()||!guest_combat::Amount(event,raw)||
       !guest_combat::NativeFinisherMarker(guest_combat::NativeCause(mem::game,event),raw)||
       !mem::Read(event+8,attacker)||!attacker.slot)return false;
    const auto enemy=mem::Resolve(attacker);
    if(!enemy||enemy==body||enemy==mem::Player(1)||!r20_off_guard::Infected(enemy))return false;
    const auto victim=guest_combat::Identify(body),npc=guest_combat::Identify(enemy);
    if(!victim.id||!npc.id||npc.id==victim.id||!vr::SameHandle(npc.handle,attacker))return false;
    const auto v=Current(victim,body,true),a=Current(npc,enemy,false);
    if(!v||!a||!Linked(*v,*a))return false;
    cast={enemies::scopeVersion.load(),0,victim,npc,{},0,{*v,*a}};
    if(!Names(*v,cast)||!Names(*a,cast)||!vr::RoleClip(v->definition,1,cast.clips[0])||
       !vr::RoleClip(a->definition,0,cast.clips[1]))return false;
    Witness seen{victim.id,npc.id,cast.scope,{*v,*a},cast.clips,{},raw,
                 {victim.handle.slot,victim.handle.generation,npc.handle.slot,npc.handle.generation}};
    for(unsigned i=0;i<2;++i){
        const auto t=Sample(i?enemy:body,cast.clips[i]);
        if(!t||seen.clocks[i].Read(t->instance,t->sampler,t->phase)==State::Missing)return false;
    }
    if(Current(npc,enemy,false)!=a||Current(victim,body,true)!=v||!Names(*v,cast)||!Names(*a,cast))return false;
    witness=seen;return true;
}
inline void Capture(U event,U body,Witness& witness){
    Cast cast{};
    if(Shared(enemies::scopeVersion.load()))Identify(event,body,cast,witness);
}
inline bool SamePlayback(const Witness& before,const Witness& now){
    if(!before.scope||before.scope!=now.scope||before.actions!=now.actions||before.clips!=now.clips||
       before.victim!=now.victim||before.npc!=now.npc||before.raw!=now.raw||before.handles!=now.handles)return false;
    for(unsigned i=0;i<2;++i){
        auto t=before.clocks[i];const auto& n=now.clocks[i];
        if(t.Read(n.layer,n.sampler,n.phase)==State::Abort)return false;
    }
    return true;
}
inline bool Duplicate(const Pending& old,const Pending& next){
    const auto& a=old.cast;const auto& b=next.cast;
    if(a.scope!=b.scope||a.victim!=b.victim||a.npc!=b.npc||a.actions!=b.actions||a.clips!=b.clips||
       old.original.physical.component!=next.original.physical.component)return false;
    for(unsigned i=0;i<2;++i){
        auto t=old.clocks[i];const auto& n=next.clocks[i];
        if(t.Read(n.layer,n.sampler,n.phase)==State::Abort)return false;
    }
    ++repeated;return true;
}
inline bool Intercept(Death death,U pool,U now){
    namespace pins=retail::partner_floor;
    const auto* hit=guest_combat::physicalBlow.Get();
    if(!hit||!hit->witness.scope||!pool||hp::EnvironmentDelivery::current||hp::ActorDelivery::current||
       hp::Replaying(pool)||!hp::stockSet||!guest_combat::originalHealth)return false;
    const auto rva=death.caller-mem::game;
    const bool debit=rva==guest_combat::FinisherReturn&&death.flags==std::array<std::uint8_t,4>{0,0,1,0};
    const bool response=death.why==Signal::Debit?debit:
        std::find(pins::KillReturns.begin(),pins::KillReturns.begin()+3,rva)!=pins::KillReturns.begin()+3;
    Pending next{};Witness nowPlaying{};
    if(!Related(death.why,true,response,death.amount==hit->witness.raw)||
       !Identify(hit->incomingEvent,hit->incomingTarget,next.cast,nowPlaying)||
       !SamePlayback(hit->witness,nowPlaying))return false;
    next.clocks=nowPlaying.clocks;next.original.physical.component=pool;
    Read guard;
    if(guard.entry)return Duplicate(guard.entry->initial,next);
    auto& c=next.cast;
    if(pool!=hp::ownerComponent.load()||!Shared(c.scope)||!enemies::worldActive)return false;
    hp::Target target{};
    if(!hp::Resolve(pool,now,target)||!target.owner||target.Body().actor!=c.victim||
       target.pair.version!=c.scope||!target.pair.link.Fresh(now))return false;
    const auto view=coop_revive::channel.Inspect(now);
    if(view.binding!=target.pair.binding||!view.armed||view.terminal||view.localDown)return false;
    std::shared_ptr<const Pending> prior{};
    std::shared_ptr<const Pending> admission;
    try{admission=std::make_shared<const Pending>(next);}
    catch(const std::bad_alloc&){return false;}
    if(!admitting.compare_exchange_strong(prior,admission))
        return Duplicate(*prior,next);
    struct ReleaseAdmission {~ReleaseAdmission(){admitting.store(nullptr);}} releaseAdmission;
    if(auto* raced=live.load())return Duplicate(raced->initial,next);
    nr_enemy::View row{};
    if(!enemies::book.TryLocal(c.npc.id,row)){
        const auto* raced=live.load();return raced&&Duplicate(raced->initial,next);
    }
    if(!row.AdmitsBody(c.npc.id,c.npc.handle.slot,c.npc.handle.generation)||
       !row.key||row.key.id!=c.npc.id||!row.peerId||row.friendly||row.killed||row.peerKilled||
       row.key.run!=target.pair.link.run||row.key.encounter!=target.pair.link.encounter||
       !hp::Current(target.pair,target.Body(),true))return false;
    c.key=row.key;c.peer=row.peerId;c.binding=target.pair.binding;
    next.original=target.pair;next.death=death;next.wait.since=now;
    auto* candidate=new(std::nothrow) Entry{next};
    if(!candidate)return false;
    Entry* expected{};
    if(!live.compare_exchange_strong(expected,candidate)){
        delete candidate;return Duplicate(expected->initial,next);
    }
    lastSignal=static_cast<U>(death.why)+1;lastBinding=c.binding;lastMove=c.actions[0].name;++accepted;
    return true;
}
inline State Observe(Pending& p,unsigned index){
    const auto& c=p.cast;
    const auto& who=index?c.npc:c.victim;
    const auto body=mem::Resolve(who.handle);
    if(!body||!who.Matches(body))return State::Abort;
    const auto a=Current(who,body,index==0);
    auto& clock=p.clocks[index];
    if(!a)return State::Missing;
    if(!a->instance&&clock.phase==1)return State::Ended;
    if(*a!=c.actions[index]||!Names(*a,c))return State::Abort;
    const auto sample=Sample(body,c.clips[index]);
    if(Current(who,body,index==0)!=a||!Names(*a,c))return State::Abort;
    return sample?clock.Read(sample->instance,sample->sampler,sample->phase):clock.Read(0,0,-1);
}
inline bool OwnsSource(const Cast& c,U scope){
    const auto& s=by::source;
    return c.scope==scope&&by::scriptScope==scope&&s.last.sequence&&!s.last.move.victim&&
        s.actors.attacker==c.victim&&s.actors.defender==c.npc&&s.player==c.actions[0]&&
        s.enemy==c.actions[1]&&s.actors.enemy==c.key&&s.actors.peer==c.peer&&s.last.move.clips==c.clips;
}
inline bool Holding(U scope){
    const auto* record=live.load(); // VM only, also the sole reclaimer.
    return record&&OwnsSource(record->initial.cast,scope);
}
inline bool Measure(U scope,std::array<float,2>& measured){
    if(!Holding(scope))return false;
    auto p=progress.cast.binding?progress:live.load()->initial;
    for(unsigned i=0;i<2;++i){
        const auto state=Observe(p,i);
        if(state!=State::Playing&&state!=State::Ended)return false;
        measured[i]=p.clocks[i].phase;
    }
    return Holding(scope);
}
inline U Release(const Cast& c,void* vm,U now){
    if(!OwnsSource(c,enemies::scopeVersion.load()))return 0;
    by::retiredPair={c.scope,0,c.victim,c.npc,c.actions[0],c.actions[1]};
    by::releasedPair={};
    by::EndSource({mem::game,vm},c.scope,now);
    return by::releasedPair.wire; // Only this call can supply the receipt key.
}
inline bool Floor(const hp::Seat& seat){
    hp::Health health{};bool dead{};
    if(hp::SeatCurrent(seat,true)&&hp::SetLivingFloor(seat)&&hp::Vitals(seat.component,health)&&
       health.current==1&&health.fraction==0&&hp::Dead(seat,dead)&&!dead&&hp::SeatCurrent(seat,true))return true;
    ++floorFailures;return false;
}
inline void Replay(const hp::Seat& seat,const Death& death){
    auto* component=reinterpret_cast<void*>(seat.component);
    hp::Replay::Invoke(&seat,[&]{
        const auto& f=death.flags;
        if(death.why==Signal::Set)hp::stockSet(component,0);
        else guest_combat::originalHealth(component,death.amount,f[0],f[1],f[2],f[3]);
    });
    ++replays;
}
enum class Life {Unknown,Replaced,Same};
inline Life Verify(const Pending& p,hp::Seat& seat){
    const auto card=hp::CurrentCard();
    if(!card.task||!card.definition||!card.node||!card.sub)return Life::Unknown;
    if(!p.original.place.Matches(card,true))return Life::Replaced;
    seat=hp::ReadSeat(0);
    if(!seat.body||!hp::SeatCurrent(seat,true))return Life::Unknown;
    if(seat.actor!=p.cast.victim||seat.body!=p.original.physical.body)return Life::Replaced;
    bool dead{};
    if(!hp::Dead(seat,dead))return Life::Unknown;
    return dead?Life::Replaced:Life::Same;
}
// Rescue presentation requires a published patient on the next frame.
// Refresh a standing snapshot cleared by pause while the channel is still
// standing. BindRefusal for a new patient would otherwise require it already.
inline bool Ready(const Pending& p,const hp::Seat& seat,U now){
    if(!hp::Current(p.original,seat,true))return false;
    if(hp::BindRefusal(now))return false;
    const auto bound=hp::Snapshot();
    return bound.version==p.cast.scope&&bound.binding==p.cast.binding&&bound.physical.actor==seat.actor&&
        bound.physical.body==seat.body&&bound.physical.component==seat.component&&
        p.original.place.Matches(bound.place,false)&&hp::Current(bound,seat,true);
}
inline bool Superseded(const coop_revive::View& view){
    return view.terminal||view.deathVerdict.cause!=coop_revive::Cause::None||view.localDown;
}
inline void Tick(void* vm,U now,bool held){
    if(held||!vm||!r15_context::OwnsIdleFrame())return;
    Collect();
    auto* record=live.load();
    if(!record)return;
    auto& p=progress;
    if(!p.cast.binding)p=record->initial;
    const auto& c=p.cast;
    const auto view=coop_revive::channel.Inspect(now);
    hp::Seat seat{};
    const auto life=Verify(p,seat);
    if(Superseded(view)||life==Life::Replaced){
        Release(c,vm,now);++cancelled;Retire(now);return;
    }
    const auto& pair=p.original; // The standing snapshot can be empty for a frame after pause.
    const bool connected=view.binding==c.binding&&!view.detached&&Shared(c.scope)&&
        c.scope==enemies::scopeVersion.load()&&!hp::Closing(pair.place.start)&&enemies::worldActive;
    if(!p.settling){
        auto& channel=bystander::FromOwner(pair.link.host);
        const bool receipt=p.release&&channel.HandedBack(c.scope,p.release);
        auto result=!connected?Result::Interrupted:p.wait.Step(now,
            p.wait.released?State::Ended:Observe(p,0),p.wait.released?State::Ended:Observe(p,1),receipt);
        if(result==Result::Release){
            p.release=Release(c,vm,now);
            result=p.release?Result::Wait:Result::LostReceipt;
        }
        if(result==Result::Wait)return;
        if(!p.wait.released)Release(c,vm,now);
        p.settling=true;
        if(result==Result::Interrupted)++aborted;
        if(result==Result::Expired)++expired;
        if(result==Result::LostReceipt)++unconfirmed;
        if(result==Result::Finish)++handbacks;
    }
    // Expiry ends animation waiting even across a read gap. Only a verified
    // physical life permits a write. A blank snapshot never forgives a death.
    if(life==Life::Unknown){++unreadable;return;}
    if(connected&&Ready(p,seat,now)&&Down(coop_revive::channel,now,c.binding,[&]{
        return !hp::Closing(pair.place.start)&&pair.place.Matches(hp::CurrentCard(),false)&&Floor(seat);
    })){
        hp::watchPatientComponent=true;++downs;
    }else{
        const auto check=Verify(p,seat);
        if(check==Life::Unknown){++unreadable;return;}
        bool retry=false;
        if(check!=Life::Same||!coop_revive::channel.ReplayStanding(now,[&]{
            const auto finalLife=Verify(p,seat);
            if(finalLife==Life::Unknown){retry=true;return;}
            if(finalLife==Life::Same&&seat.component==p.original.physical.component)Replay(seat,p.death);
            else ++cancelled;
        }))++cancelled;
        if(retry){++unreadable;return;}
    }
    Retire(now);
}
}
