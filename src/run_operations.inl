// Game-only run and board operations from r97.
bool RangePinned(const settings_pin::Range& range) {
    std::array<std::uint8_t,2048> bytes{};
    SIZE_T copied{};
    if(range.length>bytes.size() || !ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(gameBase+range.rva),bytes.data(),range.length,&copied) || copied!=range.length){::standalone::start_report::Note(range.rva,range.length);return false;}
    std::uint64_t hash=0xcbf29ce484222325ULL;
    for(std::size_t i=0;i<range.length;++i){hash^=bytes[i];hash*=0x100000001b3ULL;}
    if(hash!=range.fingerprint)::standalone::start_report::Note(range.rva,range.length);
    return hash==range.fingerprint;
}
bool ActiveDifficultyPinned() {
    return r16_difficulty::Verify([](const r16_difficulty::Pin& p){return RangePinned({p.rva,p.length,p.hash});});
}
bool BytesRead(std::uint64_t at,void* output,std::size_t size) {
    SIZE_T copied{};
    return boundary_graph::Pointer(at) && size<=4096
        && ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),output,size,&copied) && copied==size;
}
bool BytesWrite(std::uint64_t at,const void* input,std::size_t size) {
    SIZE_T copied{};
    return boundary_graph::Pointer(at) && WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),input,size,&copied) && copied==size;
}
world_runtime::Context NowContext() {
    auto read=[](std::uint64_t at,auto& value){return Read(static_cast<std::uintptr_t>(at),value);};
    return world_runtime::CaptureContext(read,gameBase);
}
// Signed settings belong to this fresh guest run only. Applying the preset
// uses the retail menu operation and never opens another script argument frame.
struct RulesMemory {
    const HostRules* rules;
    world_runtime::Context started;
    std::uint64_t ticket;
    const std::shared_ptr<const world_import::Target>& board;
    bool signedSettings{},verifyOnly{};
    bool Read(std::uint64_t rva,void* output,std::size_t size) {return BytesRead(gameBase+rva,output,size);}
    bool Write(std::uint64_t rva,const void* input,std::size_t size) {return !verifyOnly&&Owner()&&BytesWrite(gameBase+rva,input,size);}
    std::array<std::uint64_t,3> header{};
    bool ChoiceCount(std::uint32_t& count) {
        if(!BytesRead(gameBase+run_settings::ModifierChoicesRva,header.data(),sizeof(header)) || header[2]>MaxLocalChoices || header[2]>header[1] || !boundary_graph::Pointer(header[0]))return false;
        count=static_cast<std::uint32_t>(header[2]);
        return true;
    }
    bool ChoiceRead(std::uint32_t i,std::uint64_t& id,std::uint32_t& enabled) {
        const auto entry=header[0]+i*ChoiceStride;
        return BytesRead(entry,&id,sizeof(id)) && BytesRead(entry+8,&enabled,sizeof(enabled)) && id && enabled<=1;
    }
    bool ChoiceWrite(std::uint32_t i,std::uint32_t enabled) {return !verifyOnly&&Owner()&&BytesWrite(header[0]+i*ChoiceStride+8,&enabled,sizeof(enabled));}
    std::uintptr_t Manager() const {std::uintptr_t m{};return BytesRead(gameBase+0x4250bb0,&m,sizeof(m))?m:0;}
    bool SameTicketLocked() const {
        const auto live=activeRules.load();
        return ticket&&rules&&board&&joinRole.load()==Role::Join&&nj::shared.flow.Client()&&nj::shared.flow.Paired()&&
            nj::shared.flow.State()==nj::Stage::LoadingRun&&nj::shared.flow.Attempt()==ticket&&
            live&&(live.get()==rules||*live==*rules)&&nj::network.PendingBoard()==board;
    }
    std::uintptr_t Owner() const {
        if(!signedSettings)return 0;
        {std::lock_guard lock(nj::shared.mutex);if(!SameTicketLocked())return 0;}
        const auto current=NowContext();std::uint8_t resumed{1};
        if(!run_settings::Creating(current)||current.mode!=rules->mode||current.mode!=started.mode||
           current.seed!=started.seed||current.installedTemplate!=started.installedTemplate||
           current.installedStructure!=started.installedStructure||!BytesRead(gameBase+run_settings::ResumedRva,&resumed,sizeof(resumed))||resumed)return 0;
        using GetManager=std::uintptr_t(__fastcall*)(unsigned,unsigned);
        const auto manager=reinterpret_cast<GetManager>(gameBase+r16_difficulty::ManagerRva)(0,0);
        return boundary_graph::Pointer(manager)&&!(manager&7)&&manager==Manager()?manager:0;
    }
    bool ReadPreset(std::uintptr_t manager,std::int32_t& value) const {
        return BytesRead(manager+r16_difficulty::ActivePreset,&value,sizeof(value));
    }
    bool Preset(std::int32_t& value) const {const auto manager=Owner();return manager&&ReadPreset(manager,value);}
    bool ReplacePreset(std::uintptr_t manager,std::int32_t before,std::int32_t wanted) const {
        static_assert(sizeof(LONG)==sizeof(std::int32_t));
        auto* field=reinterpret_cast<volatile LONG*>(manager+r16_difficulty::ActivePreset);
        return InterlockedCompareExchange(field,static_cast<LONG>(wanted),static_cast<LONG>(before))==before;
    }
    void Notify(std::int32_t wanted) const {
        using Event=void(__fastcall*)(void*,const char*,std::int64_t,std::uintptr_t,std::uintptr_t,std::uint32_t);
        reinterpret_cast<Event>(gameBase+r16_difficulty::EventRva)(
            reinterpret_cast<void*>(gameBase+r16_difficulty::EventOwner),
            reinterpret_cast<const char*>(gameBase+r16_difficulty::EventName),wanted,0,0,0);
    }
    bool SetPreset(std::int32_t preset) {
        return !verifyOnly&&rules&&preset==rules->preset&&r16_difficulty::Commit(*this,preset);
    }
    bool ReplaceAxis(std::uintptr_t owner,std::size_t i,std::int32_t old,std::int32_t wanted) const {
        auto* field=reinterpret_cast<volatile LONG*>(owner+r16_difficulty::AxisOffsets[i]);
        return InterlockedCompareExchange(field,wanted,old)==old;
    }
    bool Axes(std::array<std::int32_t,5>& axes) {
        const auto m=Owner();
        if(!m)return false;
        for(std::size_t i=0;i<axes.size();++i)if(!BytesRead(m+r16_difficulty::AxisOffsets[i],&axes[i],sizeof(axes[i])))return false;
        return m==Owner();
    }
    bool SetAxes(const std::array<std::int32_t,5>& axes) {
        return !verifyOnly&&rules&&rules->preset==6&&axes==rules->axes&&r16_difficulty::CommitAxes(*this,axes);
    }
};
// rogue-set-prng-seed. run-gen--generate-run calls it first, so settings written here are in
// place before generation reads them. ss-rogue-run also calls it for a resumed run, so the
// resumed flag excludes those.
std::uint64_t* __fastcall SeedHook(std::uint64_t* out,std::uint64_t argc,const std::uint64_t* argv,void* context) {
    const auto original=originalSeed.load(std::memory_order_acquire);
    if(joinRole!=Role::Join||argc!=1||!argv)return original(out,argc,argv,context);
    std::shared_ptr<const HostRules> rules;
    std::shared_ptr<const world_import::Target> board;
    std::uint64_t ticket{};
    {
        std::lock_guard lock(nj::shared.mutex);
        if(nj::shared.flow.Client()&&nj::shared.flow.Paired()&&nj::shared.flow.State()==nj::Stage::LoadingRun){
            ticket=nj::shared.flow.Attempt();rules=activeRules.load();board=nj::network.PendingBoard();
        }
    }
    if(!ticket||!rules||!board)return original(out,argc,argv,context);
    const auto asked=static_cast<std::uint32_t>(argv[0]);
    const auto before=NowContext();std::uint8_t resumed{1};
    world_import::Settings host{};host.seed=rules->seed;bool fresh{};
    if(!Read(gameBase+run_settings::ResumedRva,resumed))return original(out,argc,argv,context);
    run_settings::Seed(run_settings::Role::Join,before,resumed!=0,host,asked,fresh);
    if(!fresh)return original(out,argc,argv,context);
    nj::lobby_difficulty::Values desired{};
    const bool signedSettings=nj::lobby_difficulty::FromHost(static_cast<int>(before.mode),rules.get(),&board->settings,desired);
    RulesMemory memory{rules.get(),before,ticket,board,signedSettings};
    auto finish=[&](const RulesOutcome& outcome){
        std::lock_guard lock(nj::shared.mutex);
        if(!memory.SameTicketLocked())return false;
        hooks.rules.Note(outcome);
        hooks.rules.lastSeedAsked.store(asked);
        hooks.rules.lastSeedUsed.store(outcome.Applied()?rules->seed:asked);
        if(outcome.Applied())hooks.rules.seedForced.fetch_add(1);
        else nj::shared.Fail(nj::Failure::Incompatible);
        return true;
    };
    const auto chosen=r16_difficulty::ChooseSeed(asked,*rules,before.mode,memory,finish);
    const std::uint64_t replacement=chosen.value;
    return original(out,argc,chosen.forced?&replacement:argv,context);
}
bool RemovalPinned() {
    return RangePinned(settings_pin::DictionarySet) && RangePinned(settings_pin::RemoveEntry) && RangePinned(settings_pin::EraseEntry)
        && RangePinned(settings_pin::ReleaseOldValue) && RangePinned(settings_pin::SortedStore);
}
struct NativeResult {std::uint8_t existed{};std::uint8_t padding[7]{};std::uint64_t process{};};
static_assert(sizeof(NativeResult)==16 && offsetof(NativeResult,process)==8);
using NativeSet=NativeResult*(__fastcall*)(void*,NativeResult*,std::uint64_t,const boundary_graph::Box*);
// A tag-0 box removes the key; any other tag stores it. Never grows here: removal
// only shrinks, and rollback only refills a slot removal freed.
bool SetField(std::uint64_t process,std::uint64_t key,const boundary_graph::Box& value,bool existed) {
    NativeResult result{};
    __try {
        const auto returned=reinterpret_cast<NativeSet>(gameBase+settings_pin::DictionarySet.rva)(reinterpret_cast<void*>(process),&result,key,&value);
        return returned==&result && (result.existed==1)==existed && result.process==process;
    } __except(NR_FREEZE_FILTER(170, EXCEPTION_EXECUTE_HANDLER)) {return false;}
}

world_import::BoardWork importWork;
bool ModifierPins() {
    return RangePinned(settings_pin::ModifierCreate) && RangePinned(settings_pin::ModifierResize)
        && RangePinned(settings_pin::ModifierSet);
}
// Mirrors the native darray-create 'self' branch. The engine owns both the
// returned collection and its name; the board carries only local references.
std::uint64_t CreatedModifierName() {
    using Create=std::uint64_t(__fastcall*)(std::uint32_t,bool,std::uint64_t,bool);
    const auto function=reinterpret_cast<Create>(gameBase+settings_pin::ModifierCreate.rva);
    __try {
        const auto process=function(static_cast<std::uint32_t>(boundary_graph::MaxModifiers),false,0,true);
        return process?*reinterpret_cast<const std::uint64_t*>(process+0xc0):0;
    } __except(NR_FREEZE_FILTER(171, EXCEPTION_EXECUTE_HANDLER)) {return 0;}
}
bool FillModifierArray(std::uint64_t process,std::span<const std::uint64_t> ids) {
    using Resize=std::uint64_t(__fastcall*)(std::uint64_t,int);
    using Set=void(__fastcall*)(std::uint64_t,int,const boundary_graph::Box*);
    const auto resize=reinterpret_cast<Resize>(gameBase+settings_pin::ModifierResize.rva);
    const auto set=reinterpret_cast<Set>(gameBase+settings_pin::ModifierSet.rva);
    __try {
        if(resize(process,static_cast<int>(ids.size()))!=process)return false;
        for(std::size_t i=0;i<ids.size();++i) {
            const boundary_graph::Box box{ids[i],0,7,0};
            set(process,static_cast<int>(i),&box);
        }
        return true;
    } __except(NR_FREEZE_FILTER(172, EXCEPTION_EXECUTE_HANDLER)) {return false;}
}
bool NewModifiers(std::span<const std::uint64_t> ids,std::uint64_t& name) {
    if(ids.empty() || ids.size()>boundary_graph::MaxModifiers || !ModifierPins())return false;
    name=CreatedModifierName();
    auto read=BytesRead;
    boundary_graph::Collection old{},now{};
    if(!name || boundary_graph::Resolve(read,gameBase,name,false,old)!=boundary_graph::Error::None
        || old.count || old.capacity<ids.size() || !FillModifierArray(old.process,ids)
        || boundary_graph::Resolve(read,gameBase,name,false,now)!=boundary_graph::Error::None
        || !world_import::BoardIdentity(old,now) || now.count!=ids.size())return false;
    for(std::size_t i=0;i<ids.size();++i) {
        boundary_graph::Box box{};
        if(!boundary_graph::Read(read,now.data+i*sizeof(box),box) || box.tag!=7 || box.payload!=ids[i])return false;
    }
    return boundary_graph::Stable(read,now,false);
}
