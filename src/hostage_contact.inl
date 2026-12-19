// Inside guest_combat. Only the physical attacker filters melee.
namespace captive {
using U=std::uint64_t;
inline hostage::Life Key(const nr_enemy::View& v,bool host){
    return {v.key.spawner,v.key.occurrence,host?v.key.id:v.peerId,host?v.peerId:v.key.id};
}
inline bool Block(U body,U expected=0){
    const auto now=GetTickCount64();
    if(!body||body!=hostage::channel.Target(now)||native_join::practiceProfile||!enemies::worldActive||
       !native_join::shared.actorAllowed||issuingComponent||enemies::applyingHostHealth)return false;
    const auto actor=Identify(body);
    if(!actor.id||(expected&&expected!=actor.id))return false;
    const auto version=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();
    const auto v=enemies::book.SelectionView(actor.id);
    return link.Fresh(now)&&v.paired&&v.alive&&!v.peerKilled&&!v.friendly&&v.key.run==link.run&&v.key.encounter==link.encounter&&
        hostage::channel.Held(version,body,Key(v,link.host),actor.handle.generation,v.key.book,now)&&
        actor.Matches(body)&&version==enemies::scopeVersion.load();
}
inline bool Protected(const Copy& c){
    const auto body=hostage::channel.Target();
    return body&&native::Resolve(c.actor.handle)==body&&Block(body,c.actor.id);
}
inline bool Source(U body,native::Handle source){
    source.reserved=0;
    return body&&body==hostage::channel.Target()&&source.slot&&source==native::Seat(0)&&
        native::Resolve(source)&&Block(body);
}
inline bool Event(U event,U body,bool response){
    if(!body||body!=hostage::channel.Target())return false;
    melee_trace::ErrorState restore;native::Handle source{};U weapon{};
    if(const auto* hit=physicalBlow.Get();hit&&hit->queuedComponent&&hit->incomingTarget==body&&hit->incomingEvent==event)return false;
    return NativeCause(native::game,event,response)==hits::Cause::MeasuredMelee&&
        native::Read(event+0x20,weapon)&&paired_hit::Weapon(weapon)&&native::Read(event+8,source)&&Source(body,source);
}
inline bool Debit(U component){
    if(!hostage::channel.Target())return false;
    melee_trace::ErrorState restore;
    if(const auto* hit=physicalBlow.Get();hit&&hit->queuedComponent==component)return false;
    const auto write=paired_hit::Contact(component,"hostage");
    return write.body&&(write.cause==paired_hit::Owner::Host)==activeHost.load()&&Block(write.body);
}
}
