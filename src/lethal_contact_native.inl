// Included inside guest_combat. Retain only the physical caller's verified attack.
struct PhysicalBlow {
    std::uintptr_t event{},body{};
    Actor victim{};
    hits::Blow hit{};
};
inline enemy_wound_fiber::Slot<PhysicalBlow> physicalBlow;
inline PhysicalBlow ReadBlow(void* packet,void* target){
    PhysicalBlow f;
    if(issuingComponent||(!activeHost&&!activeGuest)||!packet||!target)return f;
    f.event=reinterpret_cast<std::uintptr_t>(packet);f.body=reinterpret_cast<std::uintptr_t>(target);
    native::Handle source{};std::uintptr_t table{};unsigned type{};
    if(!native::Read(f.event,table)||(table!=native::game+HitEvent&&table!=native::game+HitEvent2)||
       !native::Read(f.event+8,source)||!source.slot||source!=native::Seat(0)||
       !native::Resolve(source)||!native::Read(f.event+0x18,type)||type>2||
       !native::Read(f.event+0x20,f.hit.weapon)||!f.hit.weapon)return {};
    f.victim=Identify(f.body);
    if(!f.victim.id||!f.victim.Matches(f.body)||f.victim.handle==source||f.victim.handle==native::Seat(1))return {};
    using C=hits::BlowCause;using D=hits::BlowDetail;
    f.hit.cause=type==0?C::Gun:type==1?C::Melee:C::Explosive;
    float raw{};
    if(type==1&&native::Read(f.event+0x40,raw)&&
       NativeFinisherMarker(NativeCause(native::game,f.event,true),raw))f.hit.cause=C::Finisher;
    f.hit.detail=D::MissingPart;
    // Retail wound selection iterates the joint names at +0x50 using count +0x48.
    // Multiple registered regions do not identify a unique part for this impact.
    unsigned count{},points{};std::uint64_t joint{};
    if(!native::Read(f.event+0x48,count)||!count)return f;
    if(count!=1){f.hit.detail=D::AmbiguousPart;return f;}
    if(!native::Read(f.event+0x50,joint)||!joint)return f;
    if(type==0&&(joint==nr_runner::Sid("head")||joint==nr_runner::Sid("Head")))f.hit.cause=C::Headshot;
    std::array<float,4> point{},ray{};
    if(!native::Read(f.event+0x44,points)||!points||!native::Read(f.event+0x110,point)||!hits::BulletWorld::ValidPoint(point)){
        f.hit.detail=D::MissingPoint;return f;
    }
    auto complete=f.hit;
    complete.detail=D::Complete;complete.joint=joint;complete.point=point;
    if(!native::Read(f.event+0x120,ray)){f.hit.detail=D::MissingDirection;return f;}
    complete.ray=ray;
    if(complete.Valid())f.hit=complete;else f.hit.detail=D::MissingDirection;
    return f;
}
inline hits::Blow CapturedBlow(std::uint64_t id){
    const auto* f=physicalBlow.Get();
    return f&&f->victim.id==id&&f->victim.Matches(f->body)?f->hit:hits::Blow{};
}
