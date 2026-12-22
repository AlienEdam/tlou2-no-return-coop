// Included inside guest_combat. Retain only the physical caller's verified attack.
struct PhysicalBlow {
    std::uintptr_t event{},body{};
    Actor victim{},shooter{};
    hits::Blow hit{};
    std::uint64_t trace{},selectedJoint{};
    bool ownerPart{},conflict{};
    PhysicalBlow* parent{};
    lethal_contacts::DispatchEvidence observation{};
    std::uintptr_t incomingEvent{},incomingTarget{},queuedComponent{};
    paired_down::Witness witness{};
};
inline enemy_wound_fiber::Slot<PhysicalBlow> physicalBlow;
inline hits::Blow ReadImpactFields(std::uintptr_t event,unsigned type,hits::Blow hit,bool projectile,std::uint64_t selectedJoint=0){
    using C=hits::BlowCause;using D=hits::BlowDetail;
    std::uint8_t flags{};
    if(projectile&&type==0&&native::Read(event+0x9b4,flags)&&(flags&1))hit.cause=C::Headshot;
    // Retail wound selection iterates the joint names at +0x50 using count +0x48.
    // Multiple registered regions do not identify a unique part for this impact.
    unsigned count{},points{};std::uint64_t joint{};
    if(selectedJoint)joint=selectedJoint;
    else{
        if(!native::Read(event+0x48,count)||!count)return hit;
        if(count!=1){hit.detail=D::AmbiguousPart;return hit;}
        if(!native::Read(event+0x50,joint)||!joint)return hit;
    }
    if(type==0&&(joint==nr_runner::Sid("head")||joint==nr_runner::Sid("Head")))hit.cause=C::Headshot;
    std::array<float,4> point{},ray{};
    if((!selectedJoint&&(!native::Read(event+0x44,points)||!points))||!native::Read(event+0x110,point)||!hits::BulletWorld::ValidPoint(point)){
        hit.detail=D::MissingPoint;return hit;
    }
    auto complete=hit;
    complete.detail=D::Complete;complete.joint=joint;complete.point=point;
    if(!native::Read(event+0x120,ray)){hit.detail=D::MissingDirection;return hit;}
    complete.ray=ray;
    if(complete.Valid())hit=complete;else hit.detail=D::MissingDirection;
    return hit;
}
inline PhysicalBlow ReadBlow(void* packet,void* target){
    PhysicalBlow f;
    if(!captureLethalContacts.load(std::memory_order_relaxed)||issuingComponent||(!activeHost&&!activeGuest)||!packet||!target)return f;
    f.event=reinterpret_cast<std::uintptr_t>(packet);f.body=reinterpret_cast<std::uintptr_t>(target);
    const auto local=native::Seat(0);
    const auto physical=r15_audio::identity::BodyOf(native::Resolve(local));
    std::uintptr_t table{};unsigned type{};
    if(!native::Read(f.event,table)||(table!=native::game+HitEvent&&table!=native::game+HitEvent2)||
       !physical||enemy_wound_actor::ResolveHandle(f.event+8)!=physical||!native::Read(f.event+0x18,type)||type>2||
       !native::Read(f.event+0x20,f.hit.weapon)||!f.hit.weapon)return {};
    f.shooter=Identify(native::Resolve(local));f.victim=Identify(f.body);
    if(!f.victim.id||!f.victim.Matches(f.body)||f.victim.handle==local||f.victim.handle==native::Seat(1))return {};
    using C=hits::BlowCause;using D=hits::BlowDetail;
    f.hit.cause=type==0?C::Gun:type==1?C::Melee:C::Explosive;
    float raw{};
    if(type==1&&native::Read(f.event+0x40,raw)&&
       NativeFinisherMarker(NativeCause(native::game,f.event,true),raw))f.hit.cause=C::Finisher;
    f.hit.detail=D::MissingPart;
    f.hit=ReadImpactFields(f.event,type,f.hit,table==native::game+HitEvent);
    f.ownerPart=f.hit.Complete();
    const auto link=enemies::channel.Raw();
    if(link.Fresh(GetTickCount64())){
        const auto row=enemies::FindLocal(f.victim.id);
        if(row.key.id==f.victim.id&&row.peerId){
            auto& d=f.observation;
            d.key.scope={link.hostBoot,link.joinBoot,link.run,link.encounter};
            d.key.target={row.key.spawner,row.key.occurrence,link.host?row.peerId:f.victim.id,link.host?f.victim.id:row.peerId};
            d.key.victim.generation=f.victim.handle.generation;d.physical=true;d.tick=GetTickCount64();
            std::uintptr_t component{};float hp{};
            if(ReadHealth(native::game,f.victim,f.body,0,component,hp)){d.hpBefore=hp;d.key.victim.component=component;}
        }
    }
    f.trace=gunshot_trace::Token(native::Resolve(local),f.body,f.hit.weapon);
    return f;
}
inline PhysicalBlow* PhysicalAttack(std::uintptr_t event,std::uintptr_t body){
    auto* f=physicalBlow.Get();
    return f&&f->observation.physical&&f->event==event&&f->body==body&&f->victim.Matches(body)?f:nullptr;
}
inline hits::Blow PhysicalFinisher(const EffectiveContact& contact,hits::HealthChange change){
    auto* f=PhysicalAttack(contact.nativeEvent,contact.victim);
    if(!f||!change.Valid()||change.after!=0||contact.childLoss||f->shooter!=contact.local||
       f->victim!=contact.copy.actor||f->hit.cause!=hits::BlowCause::Finisher||f->hit.weapon!=contact.weapon||
       !f->shooter.Matches(native::Player(0))||f->observation.key.scope!=contact.scope||
       f->observation.key.target!=contact.copy.Target()||f->observation.key.victim.component!=contact.component||
       f->observation.hpBefore!=change.before)return {};
    return f->hit;
}
inline void FinishPhysical(PhysicalBlow& f){
    auto& d=f.observation;if(!d.physical)return;
    std::uintptr_t component{};float hp{};
    if(d.key.victim.component&&ReadHealth(native::game,f.victim,f.body,d.key.victim.component,component,hp))d.hpAfter=hp;
    d.zero=d.hpBefore>0&&d.hpAfter==0;d.returned=true;d.blow=f.hit;
    if(d.zero&&d.writerZero&&activeHost){
        const auto& k=d.key;
        scoreboard::ledger.Enemy({k.scope.hostBoot,k.scope.guestBoot,k.scope.run,k.scope.encounter},
            {k.target.spawner,k.target.hostId,k.target.occurrence},scoreboard::Seat::Host,false);
    }
    if(d.zero||f.hit.cause==hits::BlowCause::Melee||f.hit.cause==hits::BlowCause::Finisher)lethal_contacts::Record(d);
    if(continuous_fire::On()&&(f.hit.weapon==player_shots::FlamethrowerItem||f.hit.weapon==player_shots::MolotovItem)){
        const auto& k=d.key;
        continuous_fire::Watch(d.tick);
        continuous_fire::damage.Add(d.tick,"physical contact","hostBoot guestBoot run encounter spawner occurrence hostId guestId generation shooter item beforeBits afterBits",
            k.scope.hostBoot,k.scope.guestBoot,k.scope.run,k.scope.encounter,k.target.spawner,k.target.occurrence,
            k.target.hostId,k.target.guestId,f.victim.handle.generation,f.shooter.id,f.hit.weapon,
            std::bit_cast<unsigned>(d.hpBefore),std::bit_cast<unsigned>(d.hpAfter));
    }
}
// Called only after the owner wound selected a verified asset and changed native
// injury state. A sibling contact on the same actor has no right to that joint.
inline void SelectedLethalJoint(std::uintptr_t event,std::uintptr_t body,std::uintptr_t shooter,
                                std::uint64_t weapon,std::uint64_t joint,std::uint64_t trace){
    std::uintptr_t table{};
    if(!event||!joint||!native::Read(event,table))return;
    for(auto* f=physicalBlow.Get();f;f=f->parent){
        if(f->body!=body||f->hit.weapon!=weapon||!f->victim.Matches(body)||!f->shooter.Matches(shooter)||
           (f->event!=event&&(!trace||f->trace!=trace)))break;
        if(f->ownerPart||f->conflict)continue;
        if(f->selectedJoint&&f->selectedJoint!=joint){
            f->conflict=true;const auto cause=f->hit.cause;
            f->hit={};f->hit.weapon=weapon;f->hit.cause=cause;f->hit.detail=hits::BlowDetail::AmbiguousPart;
            continue;
        }
        f->selectedJoint=joint;
        hits::Blow header;header.weapon=weapon;header.cause=f->hit.cause;header.detail=hits::BlowDetail::MissingPart;
        f->hit=ReadImpactFields(event,0,header,table==native::game+HitEvent,joint);
        if(header.cause==hits::BlowCause::Finisher)f->hit.cause=header.cause;
    }
}
inline hits::Blow CapturedBlow(std::uint64_t id){
    const auto* f=physicalBlow.Get();
    const auto seat=native::Seat(0);
    return f&&f->victim.id==id&&f->victim.Matches(f->body)&&f->shooter.handle==seat&&
        f->shooter.Matches(native::Resolve(seat))?f->hit:hits::Blow{};
}
