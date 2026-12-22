// A zero-damage projectile has no health receipt. Bind its numbered contact to the
// same living NPC before allowing the owner's separately signed wound evaluation.
struct ThrownContact {
    thrown_impact_trace::Event evidence{};
    thrown_impact_trace::HandContact hand{};
    nr_enemy::Link link{};
    nr_enemy::Key key{};
    Actor owner{},victim{};
    std::uint64_t peer{};
    clicker_reaction::Sample sample{};
    hits::ProjectileContact projectile{};
};

inline bool LivingImpactPair(const nr_enemy::View& row,const nr_enemy::Link& link,
                             std::uint64_t local,std::uint64_t peer){
    return row.key&&row.key.run==link.run&&row.key.encounter==link.encounter&&
        row.key.id==local&&peer&&row.peerId==peer&&row.paired&&row.alive&&row.peerAlive&&
        !row.friendly&&!row.killed&&!row.peerKilled;
}

inline ThrownContact ObserveThrownContact(std::uintptr_t event,std::uintptr_t body){
    ThrownContact contact{};
    auto& row=contact.evidence;
    if(!event)return {};
    native::Handle source{};
    const bool named=native::Read(event+0x20,row.item)&&ImpactItem(row.item);
    const auto now=GetTickCount64();
    if(!named&&now>thrown_impact_trace::releaseUntil.load(std::memory_order_relaxed))return {};
    native::Read(event+8,source);
    if(!named&&!thrown_impact_trace::MatchRelease(source,now,row))return {};
    native::Read(event+0x18,row.attackType);
    native::Read(event+0x40,row.amountBits);
    row.outcome="different impact schema";
    const auto link=enemies::CurrentLink();
    row.scope=Scope(link);row.host=link.host;
    if(source.slot){
        row.slot=source.slot;row.generation=source.generation;
        const auto projectile=native::Resolve(source);
        if(projectile)native::Read(projectile+0xc0,row.projectile);
    }
    if(body)native::Read(body+0xc0,row.victim);
    if(!body||issuingComponent)return contact;
    if(!native_join::shared.actorAllowed||!enemies::worldActive||!link.Fresh(now)||
       !r97_melee::victimRoots.SupportsThrownStun(enemies::scopeVersion.load())||
       body==native::Player(0)||body==native::Player(1)||practice::ActiveRoom()){
        row.outcome="outside paired thrown route";return contact;
    }
    contact.sample.body=body;
    contact.sample.fiber=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());
    contact.sample.diagnosticOnly=true;
    if(!HarmlessImpact(native::game,event))return contact;
    const auto owner=Identify(native::Player(0)),victim=Identify(body);
    if(owner.id&&source==owner.handle&&owner.Matches(native::Player(0)))
        contact.hand=thrown_impact_trace::HandFor(Scope(link),source,owner.id,row.item,now);
    if(!owner.id||!victim.Matches(body)||(!contact.hand.tick&&!copies.OwnsProjectile(Scope(link),owner,source,now,row.item))){
        row.outcome="unverified thrower or victim";return contact;
    }
    row.owner=owner.id;row.physical=true;
    const auto target=enemies::FindActor(victim);
    if(!LivingImpactPair(target,link,victim.id,target.peerId)){
        row.outcome="no living paired target";return contact;
    }
    contact.sample.diagnosticOnly=false;
    contact.link=link;contact.key=target.key;contact.owner=owner;contact.victim=victim;contact.peer=target.peerId;
    if((link.host?captureHostThrow:captureStockProjectile).load(std::memory_order_relaxed)){
        contact.projectile=ReadProjectileContact(event,row.item);
        // A proven harmless stock contact can lack a single reportable part.
        // Its signed item still supplies the class of the zero-damage response.
        if(!contact.projectile.item)contact.projectile.item=row.item;
        contact.projectile.pointDamage=0.f;
    }
    row.outcome="owned contact";
    return contact;
}

inline void FinishThrownContact(const ThrownContact& contact){
    if(!contact.evidence.outcome)return;
    auto evidence=contact.evidence;
    const auto& sample=contact.sample;
    evidence.selector=sample.onset!=0;evidence.candidates=sample.candidates;evidence.index=sample.index;
    evidence.clip=sample.symbol;evidence.committed=sample.committed;evidence.suppressed=sample.suppressed;
    if(!contact.key){thrown_impact_trace::Note(evidence);return;}
    if(!sample.committed||!sample.symbol||!sample.descriptor||sample.index>=sample.candidates){
        evidence.outcome="owned contact without committed wound";thrown_impact_trace::Note(evidence);return;
    }
    const auto now=GetTickCount64();
    const auto link=enemies::CurrentLink();
    const auto row=enemies::book.TrialView(contact.key.spawner,contact.key.occurrence);
    std::uintptr_t component{};float hp{};
    if(!link.Fresh(now)||!link.Same(contact.link)||link.host!=contact.link.host||!native_join::shared.actorAllowed||
       !enemies::worldActive||!contact.owner.Matches(native::Player(0))||row.key!=contact.key||
       !LivingImpactPair(row,link,contact.victim.id,contact.peer)||
       !row.AdmitsBody(contact.victim.id,contact.victim.handle.slot,contact.victim.handle.generation)||
       !ReadHealth(native::game,contact.victim,sample.body,0,component,hp)||hp<=0){
        evidence.outcome="post-impact life or scope changed";thrown_impact_trace::Note(evidence);return;
    }
    const auto scope=Scope(link);
    const hits::Target target{row.key.spawner,row.key.occurrence,link.host?contact.peer:contact.victim.id,
                              link.host?contact.victim.id:contact.peer};
    auto& stream=link.host?host_wounds::channel:channel;
    const auto handle=contact.victim.handle;
    if(contact.hand.tick&&!thrown_impact_trace::ConsumeHand(contact.hand,now)){
        evidence.outcome="hand release already consumed or replaced";thrown_impact_trace::Note(evidence);return;
    }
    const auto serial=stream.QueueThrownImpact(scope,target,handle.generation,now,contact.projectile);
    evidence.serial=serial;evidence.outcome=serial?"impact queued":"impact queue refused";
    thrown_impact_trace::Note(evidence);
    if(serial)clicker_reaction::ledger.Wound({scope,target,serial,link.host},link.host,handle.slot,
        handle.generation,sample.body,sample,UINT32_MAX,now,false,false,true,wd::Projectile(contact.projectile));
}
