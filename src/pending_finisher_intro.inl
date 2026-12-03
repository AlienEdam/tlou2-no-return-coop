template<class Bound>
inline bool CompetingIntroDescriptor(void* args,const Move& stage,const Pair& p,Bound bound){
    const auto at=reinterpret_cast<std::uintptr_t>(args);
    std::uintptr_t definition{};Id candidate{};
    std::array<mem::Handle,4> roles{};
    if(stage.ended||!stage.witnessedPair||!SignedFinisher(stage.name)||PresentationFinisher(stage.name)||
       !mem::Read(at,definition)||!mem::Read(definition,candidate)||candidate==stage.name||
       ActiveFinisherTracks(definition,candidate)!=FinisherTracks::Player||!mem::Read(at+8,roles)||
       !vr::SameHandle(roles[0],p.attacker.handle)||!vr::NoActor(roles[2])||!vr::NoActor(roles[3]))return false;
    if(!p.attackerBody||p.attackerBody!=mem::Player(1)||p.attackerBody==mem::Player(0)||
       !p.defenderBody||p.defenderBody==mem::Player(0)||!r20_off_guard::Infected(p.defenderBody)||!bound())return false;
    if(vr::NoActor(roles[1])){
        // A single-performer intro may omit its target. Require the preceding live action's retained target.
        const auto prior=StageController(p.attacker,p.attackerBody);
        std::array<mem::Handle,4> live{};
        if(!prior||!prior->instance||!mem::Read(prior->instance+0x1108,live)||!vr::SameHandle(live[0],p.attacker.handle)||
           !vr::SameHandle(live[1],p.defender.handle)||!vr::NoActor(live[2])||!vr::NoActor(live[3])||
           StageController(p.attacker,p.attackerBody)!=prior)return false;
    }else if(!vr::SameHandle(roles[1],p.defender.handle))return false;
    std::array<mem::Handle,4> check{};std::uintptr_t again{};
    return mem::Read(at,again)&&again==definition&&mem::Read(at+8,check)&&check==roles&&bound();
}
inline bool BlockPendingIntro(void* args){
    if(!args)return false;
    const auto at=reinterpret_cast<std::uintptr_t>(args);
    mem::Handle attacker{};std::uintptr_t definition{};Id candidate{};
    if(!mem::Read(at+8,attacker)||!attacker.slot||mem::Resolve(attacker)!=mem::Player(1)||
       !mem::Read(at,definition)||!mem::Read(definition,candidate)||ActiveFinisherTracks(definition,candidate)!=FinisherTracks::Player)return false;
    const auto scope=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
    const auto stage=melee::playerDodges.PendingPlayerStage(scope,GetTickCount64());
    if(!link.host||!stage||!SignedFinisher(stage->name)||stage->name==candidate)return false;
    const auto view=enemies::book.TrialView(stage->spawner,stage->ordinal);
    if(!vr::SameEnemy(*stage,view,link.host)||view.killed||view.peerKilled)return false;
    const auto partner=mem::Player(1);
    auto handle=mem::Handle{};
    if(!mem::Read(at+24,handle))return false;
    if(vr::NoActor(handle)){
        const auto live=StageController(guest_combat::Identify(partner),partner);
        if(!live||!live->instance||!mem::Read(live->instance+0x1118,handle))return false;
    }
    const auto enemy=mem::Resolve(handle);
    const auto target=guest_combat::Identify(enemy);
    const Pair p{view.key,view.peerId,guest_combat::Identify(partner),target,partner,enemy};
    const auto bound=[&]{
        const auto now=GetTickCount64();
        const auto pending=melee::playerDodges.PendingPlayerStage(scope,now);
        const auto current=PlayerIdentityBinding(p,1,link,scope,now);
        return pending&&*pending==*stage&&current.alive&&current.peerAlive&&!current.killed&&!current.peerKilled&&
               vr::SameEnemy(*stage,current,link.host);
    };
    if(!CompetingIntroDescriptor(args,*stage,p,bound))return false;
    HistoryFor(*stage).Note(*stage,"copy-competing-intro-deferred",link,0,"unsigned stock intro selected while the owner's intro was pending",candidate);
    return true;
}
