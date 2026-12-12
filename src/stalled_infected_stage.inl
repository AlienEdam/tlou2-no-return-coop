// Included in player_dodge after the native action and flinch readers.
inline std::optional<Action> StageController(const guest_combat::Actor& actor,std::uintptr_t body){
    if(body&&enemy_animation::Family(body)==2)return vr::HumanController(actor,body);
    std::uintptr_t instance{};
    Action action{};
    if(!vr::ReadCurrentInstance(actor,body,instance)||!ReadCurrent(actor,body,action)||action.instance!=instance||
       (instance&&(!action.generation||!action.name)))return std::nullopt;
    const int traced=melee_trace::Subject(body);
    if(traced>=0){auto& b=melee_trace::bodies[traced];b.id=actor.id;b.actionGen=action.generation;b.action=instance;}
    return action;
}
inline bool PhysicalOutsideStage(const Pair& pair,const melee_query::FightReadings& readings){
    if(signed_stage::Decide(readings,{true,false,false,true,true}).branch==signed_stage::Branch::Preserve||
       !signed_stage::Complete(readings.local))return false;
    const auto body=mem::Player(0);
    const auto player=guest_combat::Identify(body);
    if(!player.id||player.id!=readings.physical||body==pair.attackerBody||body==pair.defenderBody)return false;
    const auto live=StageController(player,body);
    if(!live||live->name!=readings.local.move)return false;
    if(!live->instance)return true;
    std::array<mem::Handle,2> roles{};
    if(!mem::Read(live->instance+0x1108,roles))return false;
    for(auto h:roles)if(vr::SameHandle(h,pair.attacker.handle)||vr::SameHandle(h,pair.defender.handle))return false;
    return StageController(player,body)==live;
}
inline bool SameEpisodePlayer(const Mirror& play,const Action& partner){
    if(!partner.instance||!partner.generation)return false;
    for(const auto& owned:{play.accepted,play.root,play.endRoot})
        if(owned.instance==partner.instance&&owned.generation!=partner.generation)return false;
    for(const auto& owned:{play.accepted,play.root,play.endRoot}){
        if(!owned.instance||!owned.generation)continue;
        if(partner==owned)return true;
        if(partner.instance==owned.instance)continue;
        if(owned.lineage.Valid()&&partner.lineage.Valid()&&owned.lineage.step<partner.lineage.step&&
           InChain(owned,partner))return true;
    }
    return false;
}
inline bool EpisodePartner(const Mirror& play,const Pair& p,const melee_query::Reading& read,const Action& a){
    return SameEpisodePlayer(play,a)&&read.valid&&read.move==a.name&&read.attacker==p.attacker.id&&
        (!read.defender||read.defender==p.defender.id)&&FlinchRoles(a,p,false);
}
inline bool StageReaction(const Pair& p,const melee_query::Reading& read,const Action& a){
    return a.instance&&read.valid&&read.move==a.name&&read.defender==p.defender.id&&
        (!read.attacker||read.attacker==p.attacker.id)&&FlinchRoles(a,p,true);
}
