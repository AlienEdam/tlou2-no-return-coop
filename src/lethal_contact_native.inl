// Included inside guest_combat. Retain only the physical caller's verified attack.
struct PhysicalBlow {
    std::uintptr_t event{},body{};
    Actor victim{},shooter{};
    hits::Blow hit{};
};
inline enemy_wound_fiber::Slot<PhysicalBlow> physicalBlow;
inline hits::Blow ReadImpactFields(std::uintptr_t event,unsigned type,hits::Blow hit){
    using C=hits::BlowCause;using D=hits::BlowDetail;
    // Retail wound selection iterates the joint names at +0x50 using count +0x48.
    // Multiple registered regions do not identify a unique part for this impact.
    unsigned count{},points{};std::uint64_t joint{};
    if(!native::Read(event+0x48,count)||!count)return hit;
    if(count!=1){hit.detail=D::AmbiguousPart;return hit;}
    if(!native::Read(event+0x50,joint)||!joint)return hit;
    if(type==0&&(joint==nr_runner::Sid("head")||joint==nr_runner::Sid("Head")))hit.cause=C::Headshot;
    std::array<float,4> point{},ray{};
    if(!native::Read(event+0x44,points)||!points||!native::Read(event+0x110,point)||!hits::BulletWorld::ValidPoint(point)){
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
    if(issuingComponent||(!activeHost&&!activeGuest)||!packet||!target)return f;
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
    f.hit=ReadImpactFields(f.event,type,f.hit);
    return f;
}
inline hits::Blow CapturedBlow(std::uint64_t id){
    const auto* f=physicalBlow.Get();
    const auto seat=native::Seat(0);
    return f&&f->victim.id==id&&f->victim.Matches(f->body)&&f->shooter.handle==seat&&
        f->shooter.Matches(native::Resolve(seat))?f->hit:hits::Blow{};
}
