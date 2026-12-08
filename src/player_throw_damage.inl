// Included in guest_combat.hpp after ReplicaMarker and before DispatchClassified.
inline std::uint8_t ObservedThrow(Dispatch next,void* event,void* victim,std::uintptr_t component,bool& credited){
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
inline bool PlayerThrowDamage(void* event,void* victim,bool host,std::uint64_t now,DWORD saved,std::uint8_t& result){
    namespace ti=player_throw_impact;
    if(!event||!victim||(!ti::objects.Recent(now)&&!ti::scriptOrigin)||!enemies::worldActive||!native_join::shared.actorAllowed)return false;
    const auto e=reinterpret_cast<std::uintptr_t>(event),v=reinterpret_cast<std::uintptr_t>(victim);
    std::uintptr_t type{};native::Handle source{};std::uint64_t weapon{};
    if(!native::Read(e,type)||!native::Read(e+8,source))return false;
    const bool amountType=(type==native::game+HitEvent||type==native::game+HitEvent2);
    if(amountType)native::Read(e+0x20,weapon);
    if(!ti::TrackedItem(weapon)&&!ti::scriptOrigin&&(!source.slot||!source.generation))return false;
    const auto ctx=player_shots::channel.Current(now);
    if(!ctx.Fresh(now)||ctx.scene!=native_join::Scene::Encounter||ctx.link.host!=host)return false;
    // A known unrelated equipped weapon is the common case while a patch lingers.
    if(weapon&&!ti::TrackedItem(weapon)&&!ti::scriptOrigin&&encounter_join::FindWeaponArt(weapon)){
        const auto pair=player_shots::channel.Bodies(now);
        if(ti::Registry::Matches(pair.local,source)||ti::Registry::Matches(pair.remote,source))return false;
    }
    if(!ti::Attributed(ctx,source,weapon,now))return false;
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
        const auto item=ti::TrackedItem(weapon)?weapon:ti::scriptOrigin?ti::scriptOrigin->item:0;
        std::uintptr_t checked{};float before{},after{},nominal{};
        if(!amountType||!native::Read(e+0x40,nominal)||!std::isfinite(nominal)||nominal<=0.f||nominal>1000000.f)nominal=0.f;
        const bool observe=item&&r97_melee::playerDodges.SupportsLethalContact(version)&&
            ReadHealth(native::game,target,v,component,checked,before)&&before>0;
        bool credited{};
        SetLastError(saved);
        if(observe)result=ObservedThrow(original,event,victim,component,credited);
        else result=effectiveContact.Get()?WithEffective(nullptr,original,event,victim):original(event,victim);
        const auto returnedError=GetLastError();
        if(credited&&target.Matches(v)&&version==enemies::scopeVersion.load()&&
           enemies::book.Local(target.id).key==key&&ReadHealth(native::game,target,v,component,checked,after)&&after==0){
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
        ReplicaMarker marker{target,component};result=marker.Run(original,event,victim);
    }
    return true;
}
