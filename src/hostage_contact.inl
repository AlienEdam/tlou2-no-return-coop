// Inside guest_combat. Only the two physical player seats can be outside attackers.
namespace captive {
using U=std::uint64_t;
inline std::atomic<U> localBody{},peerBody{};
inline hostage::Life Key(const nr_enemy::View& v,bool host){
    return {v.key.spawner,v.key.occurrence,host?v.key.id:v.peerId,host?v.peerId:v.key.id};
}
inline bool Block(U body,bool partner,U at=GetTickCount64(),U expected=0){
    if(!body||native_join::practiceProfile||!enemies::worldActive||!native_join::shared.actorAllowed)return false;
    const auto version=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();
    if(!link.Fresh(GetTickCount64()))return false;
    const auto actor=Identify(body);
    if(!actor.id||(expected&&expected!=actor.id))return false;
    const auto v=enemies::book.SelectionView(actor.id);
    return v.paired&&!v.friendly&&v.key.run==link.run&&v.key.encounter==link.encounter&&
        hostage::channel.Held(version,Key(v,link.host),actor.handle.generation,v.key.book,partner,at)&&
        actor.Matches(body)&&version==enemies::scopeVersion.load();
}
inline bool Source(U body,native::Handle source){
    if((!localBody&&!peerBody)||issuingComponent)return false;
    source.reserved=0;
    if(!source.slot||!native::Resolve(source))return false;
    const bool partner=source==native::Seat(1);
    return (partner||source==native::Seat(0))&&Block(body,partner);
}
inline bool Event(U event,U body,bool response){
    if((!localBody&&!peerBody)||issuingComponent||enemies::applyingHostHealth)return false;
    native::Handle source{};U weapon{};
    return NativeCause(native::game,event,response)==hits::Cause::MeasuredMelee&&
        native::Read(event+0x20,weapon)&&paired_hit::Weapon(weapon)&&native::Read(event+8,source)&&Source(body,source);
}
inline bool Debit(U component,bool detached=false){
    if((!localBody&&!peerBody)||issuingComponent||enemies::applyingHostHealth)return false;
    const auto write=paired_hit::Contact(component,"hostage");
    if(write.body)return Block(write.body,(write.cause==paired_hit::Owner::Host)!=activeHost.load());
    const U body=peerBody;U hp{};
    return detached&&!physicalBlow.Get()&&body&&native::Read(body+0x610,hp)&&hp==component&&Block(body,false);
}
}
