// The first and last signed player callbacks can precede registration or follow the loss
// of one clip. They still identify the physical attacker and its exact infected occurrence.
inline bool RunnerKnifeStage(const Move& m){
    return infected_archetype::Runner(m.spawner)&&melee::ValidPlayerMelee(m)&&
           !melee::EnemyDirectedDodge(m.name)&&!SignedFinisher(m.name)&&!SignedFinisher(melee::RootName(m))&&
           !melee::StandingGrab(m.name)&&!melee::StandingGrab(melee::RootName(m))&&
           (!m.performers||(m.performers->player.role==0&&m.performers->infected.role==1&&
                            !terminal_tracks::Matches({m.performers->player.clip,m.performers->infected.clip})));
}
inline bool RunnerKnifeEdge(const Move& m){
    return ((!m.phase.index||m.ended)&&RunnerKnifeStage(m))||melee::ContextualRunnerOpening(m);
}
inline void CaptureKnifeEdge(const nr_enemy::Link& link,Id scope,Id now,const Pair& pair,const Action& accepted,Move& m){
    m.knifeEdge.reset();
    if(!RunnerKnifeEdge(m)||!melee::NegotiatedRunnerStage(scope)||!accepted.instance||
       !PlayerBound(pair,0,link,scope,now))return;
    const auto definition=tw_player_dodge_root::CurrentDefinition(accepted);
    Id first{},second{};
    if(FinisherStage(accepted.name,definition)||(RoleClip(definition,0,first)&&RoleClip(definition,1,second)&&
       terminal_tracks::Matches({first,second})))return;
    const bool contextual=melee::ContextualRunnerOpening(m);
    const auto bound=[&]{
        if(!PlayerBound(pair,0,link,scope,GetTickCount64()))return false;
        const auto player=StageController(pair.attacker,pair.attackerBody),enemy=StageController(pair.defender,pair.defenderBody);
        if(!player||!enemy||(player->instance&&*player!=accepted))return false;
        if(contextual){
            if(SelectedDodgeEnemy(accepted,pair.attacker,pair.attackerBody)!=pair.defender)return false;
            return !enemy->instance||PairRoles(*enemy,pair)||PairRoles(*enemy,NativeOrder(pair,true));
        }
        if(!m.ended&&!player->instance&&!CommittedContact(pair,accepted,tw_player_dodge_root::CurrentDefinition(accepted)))return false;
        // A different native participant owns its new root.
        return !enemy->instance||(*enemy==accepted)||(enemy->name==m.name&&PairRoles(*enemy,pair));
    };
    paired_body::Pose world{};
    const auto relative=paired_body::Measure(pair.attackerBody,pair.defenderBody,ReadPlacementBody,bound,&world);
    paired_body::Pose playerWorld{};
    if(!relative||!pair_alignment::Compose(world,*relative,playerWorld))return;
    const std::array<std::uintptr_t,2> bodies{pair.attackerBody,pair.defenderBody};
    unsigned components{};
    for(unsigned i=contextual?1u:0u;i<2;++i){
        tw_movement::Locator rig{};
        if(!animation::TraceSkeleton(bodies[i],rig))continue;
        const paired_body::Pose drawn{{rig.position[0],rig.position[1],rig.position[2],1.f},rig.rotation};
        components|=vr::KnifeComponents(i?world:playerWorld,drawn,i);
    }
    if(components&&bound())m.knifeEdge=melee::KnifeEdge{world,*relative,{pair.attacker.handle.generation,pair.defender.handle.generation},components};
}
struct KnifeEdgeReceipt {
    Id scope{},episode{},wire{};
    Pair pair{};
    std::array<std::uint32_t,2> generations{};
    bool closed{};
    bool Admit(Id room,const Move& m,const Pair& p){
        if(!room||!m.episode||!m.serial||m.episode>m.serial||!m.knifeEdge||!m.knifeEdge->Valid()||!RunnerKnifeEdge(m))return false;
        const bool same=scope==room&&episode==m.episode;
        if(scope==room&&wire>=m.serial)return false;
        if(same){
            if(closed||p.enemy!=pair.enemy||p.peer!=pair.peer||p.attacker!=pair.attacker||p.defender!=pair.defender||
               generations!=m.knifeEdge->generations)return false;
        }else if(m.ended||m.phase.index||m.episode!=m.serial)return false;
        *this={room,m.episode,m.serial,p,m.knifeEdge->generations,m.ended};
        return true;
    }
};
inline std::array<KnifeEdgeReceipt,vr::Slots> knifeEdgeReceipts{};
inline void PresentKnifeEdge(void* context,const nr_enemy::Link& link,Id scope,Id seen,const Move& m){
    const auto view=enemies::book.TrialView(m.spawner,m.ordinal);
    if(view.slot>=knifeEdgeReceipts.size()||!vr::SameEnemy(m,view,link.host))return;
    const auto a=melee::Actors(context,view,1);
    const Pair p{view.key,view.peerId,a.player,a.enemy,a.playerBody,a.enemyBody};
    if(!PlayerBound(p,1,link,scope,GetTickCount64())||!knifeEdgeReceipts[view.slot].Admit(scope,m,p))return;
    const auto allowed=[&]{
        const auto now=GetTickCount64();
        if(now<seen||now-seen>150||!PlayerBound(p,1,link,scope,now,&m,context))return false;
        const auto lease=bystander::drawing.load();
        if(lease&&(lease->copy==p.attackerBody||lease->infected==p.defenderBody)&&
           (lease->scope!=scope||lease->stage.target!=bystander::SignedTarget(m)||(lease->stage.ticket.playerWire!=m.serial&&
            !(m.ended&&lease->stage.move==m.name&&lease->stage.ticket.playerWire>=m.episode&&lease->stage.ticket.playerWire<m.serial))))return false;
        const auto local=mem::Player(0);const auto physical=guest_combat::Identify(local);
        const auto fight=StageController(physical,local),copy=StageController(p.attacker,p.attackerBody),enemy=StageController(p.defender,p.defenderBody);
        if(!fight||!copy||!enemy||!vr::SeparatePhysicalAction(*fight,*enemy,*copy))return false;
        for(const auto* action:{&*copy,&*enemy}){
            if(!action->instance)continue;
            if(NativeStageRoles(*action,p,physical.handle)!=Occupancy::Ready)return false;
            if(action->name!=m.name&&!(action==&*enemy&&melee::ContextualRunnerOpening(m)&&
               (PairRoles(*enemy,p)||PairRoles(*enemy,NativeOrder(p,true)))))return false;
        }
        if(fight->instance){
            std::array<mem::Handle,4> roles{};
            if(!mem::Read(fight->instance+0x1108,roles))return false;
            for(auto h:roles)if(vr::SameHandle(h,p.attacker.handle)||vr::SameHandle(h,p.defender.handle))return false;
        }
        return true;
    };
    if(!allowed())return;
    const auto& edge=*m.knifeEdge;
    std::array<paired_body::Pose,2> targets{},shown{};
    targets[1]=edge.infected;
    if(!pair_alignment::Compose(edge.infected,edge.playerRelative,targets[0]))return;
    const std::array<std::uintptr_t,2> bodies{p.attackerBody,p.defenderBody};
    const std::array<Id,2> ids{p.attacker.id,p.defender.id};
    for(unsigned i=0;i<2;++i){
        paired_body::Pose delta{};
        if(!ReadPlacementBody(bodies[i],shown[i]))return;
        targets[i]=vr::KnifeTarget(targets[i],shown[i],i,edge.components);
        if(!pair_alignment::Relative(shown[i],targets[i],delta)||!pair_alignment::Valid(delta))return;
    }
    const bystander::clips::Script game{mem::game,context};
    for(unsigned i=0;i<2;++i){
        if(!allowed())return;
        if(!pair_alignment::SamePlayerPose(shown[i],targets[i],.0144f,.99862953f)&&!game.Place(ids[i],targets[i]))return;
    }
}
