// Public player-shot entry points share the stock audio hooks in r15_audio.cpp.
void PlayerMuzzle(const shot::Context& ctx,Ptr localActor,const gun::Point& point,Id now){
    if(!ctx.Fresh(now)||!wire::Bounded(point))return;
    const auto bodies=shot::channel.Bodies(now);
    if(!localActor||Resolve(bodies.local)!=localActor)return;
    std::lock_guard lock(gunsMutex);
    muzzlePoints[nextMuzzle++%muzzlePoints.size()]={ctx,bodies.local,point,now};
}
// This is the Fire side of the existing one-for-one Sound credit. Whichever
// arrives second consumes the first process, including a still loading one.
void PresentFireSound(const player_fire_twelve_weeks::Scope& s){
    const auto& g=s.holder;
    const auto cue=s.deferredCue,now=GetTickCount64();
    SoundToken token{};Id submittedCue{};
    auto state=MatchShot(g.context,g.who,cue,now,true,token,submittedCue,FireId(s));
    if(state==SoundState::Failed){
        if(!attached||!wire::Bounded(s.event.start)||Resolve(g.who)!=g.actor)return;
        nr_enemy::pose::NativePose frame{};
        frame.position={s.event.start[0],s.event.start[1],s.event.start[2],1.f};
        const auto previous=replaying;replaying=true;
        state=InvokeCue(cue,nullptr,0,0,&frame,reinterpret_cast<void*>(g.actor),false,token,true);
        replaying=previous;
        NoteShot(g.context,g.who,cue,now,false,token,state,cue,FireId(s));
        ga::journal.Note({g.weapon,cue,cue,ga::Route::RelayWorld},ProbeResult(state));
    }else ga::journal.Note({g.weapon,cue,submittedCue,ga::Route::StockCredit},ProbeResult(state));
    if(state==SoundState::Ready){++s.sound;++player_fire_twelve_weeks::actualSound;}
    if(state==SoundState::Pending){s.pendingSound=token.entry;s.pendingGeneration=token.generation;}
}
void PumpPlayerShotSources(Id now){
    player_shot_visual::Flush(now);
    if(!queuedGuns.load(std::memory_order_acquire))return;
    const auto ctx=shot::channel.Current(now);
    if(!ctx.Fresh(now))return;
    const auto bodies=shot::channel.Bodies(now);
    std::array<GunCapture,64> due{};unsigned count{};
    {
        std::lock_guard lock(gunsMutex);
        bool waiting=false;
        for(auto& sample:gunQueue){
            if(!sample.at)continue;
            if(gun::SourceExpired(sample.at,now)||!sample.context.Same(ctx)||sample.context.binding!=ctx.binding||
               sample.shooter!=bodies.local){sample={};++gunLost;continue;}
            if(LocalObservationAge(now,sample.at)<gun::MuzzleMs){waiting=true;continue;}
            gun::MatchMuzzle(sample,muzzlePoints);
            due[count++]=sample;sample={};
        }
        queuedGuns.store(waiting,std::memory_order_release);
    }
    for(unsigned i=0;i<count;++i){
        const auto& s=due[i];
        if(Resolve(s.shooter)&&shot::channel.Publish(s.context,s.event,now)){
            ++gunPublished;if(s.event.origin==2)++gunMuzzle;
        }else{++gunLost;}
    }
}

shot::Presentation PresentPlayerShot(const shot::Event& event,Ptr peer,shot::SoundAttempt& attempt){
    using Result=shot::Presentation;
    if(event.kind!=shot::Kind::Sound||!event.cue||(!event.nativeDischarge&&!gun::Named(event.cue)))return Result::Dropped;
    if(!peer||!attached)return Result::Pending;
    const auto now=GetTickCount64();
    const auto ctx=shot::channel.Current(now);const auto bodies=shot::channel.Bodies(now);
    if(!ctx.Fresh(now)||Resolve(bodies.remote)!=peer||!Resolve(bodies.local)||bodies.local==bodies.remote)return Result::Pending;
    if(!attempt.weaponSampled){
        attempt.observedWeapon=ObservedWeapon(bodies.remote,peer);
        attempt.weaponSampled=true;
    }
    auto record=[&](ga::Route route,SoundState state,float distance=-1.f){
        ga::journal.Note({attempt.observedWeapon,event.cue,attempt.issuedCue,route},ProbeResult(state),distance);
    };
    ShotId id{event.objectId};
    if(!id.discharge&&!attempt.entry){
        id.fireSerial=shot::channel.PreviousDischarge(ctx,attempt.serial);
        id.published=now>=attempt.ageMs?now-attempt.ageMs:0;
    }
    if(!attempt.entry){
        SoundToken stock;
        const auto matchedSound=MatchShot(ctx,bodies.remote,event.cue,now,false,stock,attempt.issuedCue,id);
        if(matchedSound!=SoundState::Failed){attempt.stockCredit=true;record(ga::Route::StockCredit,matchedSound);}
        if(matchedSound==SoundState::Ready)return Result::Played;
        if(matchedSound==SoundState::Pending){if(!stock.entry)return Result::Dropped;attempt.entry=stock.entry;attempt.generation=stock.generation;return Result::Pending;}
    }
    auto point=event.start;
    const bool world=event.origin?wire::Bounded(point):GunPoint(peer,point);
    nr_enemy::pose::NativePose frame{};
    frame.position={point[0],point[1],point[2],1.f};
    const auto saved=GetLastError();const auto previous=replaying;replaying=true;
    const auto banks=gun::For(event.cue);
    const bool ready=gun::Advance(banks,attempt,
        [&](Ptr entry,unsigned generation){
            const auto state=r20_melee_audio::Readiness(SoundToken{entry,generation}.State(),true);
            if(state!=SoundState::Pending)record(attempt.stockCredit?ga::Route::StockCredit:
                attempt.actorEmitter?ga::Route::RelayActor:ga::Route::RelayWorld,state);
            return state;
        },
        [&](Id cue,bool onActor,Ptr& entry,unsigned& generation){
            attempt.issuedCue=cue;attempt.actorEmitter=onActor;attempt.stockCredit=false;
            const auto route=onActor?ga::Route::RelayActor:ga::Route::RelayWorld;
            if((!onActor&&!world)||Resolve(bodies.remote)!=peer){record(route,SoundState::Failed);return SoundState::Failed;}
            auto* actor=reinterpret_cast<void*>(peer);SoundToken token;
            const auto state=InvokeCue(cue,onActor?actor:nullptr,0,onActor?2u:0u,onActor?nullptr:&frame,actor,false,token,true);
            gun::Point listener{},emitter=point;float distance=-1.f;
            if((!onActor||GunPoint(peer,emitter))&&GunPoint(Resolve(bodies.local),listener)){
                for(size_t i=0;i<3;++i)emitter[i]-=listener[i];
                distance=std::sqrt(shot::Squared(emitter));
            }
            record(route,state,distance);
            entry=token.entry;generation=token.generation;
            if(state!=SoundState::Failed){
                NoteShot(ctx,bodies.remote,event.cue,now,true,token,state,cue,id);
                if(state==SoundState::Pending)++gunPending;
            }
            return state;
        });
    replaying=previous;SetLastError(saved);
    if(ready){++gunReady;if(banks.UsedFallback(attempt.bank))++gunFallback;return Result::Played;}
    return attempt.entry||attempt.bank<banks.Size()?Result::Pending:Result::Dropped;
}
shot::Presentation PresentPlayerVisual(const shot::Event& event,Ptr remoteActor){
    using Result=shot::Presentation;
    if(event.kind!=shot::Kind::Trail&&event.kind!=shot::Kind::Muzzle)return Result::Dropped;
    if(!remoteActor||!spawn)return Result::Pending;
    const auto now=GetTickCount64();const auto ctx=shot::channel.Current(now);const auto bodies=shot::channel.Bodies(now);
    const auto local=Resolve(bodies.local);
    if(!ctx.Fresh(now)||!local||local==remoteActor||Resolve(bodies.remote)!=remoteActor)return Result::Pending;
    const auto saved=GetLastError();const auto previous=replaying;replaying=true;
    const auto result=event.kind==shot::Kind::Muzzle?player_shot_muzzle::Present(event,bodies,now):
        (player_shot_visual::Draw(event,base,local,remoteActor,spawn)?Result::Played:Result::Dropped);
    replaying=previous;SetLastError(saved);return result;
}
