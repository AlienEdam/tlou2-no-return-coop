// Included in guest_combat.hpp after ReplicaMarker and before DispatchClassified.
template<class Next> inline std::uint8_t ObservedThrow(Next next,void* event,void* victim,std::uintptr_t component,bool& credited){
    namespace audio=r15_host_audio;
    audio::Watch watch{};watch.component=component;
    auto* prior=audio::contactWatch.Get();audio::Begin(watch,prior);audio::contactWatch.Set(&watch);
    __try{return effectiveContact.Get()?WithEffective(nullptr,next,event,victim):next(event,victim);}
    __finally{
        const auto saved=GetLastError();
        audio::contactWatch.Set(prior);credited=audio::End(watch);
        SetLastError(saved);
    }
}
template<class Next> inline bool RunThrowDamage(Next next,bool response,void* event,void* victim,bool host,std::uint64_t now,DWORD saved,std::uint8_t& result){
    namespace ti=player_throw_impact;
    if(!event||!victim||(!ti::objects.Recent(now)&&!ti::scriptOrigin)||!enemies::worldActive||!native_join::shared.actorAllowed)return false;
    const auto e=reinterpret_cast<std::uintptr_t>(event),v=reinterpret_cast<std::uintptr_t>(victim);
    std::uintptr_t type{};native::Handle source{};std::uint64_t weapon{};
    if(!native::Read(e,type)||!native::Read(e+8,source))return false;
    const bool amountType=response||(type==native::game+HitEvent||type==native::game+HitEvent2);
    if(amountType||type==native::game+retail::explosionAttackTable)native::Read(e+0x20,weapon);
    if(!ti::TrackedItem(weapon)&&!ti::scriptOrigin&&(!source.slot||!source.generation))return false;
    const auto ctx=player_shots::channel.Current(now);
    if(!ctx.Fresh(now)||ctx.scene!=native_join::Scene::Encounter||ctx.link.host!=host)return false;
    // A known unrelated equipped weapon is the common case while a patch lingers.
    if(weapon&&!ti::TrackedItem(weapon)&&!ti::scriptOrigin&&encounter_join::FindWeaponArt(weapon)){
        const auto pair=player_shots::channel.Bodies(now);
        if(ti::Registry::Matches(pair.local,source)||ti::Registry::Matches(pair.remote,source))return false;
    }
    const auto origin=ti::DamageOrigin(ctx,source,weapon,now);
    if(!origin.number)return false;
    const auto bodies=player_shots::channel.Bodies(now);
    if(!bodies||v==ti::id::Resolve(bodies.local)||v==ti::id::Resolve(bodies.remote))return false;
    const auto target=Identify(v);
    if(!target.id||enemies::applyingHostHealth==target.id)return false;
    const auto version=enemies::scopeVersion.load(std::memory_order_acquire);
    const auto l=enemies::CurrentLink();
    if(!l.Fresh(now)||l.host!=host||l.hostBoot!=ctx.link.hostBoot||l.joinBoot!=ctx.link.joinBoot||l.run!=ctx.place.start||!l.encounter)return false;
    auto key=enemies::SourceKey(host,v,target.id,target.handle.generation,now,false);
    if(!key&&!host){
        const auto scope=ContactScope(e,v,now);
        if(scope)key=copies.Find(scope,target);
    }
    if(!key||key.run!=l.run||key.encounter!=l.encounter)return false;
    const auto row=enemies::book.TrialView(key.spawner,key.occurrence);
    std::uintptr_t component{};
    if(row.key!=key||!row.paired||!row.peerId||row.friendly||!target.Matches(v)||
       !native::Read(v+0x610,component)||!component||component==issuingComponent||
       version!=enemies::scopeVersion.load(std::memory_order_acquire)||!enemies::worldActive)return false;
    SetLastError(saved);
    if(host){
        ++ti::counts.hostBurn;
        // The real host bottle owns every enemy burn debit, including guest throws.
        // Run the stock impact and retain its authored damage and feedback.
        const auto item=origin.item;
        const bool guestOwned=origin.owner==bodies.remote&&!native_join::practiceProfile.load();
        std::uintptr_t checked{};float before{},after{},nominal{};
        if(!amountType||!native::Read(e+0x40,nominal)||!std::isfinite(nominal)||nominal<=0.f||nominal>1000000.f)nominal=0.f;
        const bool shareWound=r97_melee::playerDodges.SupportsLethalContact(version);
        const bool observe=item&&(guestOwned||shareWound)&&
            ReadHealth(native::game,target,v,component,checked,before)&&before>0;
        bool credited{};
        SetLastError(saved);
        if(observe)result=ObservedThrow(next,event,victim,component,credited);
        else result=effectiveContact.Get()?WithEffective(nullptr,next,event,victim):next(event,victim);
        const auto returnedError=GetLastError();
        if(credited&&target.Matches(v)&&version==enemies::scopeVersion.load()&&
           enemies::book.Local(target.id).key==key&&ReadHealth(native::game,target,v,component,checked,after)&&after<before){
            if(guestOwned&&after>0)enemies::book.NoteGuestDamage(row,l.hostBoot,l.joinBoot,row.peerId,target.handle.generation,before,after,now);
            if(after!=0||!shareWound){SetLastError(returnedError);return true;}
            auto blow=CapturedBlow(target.id);
            if(blow.weapon!=item){blow={};blow.weapon=item;blow.detail=hits::BlowDetail::MissingPart;}
            blow.cause=hits::BlowCause::Explosive;
            host_wounds::channel.QueueHostWound(Scope(l),{key.spawner,key.occurrence,row.peerId,target.id},
                hits::Cause::MeasuredExplosive,{before,after},{item,nominal},now,blow);
        }
        SetLastError(returnedError);
    }else{
        ++ti::counts.guestBurn;
        // Present the guest's native reaction with only THIS enemy's health writes
        // held. The existing host health mirror can still update the component.
        ReplicaMarker marker{target,component};result=marker.Run(next,event,victim);
    }
    return true;
}
inline bool PlayerThrowDamage(void* event,void* victim,bool host,std::uint64_t now,DWORD saved,std::uint8_t& result){
    return RunThrowDamage(original,false,event,victim,host,now,saved,result);
}
// The stock script constructs a molotov damage event from (NPC, amount). It
// leaves the attacker handle empty and submits it outside enemyDamageDispatch.
using EventSubmit=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uintptr_t);
inline EventSubmit originalEventSubmit{};
inline std::atomic<std::uint64_t> hostFlameSubmits{},guestFlameHeld{};
inline std::uintptr_t SubmitFlame(EventSubmit next,std::uintptr_t event,std::uintptr_t victim,std::uintptr_t caller){
    const bool fire=caller==retail::flameSubmitReturn||caller==retail::nearFlameSubmitReturn||caller==retail::groundFlameSubmitReturn;
    if(!fire||!victim||!event)return next(event,victim);
    const auto saved=GetLastError();
    const auto now=GetTickCount64();
    const auto link=enemies::CurrentLink();
    if(link.Fresh(now)&&enemies::worldActive&&native_join::shared.actorAllowed&&!native_join::practiceProfile&&
       (link.host?activeHost.load():activeGuest.load())&&victim!=native::Player(0)&&victim!=native::Player(1)){
        const auto target=Identify(victim);
        std::uintptr_t table{};std::uint32_t kind{};std::uint64_t tag{};float amount{};
        bool amountKnown{};
        if(target.id&&target.Matches(victim)&&enemies::applyingHostHealth!=target.id&&
           native::Read(event,table)&&table==native::game+coop_revive_health::FireAttackTable&&native::Read(event+0x18,kind)&&kind==4&&
           native::Read(event+0x20,tag)&&tag==player_shots::MolotovItem&&(amountKnown=native::Read(event+0x40,amount))&&std::isfinite(amount)&&amount>0){
            const auto key=enemies::SourceKey(link.host,victim,target.id,target.handle.generation,now,false);
            const auto row=enemies::book.Local(target.id);
            if(key&&key.run==link.run&&key.encounter==link.encounter&&row.key==key&&row.paired&&row.peerId&&row.alive&&!row.friendly){
                if(link.host)++hostFlameSubmits;
                else if(row.peerAlive&&target.Matches(victim)){
                    ++guestFlameHeld;
                    continuous_fire::Watch(now);
                    continuous_fire::damage.Add(now,"held","caller hostBoot guestBoot run encounter host actor generation tag amountBits spawner occurrence peer",
                        caller,link.hostBoot,link.joinBoot,link.run,link.encounter,link.host,target.id,target.handle.generation,
                        tag,std::bit_cast<unsigned>(amount),key.spawner,key.occurrence,row.peerId);
                    SetLastError(saved);return 0;
                }
            }
        }
        // This site also handles ground fire. Preserve the existing tag and
        // amount short-circuit. A skipped amount read remains unknown.
        if(kind==4&&table==native::game+coop_revive_health::FireAttackTable){
            continuous_fire::Watch(now);
            continuous_fire::damage.Add(now,"forwarded","caller hostBoot guestBoot run encounter host actor generation tag amountBits amountKnown",
                caller,link.hostBoot,link.joinBoot,link.run,link.encounter,link.host,target.id,target.handle.generation,tag,
                std::bit_cast<unsigned>(amount),amountKnown);
        }
    }
    SetLastError(saved);return next(event,victim);
}
inline std::uintptr_t __fastcall FlameSubmitHook(std::uintptr_t event,std::uintptr_t victim){
    return SubmitFlame(originalEventSubmit,event,victim,reinterpret_cast<std::uintptr_t>(_ReturnAddress())-native::game);
}
