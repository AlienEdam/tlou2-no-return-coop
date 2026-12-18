// Included in guest_combat. Read the enemy's current registered participants.
// A selected target or an engagement timeout alone is not a confirmed pair.
namespace paired_hit {
using Id=std::uint64_t;
namespace rows=tw_player_paired::detail;
inline rows::Observation Participants(Id body){
    Id table{},method{},agent{},data{},controller{};
    rows::Observation seed{};
    if(!body||!native::Read(body,table)||!native::Read(table+melee_getter::Slot,method)||
       method!=native::game+melee_getter::NpcGetter||!native::Read(body+0x1bc8,agent)||!agent||
       !native::Read(agent+8,data)||!data||!native::Read(data+0x28,controller)||!controller||
       !native::Read(controller,table)||!native::Read(table+0xe8,method)||method!=native::game+melee_getter::NpcControllerAction||
       !rows::Resolve(controller+0x18,seed.action)||!seed.action.live)return {};
    seed.controller=controller;
    return rows::ObserveRows(native::game,body,seed,true);
}
inline bool Weapon(Id weapon){
    return !ImpactItem(weapon)&&!player_shots::IsThrownItem(weapon)&&weapon!=player_shots::TrapMineItem&&
           weapon!=player_shots::ArrowExplosion;
}
inline bool Melee(const hits::Event& e){
    using C=hits::Cause;
    return (hits::IsMelee(e.cause)||e.cause==C::HealthOnly||e.cause==C::MeasuredMelee||e.cause==C::SwitchbladeFinishHealth)&&
           Weapon(e.melee.weapon)&&Weapon(e.hostContact.weapon)&&Weapon(e.blow.weapon);
}
inline bool OtherPlayer(Id body,native::Handle source,const char* path,Id serial=0){
    const bool host=activeHost.load();
    if(host==activeGuest.load()||!enemies::worldActive||native_join::practiceProfile||!source.slot||!source.generation)return false;
    source.reserved=0;
    const auto first=native::Seat(0),second=native::Seat(1);
    if(first==second||(source!=first&&source!=second))return false;
    const auto partner=source==first?second:first;
    const auto attacker=native::Resolve(source),owner=native::Resolve(partner);
    if(!attacker||!owner||attacker==owner||body==attacker||body==owner)return false;
    const auto seen=Participants(body);
    if(seen.state!=tw_player_paired::State::Paired||seen.rows[2].address||seen.rows[3].address)return false;
    const auto enemy=Identify(body);
    const auto matches=[](const rows::Row& row,Id actor,native::Handle h){
        return row.process.live==actor&&row.process.slot==h.slot&&row.process.generation==h.generation;
    };
    const unsigned npc=seen.rows[0].process.live==body?0:1;
    if(!enemy.id||!matches(seen.rows[npc],body,enemy.handle)||!matches(seen.rows[1-npc],owner,partner)||
       seen!=Participants(body)||native::Seat(0)!=first||native::Seat(1)!=second||native::Resolve(source)!=attacker)return false;
    if(engaged::traceGates){
        const bool physical=source==first;
        engaged::gateJournal.Note({enemies::scopeVersion.load(),enemy.id,GetTickCount64(),0,serial,
            path,"confirmed pair",int(host!=physical),int(host==physical),0,1});
    }
    return true;
}
inline float Limit(Id body,Id component,native::Handle source,float amount,const char* path="paired melee clamp"){
    Id pool{};float hp{};
    if(!component||!body||!std::isfinite(amount)||amount<=0||!ReadHealth(native::game,Identify(body),body,component,pool,hp)||
       hp<=0||hp-amount>=1||!OtherPlayer(body,source,path))return amount;
    return (std::max)(0.f,hp-1.f);
}
inline float Local(Id component,float amount,const char* path="paired melee clamp"){
    const auto* f=physicalBlow.Get();
    if(!f||!f->incomingEvent||!f->incomingTarget||issuingComponent||(!activeGuest&&!activeHost))return amount;
    const auto event=f->incomingEvent;
    native::Handle source{};Id weapon{};
    if(NativeCause(native::game,event,true)!=hits::Cause::MeasuredMelee||!native::Read(event+0x20,weapon)||
       !Weapon(weapon)||!native::Read(event+8,source))return amount;
    source.reserved=0;
    if(source!=native::Seat(0))return amount;
    return Limit(f->incomingTarget,component,source,amount,path);
}
}
