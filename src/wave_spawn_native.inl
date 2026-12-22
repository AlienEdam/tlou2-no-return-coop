// Used by the VM spawn hook and the existing game-thread repair pass, under spawnCalls.
inline wave_spawns::LocalBody WaveBody(std::uintptr_t actor){
    const auto who=guest_combat::Identify(actor);
    if(who.id)return {who.id,actor,who.handle.generation,who.handle.slot};
    // The stock wave reads get-process-user-id immediately after creation. A body
    // can already have that ID before its native handle is available for adoption.
    std::uint64_t id{};
    if(actor&&!(actor&7)&&nr_enemy::Read(actor+0xc0,id)&&id)return {id,actor,0,0};
    return {};
}
inline bool SameWaveBody(wave_spawns::LocalBody body){
    if(!body)return false;
    const auto who=guest_combat::Identify(body.actor);
    return who.id==body.id&&(!body.generation||who.handle.generation==body.generation)&&
           (!body.handle||who.handle.slot==body.handle);
}
inline wave_spawns::LocalBody VmWaveBody(std::uintptr_t actor){
    auto body=WaveBody(actor);if(body||!actor)return body;
    body.actor=actor;
    native_join::native::Handle handle{};
    if(native_join::native::Read(actor+0x80,handle.slot)&&native_join::native::Read(actor+0x94,handle.generation)&&
       handle.slot&&handle.generation&&native_join::native::Resolve(handle)==actor){
        body.handle=handle.slot;body.generation=handle.generation;
    }
    return body;
}
inline wave_spawns::Id WaveFrame(){
    namespace mem=native_join::native;
    std::uintptr_t manager{};wave_spawns::Id frame{};
    return mem::game&&mem::Read(mem::game+0x4250bb0+sizeof(void*),manager)&&manager&&mem::Read(manager+0x48,frame)?frame:0;
}
struct WaveLookup {wave_spawns::LocalBody body{};bool gone{};};
template<class Natives> WaveLookup LookupWaveBody(Natives& game,wave_spawns::LocalBody original){
    using namespace wave_spawns;
    if(!original.handle||!original.generation)return {WaveBody(original.actor)};
    const native_join::native::Handle handle{original.handle,original.generation};
    auto matches=[&](LocalBody body){
        return body.id==original.id&&body.handle==original.handle&&body.generation==original.generation&&SameWaveBody(body);
    };
    // Resolve the saved handle on each attempt. Only call the game's ID lookup when the handle did not resolve.
    auto current=WaveBody(native_join::native::Resolve(handle));
    if(matches(current))return {current};
    current=WaveBody(game.WaveActor(original.id));
    if(matches(current))return {current};
    // A live process still owns the same user ID under another handle. Its provenance is ambiguous.
    if(current.id==original.id&&current.handle&&SameWaveBody(current))return {};
    std::uintptr_t occupant{};
    if(!native_join::native::Read(original.handle+8,occupant)||!occupant)return {};
    const auto next=WaveBody(occupant);
    const bool recycled=next.id&&next.handle==original.handle&&next.generation&&next.generation!=original.generation&&SameWaveBody(next);
    // A retired flag is usable only on the same ID and generation still occupying the saved handle.
    std::uintptr_t slot{},again{};std::uint32_t generation{};std::uint64_t id{};std::uint8_t flags{};
    const bool retired=native_join::native::Read(occupant+0x80,slot)&&slot==original.handle&&
        native_join::native::Read(occupant+0x94,generation)&&generation==original.generation&&
        native_join::native::Read(occupant+0xc0,id)&&id==original.id&&native_join::native::Read(occupant+0xc,flags)&&(flags&1);
    return {{},(recycled||retired)&&native_join::native::Read(original.handle+8,again)&&again==occupant};
}
inline bool RecycledWaveBody(wave_spawns::LocalBody body){
    const auto who=guest_combat::Identify(body.actor);
    if(who.id&&(who.id!=body.id||(body.generation&&who.handle.generation!=body.generation)))return true;
    std::uintptr_t occupant{};
    if(!body.handle||!native_join::native::Read(body.handle+8,occupant)||!occupant||occupant==body.actor)return false;
    const auto replacement=guest_combat::Identify(occupant);
    return replacement.id&&replacement.handle.slot==body.handle&&replacement.handle.generation!=body.generation;
}
inline std::uint32_t WaveClass(std::uintptr_t actor){
    std::uintptr_t table{};const auto& classes=enemy_death::retail::Classes;
    if(!base||!actor||!nr_enemy::Read(actor,table)||std::find(classes.begin(),classes.end(),table-base)==classes.end())return 0;
    return static_cast<std::uint32_t>(table-base);
}
inline wave_spawns::Signature WaveSignature(wave_spawns::LocalBody body,wave_spawns::Signature* observation=nullptr){
    using namespace wave_spawns;
    if(!SameWaveBody(body))return {};
    std::uintptr_t marker{},descriptor{};Signature signature{};
    signature.npcClass=WaveClass(body.actor);
    if(!signature.npcClass||!nr_enemy::Read(body.actor+0x48,signature.sourceId))return {};
    if(!(nr_enemy::Read(body.actor+0x3da0,marker)&&marker&&nr_enemy::Read(body.actor+0x3d98,signature.archetype))&&
       !(nr_enemy::Read(body.actor+0x35d0,descriptor)&&descriptor&&nr_enemy::Read(descriptor+0x18,signature.archetype)))return {};
    if(observation&&SameWaveBody(body))*observation=signature;
    return signature&&SameWaveBody(body)?signature:Signature{};
}
inline bool OrderedWave(const nr_enemy::Link& link,std::uint64_t spawner){
    return !practice::ActiveRoom()&&wave_spawns::WaveTemplate(spawner)&&waveOrders.Active(WaveScope(link),link.host);
}
inline encounter_join::EnemyBook::SpawnReservation WaveKey(wave_spawns::Scope s,const wave_spawns::Birth& b){
    return book.OrderedKey(s.run,s.encounter,b.spawner,b.occurrence);
}
inline bool SameWave(wave_spawns::Scope s,bool host){
    const auto link=channel.Raw();return WaveScope(link)==s&&waveOrders.Active(s,host);
}
inline wave_spawns::Placement HostWavePlacement(const nr_enemy::Link& link,std::uint64_t spawner,bool ordered){
    wave_spawns::Placement placement{};placement.spawner=spawner;
    if(ordered&&link.host)placement.impose=waveOrders.GuestPoint(WaveScope(link),spawner,GetTickCount64(),placement.point);
    return placement;
}
inline unsigned PublishWaveBirth(const encounter_join::EnemyBook::SpawnReservation& key,wave_spawns::Scope scope,
                             std::uint64_t location,std::uint64_t id,std::uintptr_t actor,const wave_spawns::Placement& placement){
    if(!key.run||!id||key.run!=scope.run||key.encounter!=scope.encounter||!SameWave(scope,true))return 0;
    wave_spawns::Birth birth{key.spawner,location,id,0,key.occurrence};
    nr_enemy::pose::NativePose initial{};wave_spawns::Point observed{};
    const bool readBack=enemy_animation::ReadRoot(actor,initial)&&guest_combat::Identify(actor).id==id;
    if(readBack)std::copy_n(initial.position.begin(),3,observed.begin());
    if((placement.captured||placement.applied)&&placement.result==actor){birth.point=placement.point;birth.hasPoint=true;}
    else if(readBack){birth.point=observed;birth.hasPoint=true;}
    // Freeze the actual host frame together with the birth identity on the first send and every retransmission.
    if(r97_melee::playerDodges.SupportsBirthTransform(scopeVersion.load())){
        if(readBack&&wave_spawns::BirthRotation(initial.rotation)){
            birth.point=observed;birth.hasPoint=true;birth.rotation=initial.rotation;
        }else if(birth.hasPoint&&wave_spawns::BirthRotation(placement.rotation)){
            birth.rotation=placement.rotation;
        }
    }
    const auto body=WaveBody(actor);
    const auto signature=body.id==id?WaveSignature(body):wave_spawns::Signature{};
    if(signature)infected_archetype::registry.Observe(scopeVersion.load(),birth.spawner,signature.archetype);
    unsigned slot{};
    const auto now=GetTickCount64();
    if(waveOrders.Publish(scope,birth,readBack?&observed:nullptr,placement.applied&&placement.result==actor,signature,!signature&&WaveClass(actor)!=0,&slot)){
        assault_director::director.Birth(scope,slot,id,now);
        birth.slot=static_cast<std::uint16_t>(slot);waveMembers.Born(scope,birth,false,now);
        auto r=wave_trace::Birth(wave_trace::Event::Published,scope,birth,now);
        r.host=true;r.generation=body.generation;r.scope=scopeVersion.load();wave_trace::journal.Note(r);
    }
    return slot;
}
inline bool HostClosedSlot(wave_spawns::Scope scope,const wave_spawns::Choice& choice){
    if(choice.terminal)return true;
    const auto key=WaveKey(scope,choice.birth);
    return book.WaveTerminal(key,choice.birth.hostId,true)&&waveOrders.Terminal(scope,choice.birth);
}
inline std::optional<wave_spawns::Point> WaveCombatPosition(wave_spawns::Scope scope,const wave_spawns::Birth& birth,std::uint64_t now){
    const auto row=book.HostWave(WaveKey(scope,birth),now,false);
    if(!row||row->id!=birth.hostId)return {};
    const auto sample=channel.IncomingFor(birth.spawner,birth.occurrence);
    wave_spawns::Point point{};
    if(sample&&sample->poseReady&&sample->hostBoot==scope.host&&sample->joinBoot==scope.guest&&sample->run==scope.run&&
       sample->encounter==scope.encounter&&nr_enemy::Fresh(*sample,now)){
        std::copy_n(sample->pose.position.begin(),3,point.begin());
    }else{
        point={row->x,row->y,row->z};
        if(point==wave_spawns::Point{})return {}; // The ordinary roster uses all zeros when it has no placement.
    }
    if(!wave_spawns::ValidPoint(point))return {};
    return point;
}
enum class Resolution {Missing,Waiting,Bound};
template<class Natives>
Resolution ResolveEarly(Natives& game,wave_spawns::Scope s,const wave_spawns::Choice& choice,std::uint64_t now,bool repairDue=false){
    using namespace wave_spawns;
    std::array<LocalBody,Capacity> bodies{};
    LocalBody reserved{};
    const auto exact=waveOrders.ReserveExact(s,choice.birth);
    const unsigned count=waveOrders.Candidates(s,choice,bodies,&reserved);
    if(exact)reserved=exact;
    if(!count)return exact?Resolution::Waiting:Resolution::Missing;
    const auto key=WaveKey(s,choice.birth);
    auto position=WaveCombatPosition(s,choice.birth,now);
    if(!position&&exact&&choice.birth.hasPoint){
        const auto live=book.HostWave(key,now,false);
        if(live&&live->id==choice.birth.hostId)position=choice.birth.point;
    }
    if(!position&&!reserved)reserved=waveOrders.ReserveNominal(s,choice);
    if(reserved){
        const auto lookup=LookupWaveBody(game,reserved);
        if(exact&&lookup.gone){
            if(repairDue&&position&&choice.birth.hasPoint&&waveOrders.ReleaseExact(s,choice,reserved))
                return Resolution::Missing;
            return Resolution::Waiting;
        }
        const auto live=lookup.body;
        if(waveOrders.ConfirmClaim(s,choice,reserved,live,WaveSignature(live))&&live!=reserved){
            std::replace(bodies.begin(),bodies.begin()+count,reserved,live);
            reserved=live;
        }
    }
    if(!position)return Resolution::Waiting;
    const auto player=game.Faction(encounter_join::PlayerSymbol);
    if(!player||game.Faulted())return Resolution::Waiting;
    Rank best{};LocalBody winner{};bool uncertain=false;
    for(unsigned i=0;i<count;++i){
        const auto body=bodies[i];
        if(exact&&body.id!=exact.id)continue;
        const auto note=[&](const char* reason){waveOrders.NoteCandidate(s,choice,body,now,reason);};
        if(book.Local(body.id).key){note("already in combat roster");continue;}
        const auto who=guest_combat::Identify(body.actor);
        const LocalBody observed{who.id,body.actor,who.handle.generation,who.handle.slot};
        const char* mismatch=observed.id!=body.id?"stock id unresolved":
            body.generation&&observed.generation!=body.generation?"stock generation differs":
            body.handle&&observed.handle!=body.handle?"stock slot differs":nullptr;
        if(mismatch){
            waveOrders.NoteCandidate(s,choice,body,now,mismatch,&observed);
            if(!exact&&RecycledWaveBody(body)){note("generation recycled");waveOrders.Forget(s,body,false);}
            else {
                uncertain=true;
            }
            continue;
        }
        const auto local=WaveSignature(body);
        if(!local){note("signature unreadable");uncertain=true;continue;}
        if(local.npcClass!=choice.signature.npcClass||local.archetype!=choice.signature.archetype){note("class or archetype differs");continue;}
        nr_enemy::pose::NativePose pose{};
        if(!enemy_animation::ReadRoot(body.actor,pose)){note("position unreadable");uncertain=true;continue;}
        Rank rank=CompareBody(choice.signature,*position,local,{pose.position[0],pose.position[1],pose.position[2]});
        if(body==reserved&&rank.kind==Match::Archetype)rank.kind=Match::Indexed;
        if(!Better(rank,best)){note(rank.kind==Match::None?"position outside match":"another candidate ranks higher");continue;}
        const auto enemy=game.ReadEnemy(body.id);
        if(game.Faulted())return Resolution::Waiting;
        if(!enemy.alive){note(enemy.killed?"stock body killed":"liveness unknown");if(enemy.killed&&exact){
                if(repairDue&&choice.birth.hasPoint&&waveOrders.ReleaseExact(s,choice,body))return Resolution::Missing;
            }else if(enemy.killed)waveOrders.Forget(s,body,false);else uncertain=true;continue;}
        const auto faction=game.Faction(body.id);
        if(game.Faulted())return Resolution::Waiting;
        if(!faction){note("faction unreadable");uncertain=true;continue;}
        if(faction==player||!SameWaveBody(body)){note("friendly or body changed");continue;}
        if(winner)waveOrders.NoteCandidate(s,choice,winner,now,"another candidate ranks higher");
        note("eligible for combat binding");
        best=rank;winner=body;
    }
    if(!winner)return exact||(uncertain&&!repairDue)?Resolution::Waiting:Resolution::Missing;
    if(!SameWaveBody(winner)||!SameWave(s,false))return Resolution::Waiting;
    const bool bound=waveOrders.Bind(s,choice,winner,best,[&]{
        return book.RecordSpawn(key,choice.birth.location,winner.id,encounter_join::WaveSpawnRecipe,false,now,true,choice.birth.hostId);
    },{WaveFrame(),now});
    return bound?Resolution::Bound:Resolution::Waiting;
}
inline wave_spawns::Choice DirectorChoice(wave_spawns::Scope s,unsigned after=0){
    const auto members=assault_director::director.GuestMembers(s);
    auto choice=waveOrders.Peek(s,after);
    while(members&&choice&&!members->Has(choice.birth.slot))choice=waveOrders.Peek(s,choice.birth.slot);
    return choice;
}
inline bool TestConstructorAllowed(Game& game,wave_spawns::Scope scope,std::uint64_t recipe,bool signedChoice){
    const auto state=assault_director::director.Current(scope);
    if(!state||state->ordinal!=1)return true;
    std::size_t type{};
    {
        std::lock_guard lock(wave_test::mutex);
        const auto& s=wave_test::selection;
        if(state->test==wave_test::Counts{}&&(s.scope!=scope||s.effective==wave_test::Counts{}))return true;
        if(!signedChoice||!recipe||s.scope!=scope||!s.finished)return false;
        type=std::find(s.recipes.begin(),s.recipes.end(),recipe)-s.recipes.begin();
    }
    if(type>=wave_test::Names.size())return false;
    const auto proof=RosterResidency(game,type,recipe);
    if(proof!=wave_roster::Proof::Ready){
        std::lock_guard lock(wave_test::mutex);auto& s=wave_test::selection;
        if(s.scope==scope){s.birthRefused[type]++;s.refusal[type]=proof;}
        return false;
    }
    return assault_director::director.Ordinal(scope)==1;
}
inline std::uint64_t GuestCredit(const nr_enemy::Link& link){
    return link.host||native_join::practiceProfile?0:encounter_outcome::journal.GuestCredit(wave_trace::Of(DirectorScope(link)));
}
// Consult the current outcome at the constructor boundary, after resolving any
// signed choice. A yielded call may have started while the fight was live.
inline bool RetireUnsignedWave(const nr_enemy::Link& link){
    const auto credit=GuestCredit(link);
    if(!credit)return false;
    if(auto* a=wave_trace::active){a->row.creditTick=credit;a->row.end="credited without host birth";}
    return true;
}
inline std::uint64_t* GuestDirectorWave(Game& game,Native original,std::uint64_t* out,std::uint64_t count,
        const std::array<std::uint64_t,5>& stock,const nr_enemy::Link& link,unsigned ordinal){
    const auto scope=WaveScope(link);
    const auto state=assault_director::director.Current(scope);
    const auto pick=waveMembers.Next(scope,ordinal,state,true,state&&state->test!=wave_test::Counts{}?stock[0]:0);
    if(auto* a=wave_trace::active)wave_trace::Choice(a->row,pick.choice.birth);
    if(pick.exhausted){*out=0;return out;}
    // A VM/native call can re-enter on the same thread under the recursive spawn lock.
    struct FinishCall {
        wave_spawns::Scope scope;unsigned wave;const assault_members::Pick& pick;
        ~FinishCall(){const auto saved=GetLastError();waveMembers.EndNative(scope,wave,pick);SetLastError(saved);}
    } finish{scope,ordinal,pick};
    const auto& birth=pick.choice.birth;
    if(!birth.slot&&RetireUnsignedWave(link)){*out=0;return out;}
    auto args=birth.slot?wave_spawns::ConstructorArgs(stock,birth):stock;
    if(!TestConstructorAllowed(game,scope,args[0],birth.slot!=0)){*out=0;return out;}
    wave_spawns::Placement placement{};placement.spawner=args[0];
    if(birth.hasPoint){placement.impose=true;placement.point=birth.point;placement.rotation=birth.rotation;}
    const auto key=birth.slot?WaveKey(scope,birth):encounter_join::EnemyBook::SpawnReservation{};
    if(!birth.slot&&infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(stock[0])))
        r97_look::EarlyConstructor(ConsumeBirthDeadline(scopeVersion.load(),stock[0]));
    r97_look::Spawn look;r97_look::Begin(look,LookKey(key,link,scopeVersion.load()),&placement,birth.hostId);
    auto* result=r97_look::Call(&look,original,out,count,args.data(),game.context);
    const auto error=GetLastError();const auto body=result&&*result?VmWaveBody(*result):wave_spawns::LocalBody{};
    const auto now=game.Tick();bool registered=false;
    if(!body.actor)waveMembers.NativeMiss(scope,ordinal,pick.slot,now);
    if(body.actor&&SameWave(scope,false)){
        const auto* point=(placement.captured||placement.applied)&&placement.result==body.actor?&placement.point:nullptr;
        if(birth.slot&&body&&SameWaveBody(body)){
            nr_enemy::pose::NativePose pose{};wave_spawns::Point actual{};
            const bool read=enemy_animation::ReadRoot(body.actor,pose);
            if(read)std::copy_n(pose.position.begin(),3,actual.begin());
            waveOrders.DirectorConstructor(scope,birth,body,placement.applied&&placement.result==body.actor,read?&actual:nullptr);
        }
        if(birth.slot)waveOrders.ConstructorSeen(scope,birth,{WaveFrame(),now});
        waveMembers.Returned(scope,ordinal,pick.slot,args[0],body,now,point);
        waveMembers.Service(scope,book,now,&waveOrders,&WaveFrame);
        registered=key.run&&book.SpawnRecorded(key,body.id);
        if(registered){
            SpawnEvidence(key,body.id,body.actor,false,birth.hostId);
            PlaceSignedBirth(game,scope,birth,body,now);
        }
        assault_director::director.LocalMember(scope,body);
    }
    r97_look::Commit(look,registered,registered?body.id:0,body.actor!=0);
    SetLastError(error);return result;
}
inline void ProbeDirectorMember(wave_spawns::Scope scope,std::uint64_t now){
    const auto saved=waveMembers.Probe(scope,now);if(!saved)return;
    const auto& body=saved->vm;
    auto actor=body.actor;
    if(body.handle&&body.generation){
        // Read the current occupant of the original handle. The old address may now belong to an unrelated process.
        if(!native_join::native::Read(body.handle+8,actor)||!actor)return;
    }
    const auto seen=WaveBody(actor);
    if(waveMembers.Observed(scope,*saved,seen,now))
        assault_director::director.LocalMember(scope,{seen.id,body.actor,seen.generation,seen.handle},saved->wave);
}
// Keep a separate argument array for the synchronous native. The interpreter still owns
// all five VM registers and receives the returned actor from its original wave call.
inline std::uint64_t* GuestWave(Game& game,Native original,std::uint64_t* out,std::uint64_t count,
                                const std::array<std::uint64_t,5>& stock,const nr_enemy::Link& link,
                                wave_spawns::Choice choice,bool repair){
    using Use=wave_spawns::Ledger::Use;
    const auto s=WaveScope(link);const auto version=scopeVersion.load();
    if(!SameWave(s,false)){*out=0;return out;}
    auto* trace=!repair&&wave_trace::active?&wave_trace::active->row:nullptr;
    if(trace)wave_trace::Choice(*trace,choice.birth);
    // Returning to stock from a gate that requested a yield means the VM
    // declined it. Never leave an extended wait for a second caller.
    if(trace&&wave_trace::active->waiting)waveOrders.CancelLater(s,trace->vm);
    if(!repair){
        // Earlier physical wave calls have already returned their actors to the VM. A new call must receive its own actor.
        Game probe{game.context};
        while(choice&&!HostClosedSlot(s,choice)){
            if(choice.body){
                const auto key=WaveKey(s,choice.birth);
                if(!key.run){*out=0;return out;}
                const bool ended=book.WaveTerminal(key,choice.body.id,false);
                if(!ended&&!SameWaveBody(choice.body)){
                    const auto live=LookupWaveBody(game,choice.body).body;
                    if(waveOrders.RefreshBound(s,choice,live))choice.body=live;
                }
                if(!ended&&SameWaveBody(choice.body)&&book.SpawnRecorded(key,choice.body.id)&&
                   waveOrders.Finish(s,choice.birth,choice.body,Use::Natural,stock[0],false,nullptr,{WaveFrame(),game.Tick()})){
                    PlaceSignedBirth(game,s,choice.birth,choice.body,game.Tick());
                    *out=choice.body.actor;++adopted;return out;
                }
                waveOrders.Unavailable(s,choice,ended);
                // A temporarily unreadable actor must not consume another
                // signed birth or keep this call from adopting a later actor.
                choice=DirectorChoice(s,choice.birth.slot);
                if(trace)wave_trace::Choice(*trace,choice.birth);
                if(!choice){*out=0;return out;}
                continue;
            }
            if(!choice.signature){if(waveOrders.AwaitingSignature(s,choice,game.Tick()))choice={};break;}
            const auto result=ResolveEarly(probe,s,choice,game.Tick());
            if(result==Resolution::Missing)break;
            if(result==Resolution::Waiting){
                if(waveOrders.ReserveExact(s,choice.birth)){*out=0;return out;}
                choice={};break;
            }
            choice=DirectorChoice(s,choice.birth.slot);
        }
    }
    if(trace){wave_trace::Choice(*trace,choice.birth);trace->terminal=choice.terminal;}
    if(choice&&HostClosedSlot(s,choice)){
        if(!repair)waveOrders.Finish(s,choice.birth,{},Use::Terminal);
        *out=0;return out;
    }
    const auto key=choice?WaveKey(s,choice.birth):encounter_join::EnemyBook::SpawnReservation{};
    if(choice&&!key.run){*out=0;return out;}
    if(choice&&waveOrders.ReserveExact(s,choice.birth)){*out=0;return out;}
    if(choice&&choice.body){*out=0;return out;}
    // A completed wait is not authority to create a guest-only reinforcement.
    // A later signed birth is still eligible for the ordinary repair path.
    if(!choice&&!repair&&RetireUnsignedWave(link)){*out=0;return out;}
    if(!choice&&!repair&&r97_melee::playerDodges.PairedHoldout(version)){
        if(trace)trace->end="holdout without host birth";
        *out=0;return out;
    }
    if(!choice&&waveOrders.SlotsUsed(s)>=wave_spawns::Capacity){
        const auto settings=encounter_scaling::effective.At(game.Tick());
        if(settings.capture>1||settings.assault>1||settings.cap>1||settings.rate!=1){*out=0;return out;}
    }
    auto args=choice?wave_spawns::ConstructorArgs(stock,choice.birth):stock;
    if(!TestConstructorAllowed(game,s,args[0],bool(choice))){*out=0;return out;}
    wave_spawns::Placement placement{};placement.spawner=args[0];
    if(choice&&choice.birth.hasPoint){placement.impose=true;placement.point=choice.birth.point;placement.rotation=choice.birth.rotation;}
    const bool replacement=choice&&waveOrders.NeedsReplacement(s,choice.birth);
    if(choice){
        const auto live=replacement?book.HostWave(key,game.Tick(),false):std::nullopt;
        if(!waveOrders.BeginConstructor(s,choice.birth,live&&live->id==choice.birth.hostId,{WaveFrame(),game.Tick()})){
            *out=0;return out;
        }
    }
    struct ConstructorGuard {
        wave_spawns::Scope scope;wave_spawns::Birth birth;bool unregisteredReturn{};
        ~ConstructorGuard(){
            if(!birth.slot)return;
            const auto saved=GetLastError();waveOrders.EndConstructor(scope,birth,unregisteredReturn);SetLastError(saved);
        }
    } owner{s,choice.birth};
    if(!choice&&infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(stock[0])))
        r97_look::EarlyConstructor(ConsumeBirthDeadline(scopeVersion.load(),stock[0]));
    r97_look::Spawn look;r97_look::Begin(look,LookKey(key,link,version),&placement,choice.birth.hostId);
    std::uint64_t* result{};
    if(repair){
        if(r97_look::Guarded(look,original,out,count,args.data(),game.context))result=out;
    }else result=r97_look::Call(&look,original,out,count,args.data(),game.context);
    const auto error=GetLastError();
    const auto actor=result?*result:0;
    const auto body=actor?WaveBody(actor):wave_spawns::LocalBody{};
    bool recorded=false;
    if(body&&SameWave(s,false)){
        if(wave_spawns::HumanWaveTemplate(args[0])&&enemy_animation::Family(body.actor)==1&&SameWaveBody(body))
            waveOrders.Conflict(s,args[0]);
        if(choice){
            const bool prePlaced=placement.applied&&placement.result==actor;
            nr_enemy::pose::NativePose observed{};wave_spawns::Point point{};
            const bool readBack=SameWaveBody(body)&&enemy_animation::ReadRoot(body.actor,observed);
            if(readBack)std::copy_n(observed.position.begin(),3,point.begin());
            wave_spawns::Rank checked{};
            if(repair&&readBack&&choice.signature){
                const auto pos=WaveCombatPosition(s,choice.birth,game.Tick());
                if(pos)checked=wave_spawns::CompareBody(choice.signature,*pos,WaveSignature(body),point);
            }
            const auto localType=replacement?WaveSignature(body):wave_spawns::Signature{};
            const bool atSignedPoint=readBack&&wave_spawns::NearSignedBirth(point,choice.birth.point);
            recorded=(!replacement||(atSignedPoint&&localType&&localType.archetype==choice.signature.archetype&&
                localType.npcClass==choice.signature.npcClass))&&waveOrders.FinishAndRecord(s,choice.birth,body,repair?Use::Backfill:Use::Natural,[&]{
                return book.RecordSpawn(key,args[1],body.id,encounter_join::WaveSpawnRecipe,repair,game.Tick(),true,choice.birth.hostId,false);
            },stock[0],prePlaced,readBack?&point:nullptr,checked,{WaveFrame(),game.Tick()});
            if(recorded){
                SpawnEvidence(key,body.id,body.actor,false,choice.birth.hostId,repair);
                if(repair)++repaired;
                // For an already moving backfill or a constructor without an explicit frame, retain r39's live placement.
                if(choice.birth.hasPoint)PlaceSignedBirth(game,s,choice.birth,body,game.Tick());
                else if(repair||!prePlaced){r15_context::Scope allow;if(allow)PlaceNewWave(game,key,body.id);}
            }else{
                if(!book.Local(body.id).key)waveOrders.RetireUnassigned(s,body,args[0],game.Tick());
                *result=0;
            }
        }else{
            const auto* point=placement.captured&&placement.result==actor?&placement.point:nullptr;
            nr_enemy::pose::NativePose pose{};wave_spawns::Point observed{};
            const bool readBack=enemy_animation::ReadRoot(actor,pose)&&SameWaveBody(body);
            if(readBack)std::copy_n(pose.position.begin(),3,observed.begin());
            waveOrders.RememberEarly(s,stock[0],body,game.Tick(),point,readBack?&observed:nullptr,WaveFrame(),scopeVersion.load());
        }
    }
    owner.unregisteredReturn=actor&&!recorded;
    r97_look::Commit(look,recorded,recorded?body.id:0,actor!=0);
    SetLastError(error);return result;
}
inline void SettleDirectorMember(Game& game,wave_spawns::Scope scope,std::uint64_t now){
    auto& director=assault_director::director;
    const auto item=director.Due(scope,now);if(!item)return;
    const auto& body=item->body;
    auto note=[&](const char* reason,bool ordered=false,bool done=false){director.Settled(*item,reason,ordered,done,now);};
    if(!body.handle||!body.generation){note("unverified native handle");return;}
    const native_join::native::Handle handle{body.handle,body.generation,0};
    const auto actor=native_join::native::Resolve(handle);
    if(!actor||!SameWaveBody({body.id,actor,body.generation,body.handle})){
        if(RecycledWaveBody(body))note("generation retired",false,true);
        else note("awaiting same native handle");
        return;
    }
    if(actor==native_join::native::Player(0)||actor==native_join::native::Player(1))return;
    const auto reading=game.ReadEnemy(body.id);
    if(game.Faulted())return;
    auto current=[&]{return native_join::native::Resolve(handle)==actor&&SameWaveBody({body.id,actor,body.generation,body.handle})&&
                            SameWave(scope,false)&&director.GuestEnabled(scope);};
    auto livePair=[&]{return waveMembers.ProtectsFromSettlement(scope,body,book,now);};
    auto ready=[&]{
        const auto faction=game.Faction(body.id),player=game.Faction(encounter_join::PlayerSymbol);
        if(game.Faulted()||!faction||!player||faction==player||game.PeerDeathState(body.id)!=encounter_join::PeerDeath::Ready)return false;
        const auto partner=guest_combat::Identify(native_join::native::Player(1));
        if(!partner.id)return true;
        const auto action=melee_query::Read(game,body.id),copy=melee_query::Read(game,partner.id);
        return action.valid&&copy.valid&&!melee_query::Pairs(action,partner.id,body.id)&&!melee_query::Pairs(copy,partner.id,body.id);
    };
    // A failed family read must not bypass a human request. Known infected keep their original wait.
    const bool shareDeathWait=enemy_animation::Family(actor)!=1;
    const auto result=assault_director::OrderOrphan(*item,now,reading.alive,reading.killed,current,livePair,ready,[&]{
        waveMembers.SettlementOrder(scope,body,book,true);
        const bool issued=game.Die(body.id);
        if(!issued)waveMembers.SettlementOrder(scope,body,book,false);
        return issued;
    },[&]{return shareDeathWait?director.ReserveHumanDeath(scope,body,now,GetTickCount64()):nullptr;});
    note(result.reason,result.submitted&&!shareDeathWait,result.done);
}
using CanBackfill=bool(*)(wave_spawns::Scope);
inline bool FirstDirectorBody(Game& game,const nr_enemy::Link& link,wave_spawns::Scope s,std::uint64_t now){
    auto& director=assault_director::director;
    const auto state=director.Current(s);
    if(!state||!link.Fresh(now))return false;
    const auto birth=waveMembers.FirstBodyCandidate(*state,book,now);
    if(!birth.slot||!waveOrders.EmptyForFirstBody(s,birth)||book.TrialView(birth.spawner,birth.occurrence).key)return false;
    const auto point=WaveCombatPosition(s,birth,now);
    const auto original=originalSpawn.load();
    const auto key=WaveKey(s,birth);
    if(!point||!original||!key.run||(!birth.hasPoint&&(!birth.location||!game.Locator(birth.location))))return false;
    // A delayed repair starts with the host's current point. Verify the complete live frame after registration.
    const std::array<std::uint64_t,5> args{birth.spawner,birth.location,0,0,1};
    wave_spawns::Placement placement{};placement.spawner=birth.spawner;placement.impose=true;placement.point=*point;
    const auto latest=director.Current(s);
    if(!TestConstructorAllowed(game,s,birth.spawner,true))return false;
    if(!latest||!SameWave(s,false)||!director.GuestEnabled(s)||!waveMembers.BeginFirstBody(*latest,birth,book,game.Tick()))return false;
    r97_look::Spawn look;r97_look::Begin(look,LookKey(key,link,scopeVersion.load()),&placement,birth.hostId);
    std::uint64_t out[2]{};
    const bool returned=r97_look::Guarded(look,original,out,args.size(),args.data(),game.context);
    const auto body=VmWaveBody(returned?out[0]:0);bool recorded=false;
    auto receipt=wave_trace::Birth(wave_trace::Event::Repair,s,birth,game.Tick());
    receipt.managed=true;receipt.repair=true;receipt.scope=scopeVersion.load();
    receipt.returned=body.actor!=0;receipt.guestId=body.id;receipt.generation=body.generation;
    wave_trace::journal.Note(receipt);
    if(body.actor&&SameWave(s,false)){
        const auto at=game.Tick();
        waveOrders.ConstructorSeen(s,birth,{WaveFrame(),at});
        if(waveMembers.Returned(s,latest->ordinal,birth.slot,birth.spawner,body,at,nullptr,false,true)){
            director.LocalMember(s,body,latest->ordinal);
            waveMembers.Service(s,book,at,&waveOrders,&WaveFrame);
            recorded=body.id&&book.SpawnRecorded(key,body.id);++repaired;
            if(recorded){
                SpawnEvidence(key,body.id,body.actor,false,birth.hostId,true);
                PlaceSignedBirth(game,s,birth,body,at);
            }
        }
    }
    r97_look::Commit(look,recorded,recorded?body.id:0,body.actor!=0);
    return true;
}
inline void MaintainWave(Game& game,const nr_enemy::Link& link,std::uint64_t now,CanBackfill canBackfill){
    using namespace wave_spawns;
    const auto s=WaveScope(link);
    const bool managed=assault_director::director.GuestEnabled(s)&&assault_director::director.Ordinal(s);
    if(managed&&FirstDirectorBody(game,link,s,now))return;
    const auto ordinary=waveMembers.OrdinarySlots(s);
    const auto work=waveOrders.Maintain(s,now,managed?&ordinary:nullptr);
    if(work.job==Job::None)return;
    if(work.job==Job::Resolve){
        if(HostClosedSlot(s,work.choice))return;
        const bool mayCreate=work.repairDue&&canBackfill(s);
        if(ResolveEarly(game,s,work.choice,now,mayCreate)!=Resolution::Missing||!mayCreate)return;
    }
    if(work.job==Job::Backfill||work.job==Job::Resolve){
        if(work.job==Job::Backfill&&!canBackfill(s))return;
        if(HostClosedSlot(s,work.choice))return;
        const auto key=WaveKey(s,work.choice.birth);
        if(!key.run)return;
        // The signed point can supply a placement even if this PC has no corresponding location marker.
        if(!work.choice.birth.hasPoint&&(!work.choice.birth.location||!game.Locator(work.choice.birth.location)))return;
        const std::array<std::uint64_t,5> args{work.choice.birth.spawner,work.choice.birth.location,0,0,1};
        std::uint64_t out[2]{};
        if(SameWave(s,false)){
            const auto* result=GuestWave(game,originalSpawn.load(),out,5,args,link,work.choice,true);
            auto r=wave_trace::Birth(wave_trace::Event::Repair,s,work.choice.birth,now);
            r.repair=true;r.returned=result&&*result;r.scope=scopeVersion.load();
            if(r.returned){const auto body=WaveBody(*result);r.guestId=body.id;r.generation=body.generation;}
            wave_trace::journal.Note(r);
        }
        return;
    }
    const auto body=work.pending.body;
    if(!SameWaveBody(body)){
        // Native resolution can be briefly unavailable while the engine is constructing a process.
        // A verified later generation at the same address proves this record retired.
        if(RecycledWaveBody(body))waveOrders.Forget(s,body,false);
        return;
    }
    const auto reading=game.ReadEnemy(body.id);if(game.Faulted())return;
    if(!reading.alive){if(reading.killed)waveOrders.Forget(s,body,false);return;}
    const auto faction=game.Faction(body.id),player=game.Faction(encounter_join::PlayerSymbol);
    if(game.Faulted()||!faction||!player||faction==player||!SameWaveBody(body)||!SameWave(s,false))return;
    if(work.job==Job::Pair){
        if(HostClosedSlot(s,work.choice))return;
        const auto key=WaveKey(s,work.choice.birth);
        waveOrders.BindOrdinal(s,work.choice,body,now,[&]{
            return book.RecordSpawn(key,work.choice.birth.location,body.id,encounter_join::WaveSpawnRecipe,false,now,true);
        },WaveFrame());
        return;
    }
    if(book.Local(body.id).key||game.PeerDeathState(body.id)!=encounter_join::PeerDeath::Ready)return;
    if(SameWaveBody(body)&&SameWave(s,false)&&waveOrders.MayRetire(s,body,game.Tick())&&game.Die(body.id))
        waveOrders.Forget(s,body,true);
}
