// A zero-damage projectile has no health receipt. Bind its numbered contact to the
// same living NPC before allowing the owner's separately signed wound evaluation.
struct ThrownContact {
    nr_enemy::Link link{};
    nr_enemy::Key key{};
    Actor owner{},victim{};
    std::uint64_t peer{};
    clicker_reaction::Sample sample{};
};

inline bool LivingImpactPair(const nr_enemy::View& row,const nr_enemy::Link& link,
                             std::uint64_t local,std::uint64_t peer){
    return row.key&&row.key.run==link.run&&row.key.encounter==link.encounter&&
        row.key.id==local&&peer&&row.peerId==peer&&row.paired&&row.alive&&row.peerAlive&&
        !row.friendly&&!row.killed&&!row.peerKilled;
}

inline ThrownContact ObserveThrownContact(std::uintptr_t event,std::uintptr_t body){
    const auto item=HarmlessImpact(native::game,event);
    if(!item||!body||issuingComponent||!native_join::shared.actorAllowed||!enemies::worldActive)return {};
    const auto now=GetTickCount64();
    const auto link=enemies::CurrentLink();
    if(!link.Fresh(now)||!r97_melee::victimRoots.SupportsThrownStun(enemies::scopeVersion.load())||
       body==native::Player(0)||body==native::Player(1)||practice::ActiveRoom())return {};
    const auto owner=Identify(native::Player(0)),victim=Identify(body);
    native::Handle source{};
    if(!owner.id||!victim.Matches(body)||!native::Read(event+8,source)||
       !copies.OwnsProjectile(Scope(link),owner,source,now,item))return {};
    const auto row=enemies::FindLocal(victim.id);
    if(!LivingImpactPair(row,link,victim.id,row.peerId))return {};
    ThrownContact contact{link,row.key,owner,victim,row.peerId};
    contact.sample.body=body;
    contact.sample.fiber=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());
    return contact;
}

inline void FinishThrownContact(const ThrownContact& contact){
    const auto& sample=contact.sample;
    if(!sample.committed||!sample.symbol||!sample.descriptor||sample.index>=sample.candidates)return;
    const auto now=GetTickCount64();
    const auto link=enemies::CurrentLink();
    const auto row=enemies::book.TrialView(contact.key.spawner,contact.key.occurrence);
    std::uintptr_t component{};float hp{};
    if(!link.Fresh(now)||!link.Same(contact.link)||link.host!=contact.link.host||!native_join::shared.actorAllowed||
       !enemies::worldActive||!contact.owner.Matches(native::Player(0))||row.key!=contact.key||
       !LivingImpactPair(row,link,contact.victim.id,contact.peer)||
       !ReadHealth(native::game,contact.victim,sample.body,0,component,hp)||hp<=0)return;
    const auto scope=Scope(link);
    const hits::Target target{row.key.spawner,row.key.occurrence,link.host?contact.peer:contact.victim.id,
                              link.host?contact.victim.id:contact.peer};
    auto& stream=link.host?host_wounds::channel:channel;
    const auto handle=contact.victim.handle;
    const auto serial=stream.QueueThrownImpact(scope,target,handle.generation,now);
    if(serial)clicker_reaction::ledger.Wound({scope,target,serial,link.host},link.host,handle.slot,
        handle.generation,sample.body,sample,UINT32_MAX,now,false,false,true);
}
