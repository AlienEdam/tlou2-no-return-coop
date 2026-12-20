// Installed health-method wrappers already delimit the write. Retain the innermost positive-to-zero
// return on this fiber, including stock writes outside either player's damage-dispatch scope.
struct NativeZeroWriter {
    static inline enemy_wound_fiber::Slot<NativeZeroWriter> active;
    NativeZeroWriter* parent{};
    std::uintptr_t component{},caller{};float before{-1};const char* method{};bool nested{};
    static float Health(std::uintptr_t at){
        struct Value {int whole;float fraction;};Value hp{};std::uintptr_t table{};
        if(!at||!native::Read(at,table)||table!=native::game+HealthVtable||!native::Read(at+0x40,hp)||
           hp.whole<0||hp.whole>1000000||!(hp.fraction>=0&&hp.fraction<1))return -1;
        return static_cast<float>(hp.whole)+hp.fraction;
    }
    float requested{};
    bool traceOnly{},innerChange{};
    NativeZeroWriter(void* hp,void* address,const char* route,float amount=0):
        caller(reinterpret_cast<std::uintptr_t>(address)),method(route),requested(amount){
        if(!activeHost.load(std::memory_order_relaxed)&&!(finisher_presentation::ownsDeath&&activeGuest.load(std::memory_order_relaxed))){
            traceOnly=true;return;
        }
        Capture(hp);
    }
    // The original debit may call a hooked setter on the same component.
    // A signed mirror has its own readback. Never trace that nested write
    // before it returns to settlement. Independent zero evidence stays active.
    static bool SignedMirror(std::uintptr_t at){
        return at&&issuingComponent==at&&enemies::applyingHostHealth;
    }
    // Ordinary guest writes lacked a baseline. Read it only after admission.
    void Admit(void* hp){
        if(traceOnly&&!SignedMirror(reinterpret_cast<std::uintptr_t>(hp))&&rescue_damage::Due(GetTickCount64()))Capture(hp);
    }
    void Capture(void* hp){
        const auto error=GetLastError();
        component=reinterpret_cast<std::uintptr_t>(hp);before=Health(component);
        if(before>0)parent=active.Set(this);
        SetLastError(error);
    }
    ~NativeZeroWriter(){
        if(before<=0)return;
        const auto error=GetLastError();
        active.Set(parent);
        if(!traceOnly&&!nested&&Health(component)==0){
            for(auto* p=parent;p;p=p->parent)if(p->component==component)p->nested=true;
            lethal_contacts::HealthZero row{};
            row.tick=GetTickCount64();row.component=component;row.before=before;row.method=method;
            // Module lookup is restricted to actual zeros; per-frame readers never query pages.
            HMODULE module{};
            if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(caller),&module)){
                const auto image=reinterpret_cast<std::uintptr_t>(module);
                row.caller=caller-image;row.module=image==native::game?"retail":module==GetModuleHandleW(L"NoReturnStandalone.asi")?"plugin":"other";
            }else{row.module="unresolved";row.caller=caller;}
            row.owner="native health method";
            auto* d=lethal_contacts::dispatch.Get();
            auto* physical=physicalBlow.Get();
            if(!d&&physical&&physical->observation.physical)d=&physical->observation;
            if(d&&d->key.victim.component==component){
                d->writerZero=true;
                row.scope=d->key.scope;row.target=d->key.target;row.generation=d->key.victim.generation;
                row.actor=d->physical?physical->body:d->body;row.weapon=d->physical?physical->hit.weapon:d->blow.weapon;
                row.owner=d->physical?"physical player":"peer lethal dispatcher";
            }
            const auto c=terminal_finisher::journal.ForComponent(component);
            if(c.event.serial&&c.life.scope==Scope(enemies::CurrentLink())&&
               Actor{{c.current.stamp.entry,c.life.generation},c.life.target.hostId}.Matches(c.current.body)&&
               VerifiedDeathBody(native::game,c.life.target.hostId,c.current.stamp)==c.current.body){
                row.scope=c.life.scope;row.target=c.life.target;row.generation=c.life.generation;row.actor=c.current.body;
                row.hit=c.event.serial;
            }
            if(!d&&finisher_presentation::ownsDeath){
                const auto link=enemies::CurrentLink();
                const auto e=finisher_presentation::ledger.ForComponent(component,Scope(link),row.tick);
                if(e.wire&&link.Fresh(row.tick)){
                    const auto victim=link.host?e.key.target.hostId:e.key.target.guestId;
                    const Actor actor{{e.clip.slot,e.key.generation},victim};
                    const auto body=native::Resolve(actor.handle);
                    std::uintptr_t stable{};
                    if(actor.Matches(body)&&native::Read(body+0x610,stable)&&stable==component){
                        finisher_presentation::ledger.Hold(e,e.hit,row.tick,true,nullptr);
                        row.scope=e.key.scope;row.target=e.key.target;row.generation=e.key.generation;row.actor=body;
                    }
                }
            }
            lethal_contacts::RecordZero(row);
        }
        if(SignedMirror(component)){SetLastError(error);return;}
        const auto tick=GetTickCount64();
        if(!nested&&!innerChange&&rescue_damage::Due(tick)&&Health(component)!=before){
            rescue_damage::Sample(enemies::scopeVersion.load(),tick,component,caller,method,requested,before,
                                  enemies::applyingHostHealth,issuingComponent);
            for(auto* p=parent;p;p=p->parent)if(p->component==component)p->innerChange=true;
        }
        SetLastError(error);
    }
};
