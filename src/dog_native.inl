// Included in enemies. Only the script pass invokes the pinned type predicate.
namespace dog_native {
namespace mem=native_join::native;
inline bool Player(const dog::Life& l){
    return mem::Seat(0).slot==l.handle||mem::Seat(1).slot==l.handle;
}
inline bool Positive(const dog::Life& l,const guest_combat::Actor& a,std::uintptr_t& component){
    float hp{},again{};std::uintptr_t check{};
    return guest_combat::ReadHealth(base,a,l.actor,l.component,component,hp)&&hp>0&&
        guest_combat::ReadHealth(base,a,l.actor,component,check,again)&&again==hp;
}
inline bool Stable(const dog::Life& l){
    const auto a=guest_combat::Identify(l.actor);
    std::uintptr_t table{},type{};std::uint64_t look{};
    return a.id==l.key.id&&a.handle.slot==l.handle&&a.handle.generation==l.generation&&
        mem::Read(l.actor,table)&&table==base+l.table&&mem::Read(l.actor+0x40,type)&&type==l.type&&
        mem::Read(l.actor+0x180,look)&&look==l.look&&!Player(l)&&a.Matches(l.actor);
}
inline bool Live(dog::Token token,std::uintptr_t actor){
    const auto e=dog::Get(token);
    const auto& l=e.life;
    const auto route=channel.Raw();
    nr_enemy::View v{};std::uintptr_t component{};
    return e.token&&actor&&actor==l.actor&&worldActive&&native_join::shared.actorAllowed&&
        route.host==l.host&&route.hostBoot==l.room.hostBoot&&route.joinBoot==l.room.guestBoot&&
        route.run==l.key.run&&route.encounter==l.key.encounter&&route.Fresh(GetTickCount64())&&
        (channel.PeerCapabilities()&nr_enemy::CapAuthority)&&l.scope==scopeVersion.load()&&
        book.TryLocal(l.key.id,v)&&v.slot==token.slot&&l.Matches(v)&&Stable(l)&&
        Positive(l,{{l.handle,l.generation,0},l.key.id},component)&&
        r97_commands::ReceiverSkeleton(actor)==l.visible&&r97_commands::ReceiverRig(actor)==l.rig&&dog::Get(token).token==token;
}
inline void Refresh(nr_enemy::Adapter& native,const nr_enemy::Link& link,std::uint64_t scope,bool active){
    static_assert(encounter_join::MaxEnemies==dog::entries.size());
    std::array<nr_enemy::View,encounter_join::MaxEnemies> roster{};
    if(active)book.VisitAnimationRoster([&](const nr_enemy::View& v,bool gone){
        if(!gone&&dog::Recipe(v.key.spawner))roster[v.slot]=v;
    });
    bool seen=false;
    for(unsigned i=0;i<roster.size();++i){
        const auto& v=roster[i];
        if(!v.key){
            if(dog::entries[i].load().token)dog::entries[i].store({});
            continue;
        }
        seen=true;
        const auto b=native.RootIdentity(v.key.id);
        dog::Probe p{};
        auto& l=p.life;
        l.room={link.hostBoot,link.joinBoot,link.run,link.encounter,v.key.book};
        l.host=link.host;l.scope=scope;l.key=v.key;l.peer=v.peerId;l.look=b.look;l.actor=b.actor;
        const auto a=guest_combat::Identify(b.actor);
        l.handle=a.handle.slot;l.generation=b.generation;
        std::uintptr_t table{};
        if(a.id==v.key.id&&a.handle.generation==b.generation&&l.handle&&a.Matches(l.actor)){
            p.player=Player(l);
            p.known=enemy_animation::ReadFamily(l.actor,p.readable)!=0;
            if(mem::Read(l.actor,table)&&table>base)l.table=table-base;
            l.visible=r97_commands::ReceiverSkeleton(l.actor);l.rig=r97_commands::ReceiverRig(l.actor);
            p.healthy=Positive(l,a,l.component);
            if(dog::pins&&l.Matches(v)&&!p.player&&p.readable&&!p.known&&l.table&&
               mem::Read(l.actor+0x40,l.type)&&l.type&&Stable(l))
                p.typed=enemy_ping_stock::retail::IsDog(base,l.type);
            p.stable=Stable(l);
        }
        dog::Publish(v,p);
    }
    dog::observed=seen;
}
}
