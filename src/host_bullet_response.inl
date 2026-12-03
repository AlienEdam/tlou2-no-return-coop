// Included in standalone::guest_combat. The positional-damage wrapper creates a
// fresh bullet event on its own stack. Its attacker and weapon are initially empty.
inline bool KnownBulletWeapon(const Actor& shooter,std::uint64_t weapon){
    if(encounter_join::FindWeaponArt(weapon))return true;
    const auto actor=native::Resolve(shooter.handle);
    std::uintptr_t inventory{};
    if(!actor||!native::Read(actor+0x2f60,inventory)||!inventory)return false;
    equipment::Reader read;
    const auto held=equipment::Observe(read,native::game,shooter.handle,actor,inventory,false);
    return held.valid&&!held.switching&&held.id==weapon;
}
struct HostBulletResponse {
    struct Header {
        native::Handle source{};
        std::uint32_t kind{},reserved{};
        std::uint64_t weapon{};
    };
    static_assert(sizeof(Header)==32&&offsetof(Header,kind)==16&&offsetof(Header,weapon)==24);
    static inline thread_local HostBulletResponse* active{};
    HostBulletResponse* previous{active};
    hits::BulletApplication& result;
    const hits::Event& shot;
    nr_enemy::Key key;
    Actor shooter,target;
    std::uintptr_t body,component;

    HostBulletResponse(hits::BulletApplication& out,const hits::Event& event,const nr_enemy::Key& bound,
                       Actor source,Actor victim,std::uintptr_t address,std::uintptr_t hp):
        result(out),shot(event),key(bound),shooter(source),target(victim),body(address),component(hp){active=this;}
    ~HostBulletResponse(){active=previous;}
    HostBulletResponse(const HostBulletResponse&)=delete;
    HostBulletResponse& operator=(const HostBulletResponse&)=delete;

    bool Current(std::uint64_t now)const{
        const auto link=enemies::CurrentLink();
        const auto source=native::Resolve(shooter.handle);
        if(!enemies::worldActive||!link.host||!link.Fresh(now)||Scope(link)!=shot.scope||
           !source||source==body||!shooter.Matches(source)||!target.Matches(body)||
           target.id!=shot.target.hostId||!animation::OwnedEncounterPartner(shooter.handle,source,shot.scope.run))return false;
        const auto row=enemies::book.TrialView(shot.target.spawner,shot.target.occurrence);
        return row.key==key&&row.key.id==target.id&&row.paired&&row.peerId==shot.target.guestId&&row.alive&&!row.friendly;
    }
    // The engine normalizes (impact - locator). Compare its actual output with
    // this call's geometry before assigning ownership to the event.
    bool SameContact(std::uintptr_t event,nr_impact::Contact& actual)const{
        if(!result.entered||!native::Read(event+0x110,actual.point)||!native::Read(event+0x120,actual.direction)||
           !nr_impact::Unit(actual.direction))return false;
        const float length=std::sqrt(nr_impact::Length2(result.direction));
        if(!std::isfinite(length)||length<.9f||length>1.1f)return false;
        for(unsigned i=0;i<3;++i){
            if(actual.point[i]!=result.point[i]||std::abs(actual.direction[i]-result.direction[i]/length)>.001f)return false;
        }
        return true;
    }
    bool Prepare(std::uintptr_t event,std::uintptr_t victim,std::uintptr_t caller,std::uint64_t now){
        if(result.stockEvent||caller!=retail::positionalHitReturn||victim!=body||!event||issuingComponent!=component)return true;
        Header header{};
        nr_impact::Contact contact{};
        std::uintptr_t type{};std::uint32_t count{};float damage{};
        if(!native::Read(event,type)||type!=native::game+HitEvent||!native::Read(event+8,header)||header.kind||
           header.source.slot||header.source.generation||header.weapon||!native::Read(event+0x44,count)||count!=1||
           !native::Read(event+0x40,damage)||damage!=shot.amount||!SameContact(event,contact))return true;
        result.stockEvent=true;result.anonymousAtEntry=true;result.stockAmount=damage;
        result.stockPoint=contact.point;result.stockDirection=contact.direction;
        std::uintptr_t hp{};
        if(!native::Read(body+0x610,hp)||hp!=component||!Current(now)){result.withheld=true;return false;}
        // Keep padding and the engine's kind exactly as constructed. Rebind the
        // weak handle on this PC. A weapon outside the catalog needs its own
        // matching, stable retail equipment readback from the local partner.
        header.source.slot=shooter.handle.slot;
        header.source.generation=shooter.handle.generation;
        if(KnownBulletWeapon(shooter,shot.bullet.weapon))header.weapon=shot.bullet.weapon;
        Header actual{};
        if(!native::Write(event+8,header)||!native::Read(event+8,actual)||actual.source.slot!=shooter.handle.slot||
           actual.source.generation!=shooter.handle.generation||actual.weapon!=header.weapon||actual.kind){
            result.withheld=true;return false;
        }
        result.stockWeapon=actual.weapon;result.guestSource=true;
        return true;
    }
};
