// Included in guest_combat.hpp. Both retail NPC classes share the same response ABI.
using NpcResponse=void(__fastcall*)(void*,void*,void*,std::uintptr_t,std::uintptr_t);
struct ReactionSource {std::uintptr_t victim{},attack{};};
inline enemy_wound_fiber::Slot<ReactionSource> reactionSource;
inline NpcResponse originalHumanResponse{},originalInfectedResponse{};
inline std::atomic<std::uint64_t> guestWeaponResponses{},guestWeaponQueueMisses{},replicaResponsesBlocked{};
inline std::atomic<std::uint64_t> guestBulletResponses{},unmatchedBulletResponses{},replicaBulletResponsesBlocked{};
inline constexpr std::uintptr_t NpcBaseRva=0x48b990,NpcInfectedRva=0x5a07d0;
inline constexpr std::uintptr_t AttackInitRva=0x394c10,AttackDestroyRva=0x395010,NpcDebitRva=0x1d4fbb0;
inline constexpr std::uintptr_t AttackBaseTable=0x2b1c308;

inline gunshot_trace::Frame TraceGunshot(std::uintptr_t event,std::uintptr_t victim,bool npcResponse,std::uintptr_t caller=0){
    namespace trace=gunshot_trace;
    if(!enemies::worldActive||(!activeHost&&!activeGuest)||issuingComponent||!event||!victim)return {};
    if(NativeCause(native::game,event,npcResponse)!=hits::Cause::MeasuredBullet)return {};
    std::uint64_t gun{};
    if(!native::Read(event+0x20,gun)||!player_shot_surface::Firearm(gun))return {};
    const auto shooter=native::Player(0);
    const auto physical=r15_audio::identity::BodyOf(shooter),target=r15_audio::identity::BodyOf(victim);
    if(!physical||!target||victim==shooter||victim==native::Player(1)||enemy_wound_actor::ResolveHandle(event+8)!=physical)return {};
    if(const auto* parent=trace::active.Get();parent&&parent->event==event&&trace::Token(shooter,victim,gun))return *parent;
    if(!npcResponse){
        std::uintptr_t table{},callback{};
        if(!native::Read(victim,table)||!table||!native::Read(table+0x18a8,callback)||
           (callback!=native::game+NpcBaseRva&&callback!=native::game+NpcInfectedRva))return {};
    }
    const auto now=GetTickCount64();const auto link=enemies::CurrentLink();
    if(!link.Fresh(now))return {};
    const auto info=ReadNpcBullet(event);
    const auto row=enemies::FindLocal(target.id);
    hits::Target mapped{};
    if(row.key.run==link.run&&row.key.encounter==link.encounter&&row.key.id==target.id&&row.paired&&!row.friendly)
        mapped={row.key.spawner,row.key.occurrence,link.host?row.peerId:target.id,link.host?target.id:row.peerId};
    const auto token=trace::journal.Begin({Scope(link),mapped,physical,target,gun,now,trace::XYZ(info.point),
        trace::XYZ(info.ray),info.zone.value_or(UINT32_MAX),link.host});
    if(token&&limb_record::enabled.load()){
        unsigned parts{};std::uint64_t joint{};
        if(native::Read(event+0x48,parts)&&parts==1)native::Read(event+0x50,joint);
        limb_record::Start(limb_record::Contact(Scope(link),mapped,link.host,link.host,victim,token,0,gun,joint,
            enemy_animation::Family(victim)),victim,shooter);
    }
    if(token&&hit_visuals::channel.Enabled(Scope(link),now)){
        hit_visuals::Impact impact{};impact.weapon=gun;impact.family=hit_visuals::Family(enemy_animation::Family(victim));
        unsigned parts{};if(native::Read(event+0x48,parts)&&parts==1)native::Read(event+0x50,impact.joint);
        const auto point=trace::XYZ(info.point),ray=trace::XYZ(info.ray);
        nr_impact::Root root{};enemy_wound_native::Fields relative{};
        if(point&&ray&&enemy_animation::RootParentReadable(victim,native::game+0x8f0b080)&&BulletRoot(victim,root)&&
           enemy_wound_native::Localize(relative,{root.position,root.rotation},*point,*ray)){
            impact.point=relative.point;impact.ray=relative.ray;impact.located=true;
        }
        const auto* parent=hit_visuals::bullet.Get();
        const auto projectile=parent&&parent->victim==victim&&(parent->descriptor==event||caller==0x11a0af3)?parent->projectile:0;
        hit_visuals::owner.Begin(token,{Scope(link),physical,target,gun,point.value_or(trace::Vec{}),projectile,link.host},impact,now);
    }
    if(token&&enemy_wounds::Epoch()){
        const auto check=enemy_wounds::BindContact(enemy_wounds::pins,row,link,target,enemies::scopeVersion.load());
        trace::journal.Note(token,check==enemy_wounds::Decision::Presented?"physical contact bound to roster":check.reason);
    }
    return {token,event,shooter,victim,gun,physical,target};
}

struct NativeWeaponFrame {
    std::uintptr_t victim{},event{},component{};
    NativeWeaponFrame* previous{};
    struct Frames : enemy_wound_fiber::Slot<NativeWeaponFrame>{
        explicit operator bool()const{return Get()!=nullptr;}
    };
    static inline Frames active;
    static bool Owns(std::uintptr_t hp){const auto* current=active.Get();return hp&&current&&current->component==hp;}
    static bool Nested(std::uintptr_t victim,std::uintptr_t event){
        for(auto* frame=active.Get();frame;frame=frame->previous)if(frame->victim==victim&&frame->event==event)return true;
        return false;
    }
    void Run(NpcResponse next,void* scratch,std::uintptr_t a,std::uintptr_t b){
        previous=active.Set(this);
        __try{next(reinterpret_cast<void*>(victim),reinterpret_cast<void*>(event),scratch,a,b);}
        __finally{active.Set(previous);}
    }
    void RunMeasured(EffectiveContact& probe,NpcResponse next,void* scratch,std::uintptr_t a,std::uintptr_t b){
        auto* old=effectiveContact.Set(&probe);
        auto* priorWitness=clicker_reaction::observing.Get();clicker_reaction::observing.Set(probe.reaction.body?&probe.reaction:nullptr);
        const auto source=probe.FirearmSource();
        const auto* before=enemy_wound_surface::Exchange(source.shooter?&source:nullptr);
        probe.BeginHealthSample(event);bool returned=false;
        __try{Run(next,scratch,a,b);returned=true;}
        __finally{
            const auto saved=GetLastError();probe.firearmHealth.Leave(returned);
            enemy_wound_surface::Exchange(before);effectiveContact.Set(old);clicker_reaction::observing.Set(priorWitness);
            SetLastError(saved);
        }
    }
};
inline bool ReportGuestWeapon(ProtectedCopies& owners,hits::Channel& stream,hits::Scope scope,native::Handle seat,
                              std::uintptr_t victim,std::uintptr_t event,float amount,const hits::MeleeImpact& impact,
                              std::uint64_t now,std::uintptr_t& component){
    native::Handle source{};
    if(!scope||!seat.slot||!native::Read(event+8,source))return false;
    source.reserved=0;
    if(source!=seat)return false;
    const auto local=Identify(native::Resolve(seat)),target=Identify(victim);
    if(!local.id||!target.id||target.id==local.id)return false;
    const auto copy=owners.FindCopy(scope,target);
    if(!copy.key||!copy.hostId||!copy.component||!native::Read(victim+0x610,component)||component!=copy.component)return false;
    if(captive::Block(victim,target.id))return false;
    if(!owners.QueueWeaponMelee(scope,copy,local,amount,impact,now,stream)){++guestWeaponQueueMisses;return false;}
    ++guestWeaponResponses;return true;
}
inline bool GuestWeaponResponse(ProtectedCopies& owners,hits::Channel& stream,hits::Scope scope,native::Handle seat,
                                std::uintptr_t victim,std::uintptr_t event,float amount,const hits::MeleeImpact& impact,
                                std::uint64_t now,NpcResponse next,void* scratch,std::uintptr_t a,std::uintptr_t b,DWORD saved){
    std::uintptr_t hp{};
    if(!ReportGuestWeapon(owners,stream,scope,seat,victim,event,amount,impact,now,hp))return false;
    if(auto* currentEffective=effectiveContact.Get();currentEffective&&currentEffective->scope==scope&&currentEffective->nativeEvent==event&&
       currentEffective->victim==victim&&currentEffective->component==hp)currentEffective->described=true;
    // A renewal cannot retract this report. Only its own response and enclosing dispatch share the debit.
    for(auto* hit=physicalBlow.Get();hit&&hit->incomingTarget==victim&&hit->incomingEvent==event;hit=hit->parent)
        hit->queuedComponent=hp;
    NativeWeaponFrame frame{victim,event,hp};
    SetLastError(saved);frame.Run(next,scratch,a,b);return true;
}
inline bool MeasuredResponse(ProtectedCopies& owners,hits::Channel& stream,hits::Scope scope,native::Handle seat,std::uintptr_t image,
                             std::uintptr_t victim,std::uintptr_t event,hits::Cause cause,std::uint64_t now,NpcResponse next,
                             void* scratch,std::uintptr_t a,std::uintptr_t b,DWORD saved){
    native::Handle source{};
    if(!scope||!hits::Measured(cause)||!native::Read(event+8,source))return false;
    source.reserved=0;
    if(!seat.slot)return false;
    std::uint64_t sourceWeapon{};
    if(cause==hits::Cause::MeasuredBullet&&native::Read(event+0x20,sourceWeapon)&&player_shot_surface::Firearm(sourceWeapon)){
        const auto owner=enemy_wound_actor::ResolveHandle(reinterpret_cast<std::uintptr_t>(&seat));
        if(!owner||enemy_wound_actor::ResolveHandle(event+8)!=owner)return false;
    }else if(source!=seat)return false;
    const auto player=Identify(native::Resolve(seat)),target=Identify(victim);
    const auto copy=owners.FindCopy(scope,target);
    if(!player.id||target.id==player.id||!copy.hostId)return false;
    if(cause==hits::Cause::MeasuredMelee&&captive::Block(victim,target.id)){SetLastError(saved);return true;}
    auto* parent=effectiveContact.Get();
    BulletObservation observation;
    if(cause==hits::Cause::MeasuredBullet)observation=ReadNpcBullet(event,captureStockProjectile.load(std::memory_order_relaxed));
    std::optional<std::array<float,4>> point=observation.point;
    if(cause==hits::Cause::MeasuredMelee){hits::MeleeImpact impact{};float amount{};
        if(ReadWeaponMelee(event,amount,impact))point=impact.worldPoint;}
    if(parent&&parent->scope==scope&&parent->copy.key==copy.key&&parent->local==player&&parent->component==copy.component&&
       parent->nativeEvent==event&&(parent->Measuring()||parent->bulletSerial)){
        // The enclosing hit will read health after both native callbacks return.
        if(parent->bulletSerial)parent->unknownReaction=true;
        if(cause==hits::Cause::MeasuredMelee)parent->meleeResponseSeen=true;
        parent->measuredWrite=true;parent->responseZone=observation.zone;parent->response=observation;
        if(point)parent->MeasureImpact(*point);
        NativeWeaponFrame frame{victim,event,copy.component};
        SetLastError(saved);frame.Run(next,scratch,a,b);return true;
    }
    EffectiveContact probe;probe.Begin(owners,stream,scope,player,source,copy,image,victim,now,false);
    if(!probe.component)return false;
    // This call is the local attacker's actual NPC response. Some responses update HP
    // inside the method without passing through either outer health hook.
    probe.measuredCause=cause;probe.nativeEvent=event;probe.measuredWrite=true;
    if(cause==hits::Cause::MeasuredBullet&&native::Read(event+0x20,probe.weapon))probe.ObserveFirearm();
    if(point)probe.MeasureImpact(*point);
    probe.responseZone=observation.zone;probe.response=observation;native::Read(event+0x20,probe.weapon);native::Read(event+0x40,probe.rawAmount);
    probe.ObserveMelee(now);
    NativeWeaponFrame frame{victim,event,probe.component};
    SetLastError(saved);frame.RunMeasured(probe,next,scratch,a,b);
    const auto afterError=GetLastError();probe.FinishMeasured(image,now);
    if(parent&&parent->Measuring()&&parent->scope==scope&&parent->copy.key==copy.key&&parent->component==copy.component){
        std::uintptr_t hp{};float after{};
        if(ReadHealth(image,target,victim,copy.component,hp,after))parent->childLoss+=(std::max)(0.f,probe.initialHealth-after);
    }
    SetLastError(afterError);return true;
}
inline bool AttachGuestBullet(ProtectedCopies& owners,hits::Channel& stream,hits::Scope scope,native::Handle seat,
                              std::uintptr_t victim,std::uintptr_t event,float amount,const hits::BulletImpact& shot,std::uint64_t now){
    native::Handle source{};std::uintptr_t hp{};
    if(!scope||!seat.slot||!native::Read(event+8,source))return false;
    source.reserved=0;
    const auto owner=enemy_wound_actor::ResolveHandle(reinterpret_cast<std::uintptr_t>(&seat));
    if(!owner||enemy_wound_actor::ResolveHandle(event+8)!=owner)return false;
    const auto local=Identify(native::Resolve(seat)),target=Identify(victim);
    const auto copy=owners.FindCopy(scope,target);
    if(!local.id||local.id==target.id||!copy.hostId||!copy.component||!native::Read(victim+0x610,hp)||hp!=copy.component)return false;
    const auto parent=effectiveContact.Get();
    const auto serial=parent&&parent->scope==scope&&parent->bulletEvent==event&&parent->local==local&&
        parent->copy.key==copy.key&&parent->component==hp?parent->bulletSerial:0;
    const bool attached=stream.AttachBullet(scope,copy.Target(),BulletOwner(copy,local),amount,shot,now,serial);
    if(attached&&serial&&shot.world){parent->responseZone=shot.world->zone;parent->response=ReadNpcBullet(event,captureStockProjectile.load(std::memory_order_relaxed));parent->MeasureImpact(shot.world->point);}
    return attached;
}
// A constructor claim that lost combat binding is still an ordinary NPC on P2.
inline bool LocalClaimResponse(const nr_enemy::Link& link,std::uint64_t now,std::uintptr_t image,native::Handle seat,
        NpcResponse next,void* victim,void* event,void* scratch,std::uintptr_t a,std::uintptr_t b,DWORD saved){
    if(link.host||!link.Fresh(now))return false;
    const auto v=reinterpret_cast<std::uintptr_t>(victim),e=reinterpret_cast<std::uintptr_t>(event);
    const auto body=enemies::WaveBody(v);const auto scope=enemies::WaveScope(link);
    const auto slot=enemies::waveOrders.SeparateClaim(scope,body);
    if(!slot||enemies::book.Local(body.id).key)return false;
    native::Handle origin{};const auto player=Identify(native::Resolve(seat)),target=Identify(v);
    wave_spawns::ClaimContact note;note.slot=static_cast<std::uint16_t>(slot);
    if(!target.id||target.id!=body.id||!player.id||player.id==target.id||!native::Read(e+8,origin)||
       origin.generation!=player.handle.generation||!player.Matches(native::Resolve(origin))||
       !native::Read(e+0x18,note.attack)||note.attack>1||!native::Read(e+0x20,note.weapon)||!note.weapon||
       !native::Read(e+0x40,note.nominal)||!std::isfinite(note.nominal)||note.nominal<=0.f)return false;
    std::uintptr_t hp{};float health{};
    if(ReadHealth(image,target,v,0,hp,health))note.before=health;
    NativeWeaponFrame frame{v,e,hp};
    SetLastError(saved);frame.Run(next,scratch,a,b);
    const auto returned=GetLastError();
    std::uintptr_t current{};
    if(hp&&ReadHealth(image,target,v,hp,current,health))note.after=health;
    if(!enemies::book.Local(body.id).key)enemies::waveOrders.NoteClaimContact(scope,body,note);
    SetLastError(returned);return true;
}
inline void WeaponResponseBody(NpcResponse next,void* victim,void* event,void* scratch,std::uintptr_t a,std::uintptr_t b){
    const auto v=reinterpret_cast<std::uintptr_t>(victim),e=reinterpret_cast<std::uintptr_t>(event);
    const bool host=activeHost.load(std::memory_order_acquire),guest=activeGuest.load(std::memory_order_acquire);
    if((!host&&!guest)||NativeWeaponFrame::Nested(v,e)){next(victim,event,scratch,a,b);return;}
    const auto saved=GetLastError();
    hits::MeleeImpact impact{};float amount{};
    const auto now=GetTickCount64();
    // NPC weapon responses may enter directly, outside the common damage dispatcher.
    std::uint8_t throwResult{};
    if(RunThrowDamage([&](void* hit,void* body){
        next(body,hit,scratch,a,b);return std::uint8_t{};
    },true,event,victim,host,now,saved,throwResult))return;
    if(replicaDodgeContact&&replicaDodgeContact(e,v,now)){SetLastError(saved);return;}
    if(guest&&!native_join::practiceProfile&&enemies::worldActive&&native_join::shared.actorAllowed&&
       LocalClaimResponse(enemies::CurrentLink(),now,native::game,native::Seat(0),next,victim,event,scratch,a,b,saved))return;
    if(host){
        // A locally generated partner contact can carry a different weapon or an empty ray.
        // Its source and matched victim establish who owns it.
        hits::Cause cause{};
        if(HostReplicaContact(e,v,now,0,cause,true)){
            if(cause==hits::Cause::Bullet)++replicaBulletResponsesBlocked;else ++replicaResponsesBlocked;
            SetLastError(saved);return;
        }
        SetLastError(saved);
        r15_host_audio::Dispatch(event,victim,now,[&](void* hit,void* target){
            next(target,hit,scratch,a,b);return std::uint8_t{};
        },true);
        return;
    }else if(guest&&ReadWeaponMelee(e,amount,impact)&&!(practice::ActiveRoom()&&Identify(v).id==practice::RunnerId())){
        const auto& point=impact.worldPoint;const auto& direction=impact.direction;
        melee_trace::CurrentData(melee_trace::InfectedResponse,melee_trace::Detail,33,{impact.weapon,
            melee_trace::Bits(point[0],point[1]),melee_trace::Bits(point[2],direction[0]),
            melee_trace::Bits(direction[1],direction[2]),melee_trace::Bits(amount)});
        const auto scope=ContactScope(e,v,now);
        const auto link=enemies::CurrentLink();
        if(!link.host&&link.Fresh(now)&&Scope(link)==scope&&
           GuestWeaponResponse(copies,channel,scope,native::Seat(0),v,e,amount,impact,now,next,scratch,a,b,saved))return;
    }else if(guest){
        const auto shot=WorldBullet(e,true);
        if(shot&&native::Read(e+0x40,amount)){
            const auto scope=ContactScope(e,v,now);const auto link=enemies::CurrentLink();
            if(!link.host&&link.Fresh(now)&&Scope(link)==scope&&scope){
                if(AttachGuestBullet(copies,channel,scope,native::Seat(0),v,e,amount,shot,now)){
                    ++guestBulletResponses;
                    std::uintptr_t hp{};native::Read(v+0x610,hp);NativeWeaponFrame frame{v,e,hp};
                    SetLastError(saved);frame.Run(next,scratch,a,b);return;
                }
                ++unmatchedBulletResponses;
            }
        }
    }
    if(guest&&!(practice::ActiveRoom()&&Identify(v).id==practice::RunnerId())){
        const auto cause=NativeCause(native::game,e,true);
        if(hits::Measured(cause)){
            const auto scope=ContactScope(e,v,now);const auto link=enemies::CurrentLink();
            if(!link.host&&link.Fresh(now)&&Scope(link)==scope&&
               MeasuredResponse(copies,channel,scope,native::Seat(0),native::game,v,e,cause,now,next,scratch,a,b,saved))return;
        }
    }
    SetLastError(saved);next(victim,event,scratch,a,b);
}
inline void ScopedWeaponResponse(NpcResponse next,void* victim,void* event,void* scratch,std::uintptr_t a,std::uintptr_t b){
    const auto* prior=enemy_wound_surface::Current();
    if(!prior){WeaponResponseBody(next,victim,event,scratch,a,b);return;}
    const auto address=reinterpret_cast<std::uintptr_t>(event);
    std::uint64_t weapon{};unsigned type{};
    const bool same=prior->victim==reinterpret_cast<std::uintptr_t>(victim)&&native::Read(address+0x18,type)&&type==0&&
        native::Read(address+0x20,weapon)&&weapon==prior->weapon&&
        r15_audio::identity::Resolve(enemy_wound_actor::ResolveHandle(address+8))==prior->shooter;
    if(same){WeaponResponseBody(next,victim,event,scratch,a,b);return;}
    enemy_wound_surface::Exchange(nullptr);
    __try{WeaponResponseBody(next,victim,event,scratch,a,b);}
    __finally{enemy_wound_surface::Exchange(prior);}
}
inline void WeaponResponse(NpcResponse next,void* victim,void* event,void* scratch,std::uintptr_t a,std::uintptr_t b){
    const auto saved=GetLastError();
    if(MissedSwing(event,victim,true)||captive::Event(reinterpret_cast<std::uintptr_t>(event),reinterpret_cast<std::uintptr_t>(victim),true))return;
    auto shot=TraceGunshot(reinterpret_cast<std::uintptr_t>(event),reinterpret_cast<std::uintptr_t>(victim),true);
    auto* prior=gunshot_trace::active.Set(shot.token?&shot:nullptr);
    limb_record::Key watched{limb_record::Trace(shot.token),shot.victim,shot.event};
    auto* previousWatch=watched.ref?limb_record::active.Set(&watched):nullptr;
    gunshot_trace::journal.Note(shot.token,next==originalInfectedResponse?"infected response":"base NPC response");
    // A physical NPC response may enter directly, with no enclosing health dispatch.
    enemy_wound_surface::Source source{shot.shooter,shot.victim,shot.weapon,0,0,0,false,shot.token};
    const auto* inherited=enemy_wound_surface::Current();
    const bool owns=shot.token&&(!inherited||inherited->peer||inherited->shooter!=shot.shooter||
        inherited->victim!=shot.victim||inherited->weapon!=shot.weapon||inherited->trace!=shot.token);
    if(owns)enemy_wound_surface::Exchange(&source);
    SetLastError(saved);
    auto frame=ReadBlow(event,victim);
    frame.incomingEvent=reinterpret_cast<std::uintptr_t>(event);
    frame.incomingTarget=reinterpret_cast<std::uintptr_t>(victim);
    auto* previousBlow=physicalBlow.Set(&frame);frame.parent=previousBlow;
    if(previousBlow&&previousBlow->incomingEvent==frame.incomingEvent&&previousBlow->incomingTarget==frame.incomingTarget)
        frame.queuedComponent=previousBlow->queuedComponent;
    if(previousBlow&&frame.event==previousBlow->event&&frame.victim==previousBlow->victim&&
       frame.hit.Complete()&&previousBlow->hit.weapon==frame.hit.weapon)previousBlow->hit=frame.hit;
    ReactionSource origin{reinterpret_cast<std::uintptr_t>(victim),reinterpret_cast<std::uintptr_t>(event)};
    const auto* parentOrigin=reactionSource.Get();
    const bool sameInfected=parentOrigin&&parentOrigin->victim==origin.victim&&parentOrigin->attack==origin.attack;
    auto* priorOrigin=reactionSource.Set(next==originalInfectedResponse||sameInfected?&origin:nullptr);
    __try{ScopedWeaponResponse(next,victim,event,scratch,a,b);}
    __finally{const auto err=GetLastError();if(shot.token&&(!prior||prior->token!=shot.token)){
        hit_visuals::owner.End(shot.token,GetTickCount64());
        limb_record::SnapshotAt(watched.ref,shot.victim,limb_record::Point::After);
    }
    if(watched.ref)limb_record::active.Set(previousWatch);
    SetLastError(err);reactionSource.Set(priorOrigin);physicalBlow.Set(previousBlow);if(owns)enemy_wound_surface::Exchange(inherited);gunshot_trace::active.Set(prior);}
}
inline void HumanResponseImplementation(void* v,void* e,void* out,std::uintptr_t a,std::uintptr_t b){
    WeaponResponse(originalHumanResponse,v,e,out,a,b);
}
inline void __fastcall HumanResponse(void* v,void* e,void* out,std::uintptr_t a,std::uintptr_t b){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::BaseResponse,mt::Word(v),mt::Word(e),mt::Word(out),a,_ReturnAddress(),-1);
    HumanResponseImplementation(v,e,out,a,b);
}
inline void InfectedResponseImplementation(void* v,void* e,void* out,std::uintptr_t a,std::uintptr_t b){
    WeaponResponse(originalInfectedResponse,v,e,out,a,b);
}
inline void __fastcall InfectedResponse(void* v,void* e,void* out,std::uintptr_t a,std::uintptr_t b){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::InfectedResponse,mt::Word(v),mt::Word(e),mt::Word(out),a,_ReturnAddress(),-1);
    InfectedResponseImplementation(v,e,out,a,b);
}
inline bool InstallWeaponMelee(std::uintptr_t base){
    using encounter_start_pin::Target;
    for(const auto& pin:std::array{Target{"npc-attack-response",NpcBaseRva,32,0x39f4fa6c24c8fb7dULL},
        Target{"infected-attack-response",NpcInfectedRva,32,0xd53b485861aff055ULL},
        Target{"attack-info-destroy",AttackDestroyRva,0xb,0xaf7e947a1067fa87ULL}})
        if(!enemies::Matches(base,pin))return false;
    return MH_CreateHook(reinterpret_cast<void*>(base+NpcBaseRva),reinterpret_cast<void*>(&HumanResponse),
                         reinterpret_cast<void**>(&originalHumanResponse))==MH_OK&&
           MH_CreateHook(reinterpret_cast<void*>(base+NpcInfectedRva),reinterpret_cast<void*>(&InfectedResponse),
                         reinterpret_cast<void**>(&originalInfectedResponse))==MH_OK;
}

struct WeaponMeleeMethods {
    using Init=void(__fastcall*)(void*,int);
    using Destroy=void(__fastcall*)(void*);
    using Debit=void(__fastcall*)(void*,float,std::uint8_t,std::uint8_t,std::uint8_t);
    Init init{};Destroy destroy{};Debit debit{};NpcResponse respond{};
    bool operator==(const WeaponMeleeMethods&)const=default;
    explicit operator bool()const{return init&&destroy&&debit&&respond;}
};
inline WeaponMeleeMethods WeaponMethods(std::uintptr_t base,std::uintptr_t victim){
    std::uintptr_t table{},debit{},response{};
    if(!victim||!native::Read(victim,table)||!table||!native::Read(table+0x12f0,debit)||
       debit!=base+NpcDebitRva||!native::Read(table+0x18a8,response)||
       (response!=base+NpcBaseRva&&response!=base+NpcInfectedRva))return {};
    return {reinterpret_cast<WeaponMeleeMethods::Init>(base+AttackInitRva),
            reinterpret_cast<WeaponMeleeMethods::Destroy>(base+AttackDestroyRva),
            reinterpret_cast<WeaponMeleeMethods::Debit>(debit),
            response==base+NpcBaseRva?originalHumanResponse:originalInfectedResponse};
}
struct alignas(16) WeaponAttack {
    std::array<std::uint8_t,0xa00> data{};
    template<class T> void Put(std::size_t at,const T& value){std::memcpy(data.data()+at,&value,sizeof(value));}
    template<class T> T Get(std::size_t at)const{T value{};std::memcpy(&value,data.data()+at,sizeof(value));return value;}
};
inline bool ConstructWeapon(WeaponMeleeMethods::Init init,WeaponAttack& attack,int type){
    __try{init(attack.data.data(),type);return true;}
    __except(NR_FREEZE_FILTER(197, r15_context::NativeException(GetExceptionCode()))){++nativeFaults;return false;}
}
inline void DestroyWeapon(WeaponMeleeMethods::Destroy destroy,WeaponAttack& attack){
    __try{destroy(attack.data.data());}
    __except(NR_FREEZE_FILTER(198, r15_context::NativeException(GetExceptionCode()))){++nativeFaults;}
}
// Construct the same projectile specialization used by physical stock hits.
inline bool FillProjectile(WeaponAttack& attack,std::uintptr_t base,native::Handle source,
                           std::uintptr_t victim,const hits::ProjectileContact& contact,float amount){
    const auto shooter=native::Resolve(source);
    std::array<std::uint8_t,0x50> from{},to{};
    if(!contact.Valid()||!shooter||!victim||!native::Read(shooter+0x100,from)||!native::Read(victim+0x100,to)||
       attack.Get<std::uintptr_t>(0)!=base+AttackBaseTable||attack.Get<unsigned>(0x18)!=0)return false;
    attack.Put(0,base+HitEvent);attack.Put(8,source.slot);attack.Put(0x10,source.generation);
    attack.Put(0x20,contact.item);attack.Put(0x40,amount);
    attack.Put(0x44,unsigned(contact.points));attack.Put(0x48,unsigned(contact.joint!=0));
    attack.Put(0x50,contact.joint);attack.Put(0x110,contact.point);attack.Put(0x120,contact.ray);
    if(contact.points)attack.Put(0x150,contact.pointDamage);
    attack.Put(0x8e0,to);attack.Put(0x950,from);
    attack.Put(0x9a0,contact.kind);attack.Put(0x9a8,contact.item);attack.Put(0x9b4,contact.headshot);
    return true;
}
inline bool DebitWeapon(WeaponMeleeMethods::Debit debit,void* victim,float amount){
    __try{debit(victim,amount,0,1,0);return true;}
    __except(NR_FREEZE_FILTER(199, r15_context::NativeException(GetExceptionCode()))){++nativeFaults;return false;}
}
struct ReactionDebit {
    Actor target{};std::uintptr_t body{},component{};
    hits::MeleeApplication* receipt{};
    bool reactionOnly{};
    static inline thread_local ReactionDebit* active{};
    static bool Owns(std::uintptr_t hp){
        const auto frame=active;
        std::uintptr_t component{};
        return frame&&hp&&hp==issuingComponent&&hp==frame->component&&frame->target.Matches(frame->body)&&
            native::Read(frame->body+0x610,component)&&component==hp;
    }
    static bool BlockSet(std::uintptr_t hp,int amount){
        int before{};
        if(!active||!active->reactionOnly||!Owns(hp)||!native::Read(hp+0x40,before)||amount>=before)return false;
        ++active->receipt->reactionDebitsBlocked;return true;
    }
    static bool Block(std::uintptr_t hp,std::uintptr_t caller,float amount){
        const auto frame=active;
        if(!frame||(!frame->reactionOnly&&caller!=FinisherReturn)||!std::isfinite(amount)||amount<=0.f||!Owns(hp))return false;
        ++frame->receipt->reactionDebitsBlocked;return true;
    }
};
inline bool RespondWeapon(NpcResponse respond,void* victim,WeaponAttack& attack,hits::MeleeApplication& outcome,bool reactionOnly=false,Dispatch projectile=nullptr){
    alignas(16) std::array<std::uint8_t,0x620> result{};
    constexpr int empty=-1;
    for(unsigned i=0;i<32;++i)std::memcpy(result.data()+0x10+0x30*i,&empty,sizeof(empty));
    const auto body=reinterpret_cast<std::uintptr_t>(victim);
    ReactionDebit frame{Identify(body),body,issuingComponent,&outcome,reactionOnly};
    ReactionSource origin{body,reinterpret_cast<std::uintptr_t>(attack.data.data())};
    auto* priorOrigin=reactionSource.Set(&origin);
    auto* prior=ReactionDebit::active;ReactionDebit::active=&frame;
    __try{
        __try{
            if(projectile)projectile(attack.data.data(),victim);
            else respond(victim,attack.data.data(),result.data(),1,1);
            return true;
        }
        __finally{ReactionDebit::active=prior;reactionSource.Set(priorOrigin);}
    }
    __except(NR_FREEZE_FILTER(200, r15_context::NativeException(GetExceptionCode()))){++nativeFaults;return false;}
}
template<class Current>
bool ApplyThrownProjectile(std::uintptr_t base,const hits::Event& hit,native::Handle seat,std::uintptr_t body,
                           const WeaponMeleeMethods& methods,Dispatch dispatch,Current current,clicker_reaction::Sample& sample){
    if(!methods||!dispatch||!hits::Valid(hit)||hit.cause!=hits::Cause::ThrownImpact||!hit.bullet.contact.item||!current())return false;
    WeaponAttack attack{};
    if(!ConstructWeapon(methods.init,attack,0))return false;
    struct Cleanup {WeaponAttack& attack;WeaponMeleeMethods::Destroy destroy;~Cleanup(){DestroyWeapon(destroy,attack);}} cleanup{attack,methods.destroy};
    if(!FillProjectile(attack,base,seat,body,hit.bullet.contact,0.f)||!current())return false;
    hits::MeleeApplication receipt{};
    sample.body=body;sample.fiber=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());
    auto* previous=clicker_reaction::observing.Set(&sample);
    const bool returned=RespondWeapon(methods.respond,reinterpret_cast<void*>(body),attack,receipt,true,dispatch);
    clicker_reaction::observing.Set(previous);
    return returned;
}
template<class Current,class Reserve>
bool ApplyWeaponAttack(std::uintptr_t base,const hits::Event& hit,native::Handle partner,void* victim,
                       const WeaponMeleeMethods& methods,Current&& current,Reserve&& reserve,hits::MeleeApplication& applied,
                       hits::BulletApplication* bullet=nullptr,bool reactionOnly=false){
    const bool shot=hit.cause==hits::Cause::Bullet&&hit.bullet.world.has_value();
    if((shot?!bullet:hit.cause!=hits::Cause::WeaponMelee||bullet)||!hits::Valid(hit)||!methods||!victim||!current())return false;
    if(reactionOnly&&(!shot||!hits::TerminalImpact(hit)||hit.bullet.world->kind!=1))return false;
    const auto debit=[&]{
        if(!current()||!reserve())return false;
        applied.debitEntered=true;
        applied.debitReturned=DebitWeapon(methods.debit,victim,hits::DebitAmount(hit));
        if(bullet){bullet->entered=true;bullet->returned=applied.debitReturned;}
        return true;
    };
    // A verified damage call without its native response can change only HP.
    if(shot&&!hit.bullet.world->kind)return debit();
    if(!partner.slot||!partner.generation)return false;
    const auto weapon=shot?hit.bullet.weapon:hit.melee.weapon;
    if(shot?!KnownBulletWeapon(Identify(native::Resolve(partner)),weapon):!encounter_join::FindWeaponArt(weapon))return false;
    const auto type=shot?0u:1u;
    // Prepare and validate the retail type before committing damage. The reaction runs after the debit.
    WeaponAttack attack{};
    if(!ConstructWeapon(methods.init,attack,static_cast<int>(type)))return false;
    struct Cleanup {WeaponAttack& info;WeaponMeleeMethods::Destroy destroy;~Cleanup(){DestroyWeapon(destroy,info);}} cleanup{attack,methods.destroy};
    if(attack.Get<std::uintptr_t>(0)!=base+AttackBaseTable||attack.Get<std::uint32_t>(0x18)!=type)return false;
    attack.Put(8,partner.slot);attack.Put(0x10,partner.generation);
    attack.Put(0x20,weapon);attack.Put(0x40,hit.amount);
    attack.Put(0x110,shot?hit.bullet.world->point:hit.melee.worldPoint);
    attack.Put(0x120,shot?hit.bullet.WorldRay():hit.melee.direction);
    attack.Put(0x9a0,shot?hit.bullet.world->kind:std::bit_cast<std::uint32_t>(hit.amount));
    if(shot){
        if(hit.bullet.contact.item&&!FillProjectile(attack,base,partner,reinterpret_cast<std::uintptr_t>(victim),
                                                    hit.bullet.contact,hit.amount))return false;
        attack.Put(0x9d0,hit.bullet.world->zone);
    }
    if(reactionOnly){
        if(!current()||!reserve())return false;
        bullet->reactionOnly=true;
    }else if(!debit())return false;
    if((reactionOnly||applied.debitReturned)&&current()){
        applied.guestSource=attack.Get<std::uintptr_t>(8)==partner.slot&&attack.Get<std::uint32_t>(0x10)==partner.generation;
        applied.responseEntered=true;
        if(bullet){
            bullet->stockEvent=true;bullet->guestSource=applied.guestSource;
            bullet->stockWeapon=attack.Get<std::uint64_t>(0x20);bullet->stockAmount=attack.Get<float>(0x40);
            bullet->responsePoint=attack.Get<std::array<float,4>>(0x110);bullet->responseRay=attack.Get<std::array<float,4>>(0x120);
            bullet->responseKind=attack.Get<std::uint32_t>(0x9a0);bullet->responseZone=attack.Get<std::uint32_t>(0x9d0);
            std::copy_n(bullet->responsePoint.begin(),3,bullet->stockPoint.begin());
            std::copy_n(bullet->responseRay.begin(),3,bullet->stockDirection.begin());
            bullet->point=bullet->stockPoint;bullet->direction=bullet->stockDirection;
        }
        applied.responseReturned=RespondWeapon(methods.respond,victim,attack,applied,reactionOnly||(shot&&hit.bullet.contact.item));
    }
    return !reactionOnly||applied.responseEntered; // A started debit can only be observed from here, even if its target retired during the call.
}
