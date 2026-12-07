// Included inside victim_roots after the guarded stock phase and idle-start adapters.
inline ContactQueue contactQueue;
inline std::array<ContactPlayback,Slots> contactPlayback;
// The damage callback can run on another thread. Publish only specifically copied actions.
inline std::array<CopiedContact,Slots> copiedContacts;
// Both branches of a completed, victim-signed contact, including branches that played naturally.
inline std::array<CopiedContact,Slots> confirmedContactBranches;
inline bool DuplicateContact(unsigned slot,Id version,const Pair& pair,const Action& strike,Id name){
    std::lock_guard guard(contactLock);
    const auto& copy=copiedContacts[slot];
    return version&&copy.scope==version&&copy.pair==pair&&copy.parent==strike&&
           ((copy.reaction.instance&&copy.reaction.name==name)||(copy.follow.instance&&copy.follow.name==name));
}
inline bool CopiedContactDamage(const nr_enemy::View& view,std::uintptr_t attacker,std::uintptr_t victim,Id now,bool stockMelee){
    if(view.slot>=Slots||!attacker||!victim||victim!=mem::Player(1)||victim==mem::Player(0))return false;
    const auto scope=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
    if(!link.host||!melee::SameRoute(link,scope,now))return false;
    const auto bound=[&](const Pair& p){
        return view.key==p.enemy&&view.peerId==p.peer&&p.attackerBody==attacker&&p.defenderBody==victim&&Bound(p,1,link,scope,now);
    };
    const auto* active=expected.Any()?expected.Current():nullptr;
    if(active&&active->entered&&active->scope==scope&&ConfirmedContactReplay(*active)&&bound(active->pair))return true;
    if(!stockMelee)return false;
    CopiedContact copy;
    {std::lock_guard guard(contactLock);copy=copiedContacts[view.slot];}
    if(copy.scope!=scope||!bound(copy.pair))return false;
    Action npc{},partner{};
    if(!ReadCurrent(copy.pair,npc)||!ReadCurrent(copy.pair.defender,victim,partner))return false;
    return copy.OwnsDamage(scope,copy.pair,npc,partner);
}

inline ContactStart StartContactBranch(void* context,const nr_enemy::Link& link,Id scope,unsigned slot,const Pair& p,
                                      const Move& contact,Id name,const Action& strike,const Action& reaction,bool directStarted){
    const auto now=GetTickCount64();const auto body=mem::Player(0);
    const auto physical=guest_combat::Identify(body);Action npc{},local{},partner{};
    if(!SameContactParent(mirrors[slot],scope,p,contact)||!Bound(p,1,link,scope,now))
        return {{},false,false,"contact pair or accepted strike changed before start"};
    if(!ReadCurrent(p,npc)||!ReadCurrent(physical,body,local)||!ReadCurrent(p.defender,p.defenderBody,partner))
        return {{},false,false,"a contact participant's action was unreadable"};
    if(!SeparatePhysicalAction(local,npc,partner)||!MirrorIsFree(context,p))
        return {{},false,false,"runner is in a local fight or separation could not be verified"};
    if(!CanStartRunnerContact(npc,strike,link.host,directStarted))
        return {{},false,false,"runner is occupied outside the eligible signed strike"};
    // A separate action on the partner (for example a dodge) can finish in its own time.
    if(partner.instance&&partner!=reaction&&!SharesNativeAction(partner,strike))
        return {{},false,false,"partner is still playing a separate action"};
    Replay request{link,scope,contact,p,context};request.move.name=name;request.previous=strike;
    request.contactMessage=&contact;request.contactMirror=&mirrors[slot];request.contactPhysical=physical;
    request.checkedPhysical=&local;request.checkedPartner=&partner;
    const bool idle=!npc.instance;
    if(idle){
        const IdleRunnerSwing empty{physical,local,partner};
        if(!ConfirmIdleRunnerSample(context,link,scope,p,empty))
            return {{},false,false,"runner idle and participant readbacks did not agree"};
        PlayIdleRunner(request,empty);
    }else expected.Within(&request,&ReplayOne,&request);
    if(!Bound(p,1,link,scope,GetTickCount64())||!SameContactParent(mirrors[slot],scope,p,contact))
        return {{},request.entered,idle,"contact pair or accepted strike changed after start"};
    if(request.result.instance){
        {
            std::lock_guard guard(contactLock);
            auto& copy=copiedContacts[slot];
            if(copy.scope!=scope||copy.pair!=p||copy.parent!=strike)copy={scope,p,strike};
            (name==contact.name?copy.follow:copy.reaction)=request.result;
        }
        history.Note(contact,name==contact.name?"runner-follow-started":"victim-flinch-started",link,0,
                     idle?"from idle":"from the strike",request.result.name);
    }
    return {request.result,request.entered,idle,request.refusal};
}
inline Action GuestRunnerOnPartner(void* context,const nr_enemy::Link& link,Id scope,const Pair& pair){
    Action first{},checked{};
    if(link.host||!ReadCurrent(pair,first)||!first.instance)return {};
    const auto body=mem::Player(0);const auto local=guest_combat::Identify(body);
    if(!local.id||!local.Matches(body)||body==pair.defenderBody)return {};
    enemies::Game game{context};
    const auto npc=melee_query::Read(game,pair.attacker.id);
    const auto physical=melee_query::Read(game,local.id);
    if(!npc.valid||npc.move!=first.name||npc.attacker!=pair.attacker.id||npc.defender!=pair.defender.id||
       !MayMirrorAttack(npc,physical,pair.attacker.id,local.id,pair.defender.id)||
       !Bound(pair,1,link,scope,GetTickCount64())||mem::Player(0)!=body||!local.Matches(body)||
       !ReadCurrent(pair,checked)||checked!=first)return {};
    return first;
}
// A contact may arrive after either participant moved in memory. Read the native
// predecessor on the freshly resolved actors before transferring any saved binding.
inline void RefreshContactAtReceive(void* context,const nr_enemy::Link& link,Id scope,unsigned slot,
                                    const Pair& pair,const Move& contact,Id now){
    auto& mirror=mirrors[slot];
    const auto& work=contactPlayback[slot];
    const auto savedPair=mirror.pair;
    const auto parent=mirror.action;
    const auto signedParent=mirror.signedStage;
    std::optional<Action> observed;
    const auto record=[&](const char* result){
        runnerBindings.Note(scope,contact,link.host,now,result,savedPair,pair,parent,observed);
    };
    const auto bound=[&]{
        const auto body=enemies::Resolve(context,pair.enemy);
        return body&&body.id==pair.attacker.id&&body.actor==pair.attackerBody&&
               body.generation==pair.attacker.handle.generation&&mem::Resolve(pair.attacker.handle)==pair.attackerBody&&
               mem::Resolve(pair.defender.handle)==pair.defenderBody&&Bound(pair,1,link,scope,GetTickCount64());
    };
    Action live{};
    if(!bound()||!ReadCurrent(pair,live)){record("relocation-read-unavailable");return;}
    observed=live;
    if(!live.instance||!live.generation){record("relocation-no-live-parent");return;}
    std::optional<Move> strike;
    if(live!=parent){
        if(!link.host){
            std::lock_guard lock(guestChainsLock);
            const auto& chain=guestChains[slot];
            if(SignedContactStrike(chain,scope,pair,contact,now))strike=chain.hostPhase;
        }
        if(!strike||strike->name!=live.name||!NextRunnerStrike(parent,live)){
            record("relocation-native-parent-differs");return;
        }
    }
    // The controller must still name the displayed defender. The physical player's
    // own fight takes precedence even if both stable handles resolve successfully.
    enemies::Game game{context};
    const auto physicalBody=mem::Player(0);
    const auto physical=guest_combat::Identify(physicalBody);
    const auto npc=melee_query::Read(game,pair.attacker.id);
    const auto local=melee_query::Read(game,physical.id);
    if(!melee::Participants(npc,live.name,pair.attacker.id,pair.defender.id)||
       !MayMirrorAttack(npc,local,pair.attacker.id,physical.id,pair.defender.id)){
        record("relocation-performers-unconfirmed");return;
    }
    Action checked{};
    if(!physical.id||!physical.Matches(physicalBody)||mem::Player(0)!=physicalBody||!bound()||
       !ReadCurrent(pair,checked)||checked!=live){
        record("relocation-read-changed");return;
    }
    bool refreshed=false,priorSibling=false;
    {
        std::scoped_lock lock(guestChainsLock,contactLock);
        const auto at=GetTickCount64();
        priorSibling=PriorSwingSibling(scope,pair,live,contacts[1][slot],copiedContacts[slot]);
        if(!priorSibling&&mirror.pair==savedPair&&mirror.signedStage==signedParent&&contactQueue.Current(slot,scope,contact,at))
            refreshed=RefreshSwingContact(mirror,link.host?nullptr:&guestChains[slot],scope,pair,contact,link.host,
                                          work,parent,live,strike?&*strike:nullptr,at);
    }
    record(priorSibling?"relocation-sibling-on-prior-binding":refreshed?"relocation-confirmed":"relocation-stage-changed");
    if(refreshed&&strike)NoteAcceptedStage(*strike,"guest-copy-already-playing",link,pair,1,scope,live,
        "signed strike verified on relocated swing participants",live.name);
}
inline bool ReceiveRunnerContact(void* context,const nr_enemy::Link& link,Id scope,Id now,unsigned slot,const Move& contact,const char*& waiting){
    const auto wait=[&](const char* why){waiting=why;return false;};
    const auto view=enemies::book.TrialView(contact.spawner,contact.ordinal);
    if(view.slot!=slot||!SameEnemy(contact,view,link.host)||!melee::ValidVictimPhase(contact))return true;
    const auto actors=melee::Actors(context,view,1);
    const Pair p{view.key,view.peerId,actors.enemy,actors.player,actors.enemyBody,actors.playerBody};
    if(!Bound(p,1,link,scope,now)){
        const auto& prior=mirrors[slot];
        runnerBindings.Note(scope,contact,link.host,now,"unbound-contact",prior.scope==scope?prior.pair:Pair{},p,prior.scope==scope?prior.action:Action{});
        return wait("contact actors were not bound");
    }
    auto& mirror=mirrors[slot];
    if(RelocatedSwingContact(mirror,scope,p,contact,link.host,contactPlayback[slot])){
        RefreshContactAtReceive(context,link,scope,slot,p,contact,now);
        if(!contactQueue.Current(slot,scope,contact,GetTickCount64()))return wait("relocation outlived signed contact");
    }
    if(!link.host){
        std::lock_guard guard(guestChainsLock);guestChains[slot].UpdateMirror(scope,mirror);
    }
    runnerBindings.Note(scope,contact,link.host,now,"contact-binding",mirror.scope==scope?mirror.pair:Pair{},p,mirror.scope==scope?mirror.action:Action{});
    if(mirror.scope==scope&&(mirror.episode>contact.episode||
       (mirror.episode==contact.episode&&(mirror.closed||mirror.stage>=contact.phase.index))))return true;
    auto& work=contactPlayback[slot];
    const bool directStarted=work.Owns(scope,p,contact)&&(work.reactionAttempted||work.followAttempted);
    if(!link.host&&!directStarted){
        const auto running=GuestRunnerOnPartner(context,link,scope,p);
        if(!Bound(p,1,link,scope,GetTickCount64()))return wait("contact actors changed during guest readback");
        std::lock_guard guard(guestChainsLock);auto& chain=guestChains[slot];
        if(chain.LeaveContactToRunner(scope,p,mirror,contact,running,now)){
            history.Note(contact,"guest-copy-contact-left-to-chain",link,0,"guest runner owns its local contact",running.name);
            chain.Confirm([&](const Move& move,const Action& action){
                history.Note(move,move.runnerReaction?"guest-copy-native-follow-confirmed":"guest-copy-chained",link,0,nullptr,action.name);
            });
            chain.UpdateMirror(scope,mirror);
            return true;
        }
    }
    if(const auto* parentRefusal=ContactParentRefusal(mirror,scope,p,contact)){
        if(link.host)return wait(parentRefusal);
        auto& chain=guestChains[slot];
        {
            std::lock_guard guard(guestChainsLock);
            if(chain.AlreadySkipped(scope,p,contact))return true;
            if(!chain.CanLeaveContact(scope,p,mirror,contact))return wait(parentRefusal);
        }
        const auto live=ReadPartnerAttackOnRunner(context,link,scope,p,contact);
        if(!live.instance)return wait("guest could not prove the partner was already attacking this runner");
        std::lock_guard guard(guestChainsLock);
        if(chain.AlreadySkipped(scope,p,contact))return true;
        if(!chain.LeaveContactToPartner(scope,p,mirror,contact,live,now))return wait("guest chain changed before the partner handoff");
        history.Note(contact,"guest-copy-contact-left-to-partner",link,0,"partner was still attacking this runner",live.name);
        return true;
    }
    RunnerContact observed;
    {std::lock_guard guard(contactLock);observed=contacts[1][slot];}
    if(!work.Step(scope,p,contact,mirror,observed,now,[&](Id name,const Action& strike,const Action& reaction){
        return StartContactBranch(context,link,scope,slot,p,contact,name,strike,reaction,directStarted);
    },&waiting))return false;
    if(!link.host){
        std::lock_guard guard(guestChainsLock);guestChains[slot].ConfirmContact(scope,p,contact,work.follow);
    }
    {std::lock_guard lock(contactLock);confirmedContactBranches[slot]={scope,p,work.strike,work.reaction,work.follow};}
    history.Note(contact,link.host?"host-phase":"guest-copy-phase",link,0,
        work.reactionCopied?(work.followCopied?"copied both runner contact branches":"copied the victim reaction"):
        (work.followCopied?"copied the runner follow-through":"both runner contact branches already played"),work.reaction.name);
    return true;
}
