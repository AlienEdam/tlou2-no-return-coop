// Included by standalone.cpp. The pinned stock caller supplies either its
// held weapon, its attack event, or the source record of an area impact.
namespace scoreboard {
namespace mem=native_join::native;
extern "C" {
    std::uintptr_t ScoreStockFire{},ScoreStockHit{},ScoreStockDeath{},ScoreStockAlternate{};
    void ScoreGunFire(),ScoreFlameFire(),ScoreProjectile(),ScoreContact(),ScoreArea(),ScoreDeath(),ScoreAlternate();
}
inline bool installed{},sectionSupported{},nameTableSupported{},accuracySupported{},percentSupported{};
inline bool Install(std::uintptr_t base){
    namespace pins=standalone::retail::scoreboard;
    for(auto pin:pins::Pins)if(!pin_match::Matches(base,pin))return false;
    ScoreStockFire=base+pins::Fired;ScoreStockHit=base+pins::Impact;
    if(!mem::Match(native_join::native_address::ScreenQuad))return false;
    ScoreStockDeath=base+pins::Targets[5];ScoreStockAlternate=base+pins::Targets[6];
    const std::array adapters{ScoreGunFire,ScoreFlameFire,ScoreProjectile,ScoreContact,ScoreArea,ScoreDeath,ScoreAlternate};
    for(unsigned i=0;i<adapters.size();++i)
        if(MH_CreateCallHook(reinterpret_cast<void*>(base+pins::Calls[i]),
             reinterpret_cast<void*>(base+pins::Targets[i]),reinterpret_cast<void*>(adapters[i]))!=MH_OK)return false;
    nameTableSupported=pin_match::Matches(base,pins::NameLookup);
    // Registering optional reads in the mandatory startup audit would make a
    // missing percent binding refuse the entire plugin. Require exact bytes here.
    const auto verified=[base](const auto& bindings){
        for(const auto& p:bindings)if(!pin_match::Strict(base+p.rva,p.size,p.expected))return false;
        return true;
    };
    accuracySupported=failed_board::returnSupported&&verified(pins::AccuracyPins);
    percentSupported=nameTableSupported&&verified(pins::PercentPins);
    sectionSupported=mem::Match(native_join::native_address::SetAlpha);
    for(const auto& pin:pins::SectionPins)sectionSupported&=pin_match::Matches(base,pin);
    namespace ui=native_join::pin;
    for(const auto& pin:{ui::SpawnWidget,ui::WidgetVisible,ui::RectBegin,ui::RectAnchors,ui::RectOffsets,ui::RectEnd})
        sectionSupported&=mem::Match(pin);
    installed=true;return true;
}
extern "C" void ScoreStat(std::uintptr_t profile,unsigned kind,std::uintptr_t source,std::uintptr_t flags){
    if(!enemies::worldActive.load(std::memory_order_relaxed)||!source||!profile)return;
    const auto saved=GetLastError();
    const auto observe=[&]{
        const auto link=enemies::channel.Raw();
        if(!link.enabled||!link.connected||native_join::practiceProfile)return;
        if(kind>=3){
            encounter_start::Box victim{},killer{};
            if(!link.host||!mem::Read(source,victim)||victim.tag!=7||!victim.payload||
               !flags||!mem::Read(flags,killer)||killer.tag!=7||!killer.payload)return;
            const std::array handles{mem::Seat(0),mem::Seat(1)};
            std::array<Id,2> players{};
            for(unsigned i=0;i<players.size();++i){
                const auto body=mem::Resolve(handles[i]);const auto actor=guest_combat::Identify(body);
                if(body&&actor.handle==handles[i]&&actor.Matches(body))players[i]=actor.id;
            }
            const auto seat=clicker_outcome::KillerSeat(killer.payload,players);
            if(seat&&handles[0]==mem::Seat(0)&&handles[1]==mem::Seat(1))
                ledger.NativeDeath(From(link),victim.payload,static_cast<Seat>(*seat));
            return;
        }
        std::uintptr_t handleAt=source;
        if(kind==0){
            std::uintptr_t inventory{};
            if(!mem::Read(source+0x4b0,inventory)||!inventory)return;
            handleAt=inventory+0x10;
        }else if(kind==1)handleAt=source+8;
        mem::Handle h{};
        if(!mem::Read(handleAt,h)||!h.slot||!h.generation)return;
        const auto local=mem::Seat(0);
        if(!SameShooter(h.slot,h.generation,local.slot,local.generation)||!mem::Resolve(h))return;
        int index=-1,headIndex=-1;
        if(!mem::Read(profile+(kind?0x14360:0x14368),index))return;
        if(kind&&(flags&2)&&!mem::Read(profile+0x14364,headIndex))headIndex=-1;
        const auto shot=StockShot(kind==0,index,static_cast<unsigned>(flags),headIndex);
        if(shot.count)ledger.Shot(From(link),shot.fired,shot.head);
    };
    observe();SetLastError(saved);
}
}
