// SPDX-License-Identifier: GPL-3.0-only
// Included inside coop_revive_health. Observation only. Never call Inspect
// in a recorder, since it advances the rescue channel.
namespace dc=death_choice;
inline dc::Life TraceLife(U body,unsigned seat=0){
    if(!dc::enabled||!body||body!=(seat?partnerBody.load():ownerBody.load()))return {};
    Pair p{};
    {
        std::unique_lock guard(pairMutex,std::try_to_lock);
        if(!guard.owns_lock()){++dc::decisions.lost;return {};}
        p=bound;
    }
    const auto& current=seat?p.partner:p.physical;
    if(body!=current.body||!current.actor.Matches(body))return {};
    dc::Life l{body,current.actor.handle.slot,current.actor.id,p.binding,p.link.run,p.link.encounter,p.version,
        0,0,current.actor.handle.generation,seat,p.link.host,p.link.hostBoot,p.link.joinBoot};
    const auto old=dc::watch[seat].load();
    if(old.body==body&&old.generation==l.generation&&old.binding==l.binding&&old.slot==l.slot&&old.actor==l.actor&&
       old.run==l.run&&old.encounter==l.encounter&&old.hostBoot==l.hostBoot&&old.guestBoot==l.guestBoot&&old.scope==l.scope)return old;
    return l;
}
inline dc::Life TracePool(U pool){
    if(!dc::enabled||!pool)return {};
    const auto body=ownerBody.load();U secondary{};
    if(!body||(pool!=ownerComponent.load()&&(!mem::Read(body+0x2010,secondary)||secondary!=pool)))return {};
    return TraceLife(body);
}
inline void Pools(dc::Life life,const char* event,bool retain){
    if(!life.body)return;
    U primary{},down{},table{};Health a{},b{};
    const auto valid=[](U key,U& v){return key&&mem::Read(key,v)&&v==mem::game+guest_combat::HealthVtable;};
    const bool first=mem::Read(life.body+0x610,primary)&&valid(primary,table)&&Vitals(primary,a);
    const bool second=mem::Read(life.body+0x2010,down)&&valid(down,table)&&Vitals(down,b);
    dc::Record(life,event,{primary,first?U(a.current):UINT64_MAX,dc::Bits(a.fraction),U(a.armor),
        down,second?U(b.current):UINT64_MAX,dc::Bits(b.fraction),U(b.armor),dc::Bits(a.multiplier),
        dc::Bits(a.difficulty),first&&a.current==0,second&&b.current==0},retain);
}
inline void AttackInputs(dc::Life life,U event,U hit,U source,U spawner,unsigned occurrence){
    if(!life.body||!event)return;
    U weapon{},joint{};unsigned type{},parts{},points{};std::uint8_t flags{};float amount{};
    const bool typed=mem::Read(event+0x18,type)&&mem::Read(event+0x20,weapon)&&mem::Read(event+0x40,amount);
    const bool contact=typed&&!type&&mem::Read(event+0x48,parts)&&parts&&mem::Read(event+0x50,joint);
    const bool bullet=typed&&!type&&mem::Read(event+0x9b4,flags);
    dc::Record(life,"attack",{hit,event,source,spawner,occurrence,typed?type:UINT64_MAX,weapon,
        dc::Bits(amount),contact?joint:0,bullet?U(flags&1):UINT64_MAX,parts,flags});
    std::array<float,4> point{},ray{};
    if(typed&&!type&&mem::Read(event+0x44,points)&&mem::Read(event+0x110,point)&&mem::Read(event+0x120,ray))
        dc::Record(life,"contact",{points,dc::Bits(point[0]),dc::Bits(point[1]),dc::Bits(point[2]),
            dc::Bits(ray[0]),dc::Bits(ray[1]),dc::Bits(ray[2])});
}
struct WriteTrace {
    DWORD before=GetLastError();
    dc::Life life;
    dc::Scope scope;
    WriteTrace(U pool,const char* event,U value,U caller,U flags=0):
        life(TracePool(pool)),scope(life,event,{pool,value,caller,flags}){
        if(life.body)Pools(life,"before",false);
        SetLastError(before);
    }
    ~WriteTrace(){
        if(!life.body)return;
        const auto error=GetLastError();
        const auto after=TraceLife(life.body);
        if(after.body&&life.generation==after.generation)Pools(after,"after",after.episode!=life.episode);
        else dc::Record(life,"life-lost");
        SetLastError(error);
    }
};
inline void DownObserved(const dc::Presentation& presentation){
    auto life=TraceLife(ownerBody.load());
    if(!life.body)return;
    life=dc::Arm(life,presentation);
    Pools(life,"down-committed",true);
}
inline void ObserveSeats(const coop_revive::View& state){
    if(!dc::enabled)return;
    for(unsigned i=0;i<2;++i){
        auto old=dc::watch[i].load();
        const U episode=i?(state.remoteDown?state.remoteEpisode:0):(state.localDown?state.localEpisode:0);
        if(!episode){
            if(old.body&&dc::watch[i].compare_exchange_strong(old,{}))
                dc::Record(old,state.terminal?"terminal":"released",{state.localRescuedEpisode,state.remoteRescuedEpisode},true);
            continue;
        }
        const auto life=TraceLife(i?partnerBody.load():ownerBody.load(),i);
        if(life.body&&life.binding==state.binding&&life.episode!=episode)dc::Arm(life,{episode});
    }
}
