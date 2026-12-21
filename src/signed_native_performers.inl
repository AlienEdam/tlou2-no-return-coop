// The game's two controller allocations and authored role rows are the evidence for a signed pair.
using PairHasClip=std::uint8_t(__fastcall*)(void*,Id,const void*,std::uint8_t);
inline PairHasClip pairHasClip{};
inline Pair NativeOrder(Pair pair,bool infectedFirst){
    if(infectedFirst){
        std::swap(pair.attacker,pair.defender);
        std::swap(pair.attackerBody,pair.defenderBody);
    }
    return pair;
}
inline bool InfectedFirst(const melee::Move& m){return m.performers&&m.performers->player.role==1;}
inline bool PairRoles(const Action& a,const Pair& p){
    std::array<mem::Handle,4> slots{};
    return a.instance&&a.generation&&mem::Read(a.instance+0x1108,slots)&&
           vr::SameHandle(slots[0],p.attacker.handle)&&vr::SameHandle(slots[1],p.defender.handle)&&
           vr::NoActor(slots[2])&&vr::NoActor(slots[3]);
}
using vr::RoleClip;
inline bool PerformerClip(const Pair& pair,std::uintptr_t def,unsigned role,Id& clip){
    return enemy_animation::Family(pair.defenderBody)==2?vr::HumanRoleClip(def,role,clip):RoleClip(def,role,clip);
}
inline bool SignedHumanTarget(std::uintptr_t body,Id scope){
    return body&&scope&&enemy_animation::Family(body)==2&&melee::victimRoots.SupportsHumanMelee(scope);
}
inline bool HumanPlayerContact(std::uintptr_t target,Id scope,Id move,bool extendedPair){
    return (melee::PlayerMeleeName(move)||extendedPair)&&SignedHumanTarget(target,scope);
}
inline bool DebitFinisherTarget(std::uintptr_t body,bool host,Id scope){
    return r20_off_guard::Infected(body)||(host&&SignedHumanTarget(body,scope));
}
inline bool SignedPerformerTarget(std::uintptr_t body,Id scope){
    return r20_off_guard::Infected(body)||(scope&&SignedHumanTarget(body,scope)&&melee::victimRoots.SupportsHumanPairs(scope));
}
inline std::optional<melee::NativePair> ObservePerformers(const Pair& p,const Action& player,unsigned seat,const Action* sampledEnemy=nullptr,Id scope=0,bool* sharedAllocation=nullptr){
    if(seat>1||mem::Player(seat)!=p.attackerBody||mem::Player(1-seat)==p.defenderBody||
       !SignedPerformerTarget(p.defenderBody,scope))return {};
    const bool reversed=!PairRoles(player,p);
    // A human attacking the physical player belongs to the victim-root stream.
    if(reversed&&enemy_animation::Family(p.defenderBody)==2)return {};
    const auto ordered=NativeOrder(p,reversed);
    if(!PairRoles(player,ordered))return {};
    const auto infected=sampledEnemy?std::optional<Action>{*sampledEnemy}:StageController(p.defender,p.defenderBody);
    if(!infected||!PairRoles(*infected,ordered)||(player!=*infected&&(!player.lineage.Valid()||player.lineage!=infected->lineage)))return {};
    const auto a=tw_player_dodge_root::CurrentDefinition(player),b=tw_player_dodge_root::CurrentDefinition(*infected);
    melee::NativePair signedPair{{player.name,0,player.generation,static_cast<std::uint8_t>(reversed)},{infected->name,0,infected->generation,static_cast<std::uint8_t>(!reversed)}};
    if(!PerformerClip(p,a,reversed,signedPair.player.clip)||!PerformerClip(p,b,!reversed,signedPair.infected.clip)||
       StageController(p.attacker,p.attackerBody)!=player||StageController(p.defender,p.defenderBody)!=infected||
       !p.attacker.Matches(p.attackerBody)||!p.defender.Matches(p.defenderBody)||!PairRoles(player,ordered)||!PairRoles(*infected,ordered)||
       tw_player_dodge_root::CurrentDefinition(player)!=a||tw_player_dodge_root::CurrentDefinition(*infected)!=b)return {};
    if(melee_trace::memory.load()){
        melee_trace::Track(seat,p.attackerBody,p.attacker.id,p.attacker.handle.generation,player.instance,player.generation);
        melee_trace::Track(2,p.defenderBody,p.defender.id,p.defender.handle.generation,infected->instance,infected->generation);
        const auto* ctx=melee_trace::Context();const auto call=ctx?ctx->call:0;
        melee_trace::Edge(melee_trace::Descriptor,2,call,0,{player.instance,player.generation,player.name,signedPair.player.clip,signedPair.player.role});
        melee_trace::Edge(melee_trace::Descriptor,3,call,0,{infected->instance,infected->generation,infected->name,signedPair.infected.clip,signedPair.infected.role});
    }
    if(sharedAllocation)*sharedAllocation=player==*infected;
    return signedPair;
}
template<class HasClip>
inline const char* CheckPairResources(const melee::NativePair& signedPair,const Pair& p,std::uintptr_t first,std::uintptr_t second,HasClip loaded){
    const std::array defs{first,second};
    const std::array bodies{p.attackerBody,p.defenderBody};
    unsigned i=0;
    for(const auto& role:{signedPair.player,signedPair.infected}){
        Id name{},clip{};
        if(!defs[i]||!mem::Read(defs[i],name)||name!=role.move||!PerformerClip(p,defs[i],role.role,clip)||clip!=role.clip)
            return i?"infected move definition or authored track unavailable":"player move definition or authored track unavailable";
        if(!loaded(bodies[i],clip,defs[i],role.role==0))
            return i?"infected animation clip unavailable":"player animation clip unavailable";
        ++i;
    }
    return nullptr;
}
inline std::array<std::atomic<Id>,2> rawRoleMiss{},stockRoleConfirmed{},stockRoleMissing{};
template<class Observe>
inline const char* FinisherClipRefusal(const Pair& p,const terminal_tracks::Pair& clips,Observe observe){
    if(!terminal_tracks::Matches(clips))return nullptr;
    // Record the actual drawable check. Do not probe a second time or change admission.
    std::array<int,2> lookup{-1,-1};
    for(unsigned slot=0;slot<2;++slot){
        const auto& actor=slot?p.defender:p.attacker;
        const auto body=slot?p.defenderBody:p.attackerBody;
        if(body&&actor.Matches(body))
            lookup[slot]=!r97_players::HasDrawableRole(body,clips[slot])?0:actor.Matches(body)?1:-2;
        if(lookup[slot]!=1)++rawRoleMiss[slot];
    }
    observe(lookup);
    return terminal_tracks::MissingRole(clips,[&](unsigned slot,Id){return lookup[slot]==1;});
}
inline const char* ReadyPerformers(Replay& r,void* args){
    const auto& signedPair=*r.move.performers;
    if(!r.link.host||!args||r.selectedOpening!=args||!Allowed(r)||
       !SignedPerformerTarget(r.pair.defenderBody,r.scope))return "signed native pair or selection changed";
    const auto ordered=NativeOrder(r.pair,InfectedFirst(r.move));
    const auto at=reinterpret_cast<std::uintptr_t>(args);
    std::uintptr_t a{};std::array<mem::Handle,4> roles{};
    if(!mem::Read(at,a)||!mem::Read(at+8,roles)||!vr::SameHandle(roles[0],ordered.attacker.handle)||
       !vr::SameHandle(roles[1],ordered.defender.handle)||!vr::NoActor(roles[2])||!vr::NoActor(roles[3]))
        return "selected native roles differ from the signed pair";
    auto b=a;
    if(signedPair.infected.move!=signedPair.player.move){
        const auto local=StageController(ordered.defender,ordered.defenderBody);
        b=local&&local->name==(InfectedFirst(r.move)?signedPair.player.move:signedPair.infected.move)&&PairRoles(*local,ordered)?tw_player_dodge_root::CurrentDefinition(*local):0;
    }
    if(InfectedFirst(r.move))std::swap(a,b);
    if(!pairHasClip)return "stock animation residency check unavailable";
    return CheckPairResources(signedPair,r.pair,a,b,[&](auto body,Id clip,auto def,bool attacker){
        const bool resident=pairHasClip(reinterpret_cast<void*>(body),clip,reinterpret_cast<const void*>(def),attacker?1:0)!=0;
        if(grab_record::journal.mask.load()&1){
            const auto w=grab_record::journal.Current(false);
            if(w.scope==r.scope&&w.wire==r.move.serial){
                grab_record::Event e{"selected clip",resident?"resident":"not resident"};
                e.role=attacker?0:1;e.clip=resident;e.value=clip;
                grab_record::journal.Note(w,e);
            }
        }
        if(!InfectedFirst(r.move)&&terminal_tracks::Matches({signedPair.player.clip,signedPair.infected.clip})&&
           !r97_players::HasDrawableRole(body,clip)){
            const unsigned role=body==r.pair.attackerBody?0:1;
            ++rawRoleMiss[role];
            if(resident)++stockRoleConfirmed[role];else ++stockRoleMissing[role];
        }
        return resident;
    });
}
inline bool SameLocalPerformers(const melee::NativePair& signedPair,const melee::NativePair& local){
    // Allocation generations are scoped to each process. Verify local allocations independently.
    return melee::ValidPerformers(local,signedPair.player.move)&&signedPair.player.role==local.player.role&&signedPair.player.clip==local.player.clip&&
           signedPair.infected.move==local.infected.move&&signedPair.infected.clip==local.infected.clip;
}
