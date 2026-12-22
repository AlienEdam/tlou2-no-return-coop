#pragma once
// Included in guest_combat. Recheck the original local handle even for a
// target query that supplies only a script ID. A moved body keeps its handle.
inline bool FinishedTarget(std::uint64_t id,const Actor& expected={},nr_enemy::View* view=nullptr){
    const auto scope=enemies::scopeVersion.load();
    encounter_join::MeleeBody dead{};
    const auto row=enemies::book.SelectionView(id,&dead);
    if(view)*view=expected.id&&(!row.AdmitsBody(expected.id,expected.handle.slot,expected.handle.generation)||
        (dead.slot&&(expected.handle.slot!=dead.slot||expected.handle.generation!=dead.generation)))?nr_enemy::View{}:row;
    if(!dead.slot||!scope||!enemies::worldActive||native_join::practiceProfile||activeHost.load()==activeGuest.load())return false;
    const Actor actor{{dead.slot,dead.generation},id};
    return (!expected.id||actor==expected)&&actor.Matches(native::Resolve(actor.handle))&&scope==enemies::scopeVersion.load();
}
// A swing may already be moving when the host accepts the kill. Reject its
// contact only where the existing paired floor already leaves no damage.
inline bool MissedSwing(void* event,void* victim,bool response){
    if(!activeHost||!native_join::shared.actorAllowed||issuingComponent||enemies::applyingHostHealth||!event||!victim)return false;
    melee_trace::ErrorState restore;
    const auto e=reinterpret_cast<std::uintptr_t>(event),body=reinterpret_cast<std::uintptr_t>(victim);
    if(const auto* f=physicalBlow.Get();f&&f->queuedComponent&&f->incomingEvent==e&&f->incomingTarget==body)return false;
    native::Handle source{};std::uintptr_t weapon{},component{};float hp{};
    if(NativeCause(native::game,e,response)!=hits::Cause::MeasuredMelee||
       !native::Read(e+0x20,weapon)||!paired_hit::Weapon(weapon)||!native::Read(e+8,source))return false;
    source.reserved=0;
    if(!source.slot||source!=native::Seat(0)||!native::Resolve(source))return false;
    const auto actor=Identify(body);
    return actor.id&&FinishedTarget(actor.id,actor)&&ReadHealth(native::game,actor,body,0,component,hp)&&
        hp>0&&hp<=1&&paired_hit::PairedFloor(body,paired_hit::Owner::Host).outside&&actor.Matches(body);
}
