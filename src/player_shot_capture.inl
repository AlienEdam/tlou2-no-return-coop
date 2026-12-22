// Included in r15_audio.cpp alongside its existing process and sound trampolines.
namespace shot=player_shots;
namespace gun=player_shot_sound;
struct GunCapture {
    shot::Context context{};Body shooter{};shot::Event event{};Id at{};bool pairedSource{};
};
struct MuzzlePoint {shot::Context context{};Body shooter{};gun::Point point{};Id at{};};
struct ShotId {
    Id discharge{},serial{},published{};
    bool MatchesSound(const ShotId& sound)const{
        if(discharge||sound.discharge)return discharge&&discharge==sound.discharge;
        // Compare the two actual packet serials in publication order. A single
        // intervening effect fits. Two slots could hide Sound A and Fire B.
        return serial&&serial<sound.serial&&sound.serial-serial<=2&&
               published&&sound.published&&gun::Gap(published,sound.published)<=160;
    }
};
ShotId FireId(const player_fire_twelve_weeks::Scope& scope){
    return {scope.event.objectId,scope.fireSerial,scope.published};
}
struct HeardGun {
    shot::Context context{};Body shooter{};Id cue{},at{};bool network{};
    SoundToken token{};SoundState state{SoundState::Failed};Id submittedCue{};ShotId shot{};
};
std::mutex gunsMutex;
std::array<GunCapture,64> gunQueue{};
std::array<MuzzlePoint,32> muzzlePoints{};
std::array<HeardGun,128> heardGuns{};
unsigned nextMuzzle{},nextGun{};
std::atomic<Id> gunCaptured{},gunPublished{},gunMuzzle{},gunReady{},gunPending{},gunFallback{},gunCovered{},gunLocalMix{},gunLost{};
std::atomic<bool> queuedGuns{};
using GunDescriptorFn=void*(__fastcall*)(void*,Id,const void*,unsigned,Id,unsigned,const void*,const void*);
GunDescriptorFn stockGunDescriptor{};
struct PreparedGun {void* description{};Id cue{};};
thread_local PreparedGun preparedGun{};
void* __fastcall GunDescriptor(void* description,Id cue,const void* bound,unsigned flags,Id joint,unsigned mode,const void* owner,const void* extra){
    const auto site=reinterpret_cast<Ptr>(_ReturnAddress())-base;
    if(!replaying&&(site==0x1184570||site==0x1184873)){
        if(const auto player=player_fire_twelve_weeks::AtConstructor(site,reinterpret_cast<Ptr>(bound),cue)){
            // The stock player bank includes a listener-centred layer. Bind its authored 3D
            // equivalent to this gun, using the same exact and suppressed mappings as S1.
            cue=*player;
        }
    }
    auto* result=stockGunDescriptor(description,cue,bound,flags,joint,mode,owner,extra);
    const auto error=GetLastError();
    // The constructor and the subsequent stock spawn share a descriptor on this thread.
    if(preparedGun.description==result)preparedGun={};
    if(!replaying&&result&&shot::channel.Enabled()&&gun::KeepConstructor(site,cue))
        preparedGun={result,cue};
    SetLastError(error);return result;
}

Ptr DescriptorObject(Ptr field){
    Ptr entry{},object{},back{};unsigned generation{},actual{};std::uint8_t state{};
    if(!Read(field,entry)||!entry||!Read(field+8,generation)||!generation||!Read(entry+8,object)||!object||
       !Read(object+0x94,actual)||actual!=generation||!Read(object+0x80,back)||back!=entry||
       !Read(object+0xc,state)||(state&1))return 0;
    return object;
}
Ptr GunHolder(Ptr item){
    Ptr inventory{};
    return Read(item+0x4b0,inventory)&&inventory?DescriptorObject(inventory+0x10):0;
}
bool GunPoint(Ptr item,gun::Point& point){
    if(!item)return false;
    using Frame=nr_enemy::pose::NativePose;
    using Locate=Frame*(__fastcall*)(void*,Frame*);
    Frame pose{};
    __try{
        const auto locate=reinterpret_cast<Locate>(base+nr_feedback::pins::LocatorPosition.rva);
        if(locate(reinterpret_cast<void*>(item+0x100),&pose)!=&pose||!nr_enemy::pose::Finite(pose))return false;
        point={pose.position[0],pose.position[1],pose.position[2]};
        return wire::Bounded(point);
    }__except(NR_FREEZE_FILTER(124, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
void QueueGun(const GunCapture& sample){
    std::lock_guard lock(gunsMutex);
    if(gun::MergeSources(gunQueue,sample))return;
    for(auto& pending:gunQueue)if(gun::SourceExpired(pending.at,sample.at)){
        pending=sample;queuedGuns.store(true,std::memory_order_release);++gunCaptured;return;
    }
    ++gunLost;
}
namespace ga=gunfire_audio;
ga::Result ProbeResult(SoundState state){
    if(state==SoundState::Ready)return ga::Result::Ready;
    if(state==SoundState::Pending)return ga::Result::Pending;
    return ga::Result::Failed;
}
Id ObservedWeapon(Body body,Ptr actor,Ptr gun=0){
    const auto selected=equipment::Selected({body.entry,body.generation},actor);
    return selected.valid&&!selected.switching&&(!gun||gun==selected.object)?selected.id:0;
}
void NoteShot(const shot::Context& ctx,Body shooter,Id cue,Id now,bool network,SoundToken token,SoundState state,Id submittedCue,ShotId id){
    if(state==SoundState::Failed||(!id.discharge&&!id.serial))return;
    std::lock_guard lock(gunsMutex);
    heardGuns[nextGun++%heardGuns.size()]={ctx,shooter,cue,now,network,token,state,submittedCue,id};
}
SoundState MatchShot(const shot::Context& ctx,Body shooter,Id cue,Id now,bool wantNetwork,SoundToken& token,Id& submittedCue,ShotId id){
    std::lock_guard lock(gunsMutex);
    HeardGun* oldest{};
    for(auto& matchedSound:heardGuns){
        // Both packets are valid for Life after publication. Sound may wait
        // for a muzzle first. Never transfer a tagged credit to another shot.
        if(!matchedSound.at||matchedSound.network!=wantNetwork)continue;
        const auto& fire=wantNetwork?id:matchedSound.shot;
        const auto& sound=wantNetwork?matchedSound.shot:id;
        if(!fire.MatchesSound(sound)||LocalObservationAge(now,matchedSound.at)>shot::Life+gun::SourceLife||
           matchedSound.shooter!=shooter||
           !matchedSound.context.Same(ctx)||matchedSound.context.binding!=ctx.binding||!gun::SameCue(matchedSound.cue,cue))continue;
        // A process that has since finished or lost its handle was still issued.
        // Its disappearance is not evidence that stock rejected the request.
        if(matchedSound.state==SoundState::Pending&&matchedSound.token.State()==99)matchedSound.state=SoundState::Ready;
        if(matchedSound.state!=SoundState::Failed&&(!oldest||matchedSound.at<oldest->at))oldest=&matchedSound;
    }
    if(!oldest)return SoundState::Failed;
    const auto state=oldest->state;token=oldest->token;submittedCue=oldest->submittedCue;*oldest={};++gunCovered;return state;
}

bool PlayerSpawn(void* description,void* error,Ptr caller,void*& result){
    const auto saved=GetLastError();const auto desc=reinterpret_cast<Ptr>(description);
    const bool tracer=player_shot_visual::IsTracer(base,desc,caller);
    const bool exact=gun::DischargeSite(caller);
    Id cue{};Ptr type{};
    if(!tracer){
        if(preparedGun.description==description){cue=preparedGun.cue;preparedGun={};}
        const bool descriptor=exact||(Read(desc,type)&&type==base+0x2b0c8c8);
        if(!descriptor||(!cue&&!Read(desc+0x178,cue))||!cue||(!exact&&!gun::Named(cue)&&cue!=player_fire_flame::SoundCue)){SetLastError(saved);return false;}
    }
    const auto now=GetTickCount64();
    const auto ctx=shot::channel.Current(now);
    const auto bodies=shot::channel.Bodies(now);
    const auto mine=Resolve(bodies.local),peer=Resolve(bodies.remote);
    if(!ctx.Fresh(now)||!mine||!peer||mine==peer){SetLastError(saved);return false;}
    if(tracer){
        const auto sample=player_shot_visual::InspectSpawn(base,desc,caller,ctx,mine,peer);
        if(player_shot_visual::Covered(sample,now)){SetLastError(saved);result=nullptr;return true;}
        SetLastError(saved);result=spawn(description,error);const auto after=GetLastError();
        player_shot_visual::Spawned(sample,result,now);
        SetLastError(after);return true;
    }
    const auto owner=gun::Shooter(DescriptorObject(desc+0x2c8),DescriptorObject(desc+0x2d8),mine,peer,GunHolder);
    if(!owner.actor){SetLastError(saved);return false;}
    if(cue==player_fire_flame::SoundCue){
        using Route=player_fire_flame::AudioRoute;
        const auto route=player_fire_flame::RouteSound(ctx,bodies,owner.actor,cue,now);
        if(route==Route::Covered){SetLastError(saved);result=nullptr;return true;}
        if(route!=Route::Generic){
            SetLastError(saved);result=spawn(description,error);const auto after=GetLastError();
            if(route==Route::Peer)player_fire_flame::SoundSpawned(ctx,bodies,reinterpret_cast<Ptr>(result),now);
            if(route==Route::Local){
                SoundProbe observed{cue};observed.Observed(reinterpret_cast<Ptr>(result));
                ga::journal.Note({shot::FlamethrowerItem,cue,cue,ga::Route::OwnerDescriptor},
                    ProbeResult(r20_melee_audio::Readiness(observed.state,observed.token.entry!=0)));
            }
            SetLastError(after);return true;
        }
        if(!exact&&!gun::Named(cue)){SetLastError(saved);return false;}
    }
    const Id weapon=ObservedWeapon(owner.actor==peer?bodies.remote:bodies.local,owner.actor,owner.gun);
    if(owner.actor==peer){
        // A replicated partner can submit a first-person gun bank at the listener.
        // Its owner message will place the corresponding spatial cue at the muzzle.
        if(gun::ListenerCue(cue)){
            if(exact&&player_fire_twelve_weeks::scopes.Any()){
                const auto* scope=player_fire_twelve_weeks::scopes.Current();
                if(scope&&scope->holder.pair==bodies&&scope->holder.context.binding==ctx.binding&&
                   scope->holder.context.Same(ctx)&&scope->holder.weapon==weapon)
                    player_fire_twelve_weeks::DeferWorld(*scope,owner.gun,peer,cue);
            }
            ga::journal.Note({weapon,cue,0,ga::Route::ReplicaSpawn},ga::Result::ListenerSuppressed);
            ++gunLocalMix;SetLastError(saved);result=nullptr;return true;
        }
        SoundToken matching;Id submittedCue{};
        const auto* sc=player_fire_twelve_weeks::scopes.Any()?player_fire_twelve_weeks::scopes.Current():nullptr;
        const auto id=sc&&sc->wire&&player_fire_twelve_weeks::Subject(*sc,owner.gun,peer)?FireId(*sc):ShotId{};
        const auto credited=MatchShot(ctx,bodies.remote,cue,now,true,matching,submittedCue,id);
        if(credited!=SoundState::Failed){
            ga::journal.Note({weapon,cue,submittedCue,ga::Route::StockCredit},ProbeResult(credited));
            player_fire_twelve_weeks::ObservedSound(peer,credited,matching.entry,matching.generation);
            // The stock descriptor is optional; the peer's discharge already owns its process.
            SetLastError(saved);result=nullptr;return true;
        }
        SetLastError(saved);result=spawn(description,error);const auto after=GetLastError();
        SoundProbe matchedSound{cue};matchedSound.Observed(reinterpret_cast<Ptr>(result));
        if(Resolve(bodies.remote)==peer){
            auto state=r20_melee_audio::Readiness(matchedSound.state,matchedSound.token.entry!=0);
            if(result&&state==SoundState::Failed)state=SoundState::Pending;
            ga::journal.Note({weapon,cue,cue,ga::Route::ReplicaSpawn},ProbeResult(state));
            NoteShot(ctx,bodies.remote,cue,now,false,matchedSound.token,state,cue,id);
            player_fire_twelve_weeks::ObservedSound(peer,state,matchedSound.token.entry,matchedSound.token.generation);
        }
        SetLastError(after);return true;
    }
    GunCapture sample;sample.context=ctx;sample.shooter=bodies.local;sample.at=now;
    sample.event.kind=shot::Kind::Sound;sample.event.cue=cue;sample.event.nativeDischarge=exact;
    if(exact)sample.event.objectId=player_fire_twelve_weeks::DischargeId(ctx,sample.shooter,owner.gun,mine);
    if(GunPoint(owner.gun,sample.event.start)||GunPoint(owner.actor,sample.event.start))sample.event.origin=1;
    else sample.event.start={};
    SetLastError(saved);result=spawn(description,error);const auto after=GetLastError();
    if(Resolve(bodies.local)==mine){
        SoundProbe observed{cue};observed.Observed(reinterpret_cast<Ptr>(result));
        ga::journal.Note({weapon,cue,cue,ga::Route::OwnerDescriptor},
            ProbeResult(r20_melee_audio::Readiness(observed.state,observed.token.entry!=0)));
        if(result||exact)QueueGun(sample);
    }
    SetLastError(after);return true;
}
