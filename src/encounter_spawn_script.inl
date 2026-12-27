// Included inside assault_director::script after the stock state/track lookup.
namespace spawn_action {
namespace spawn=standalone::encounter_spawn;
using scaling_vm::Code;
struct Site {scaling_vm::Route route;Id group;unsigned count{},literals{};};
constexpr Id ordinary=0xfa73530f5c10d075ULL, boss=0x0ae2de88cd0907bcULL;
constexpr Site sites[]{
    {{"ss-assault-manager","assault-setup-level","main",15,0,0,ordinary,{}},Sid("player-assault-spawn-points")},
    {{"ss-hard-assault-manager","setup","player",2,0,0,ordinary,{}},Sid("player-hard-assault-spawn-points")},
    {{"ss-survival-manager","survival-setup-level","main",23,0,0,ordinary,{}},Sid("player-spawn-points-survival")},
    {{"ss-siege-manager","siege-setup-level","main",14,0,0,ordinary,{}},Sid("player-siege-spawn-points")},
    {{"ss-capture-manager","capture-setup-level","main",7,0,0,ordinary,{}},Sid("player-spawn-points-capture")},
    {{"ss-prep-defense-manager","defense-setup-level","main",25,0,0,ordinary,{}},Sid("player-spawn-points-defense")},
    {{"ss-boss-manager","initial","main",11,0,0,boss,{}},spawn::Boss}
};
// The last preparation action only calls go(defense-wave-active, true).
// Keep it separate from the player marker and run it after both countdowns.
constexpr Site defenseStart{{"ss-prep-defense-manager","defense-preparation","main",17,0,0,0x9db30afab1f17cf5ULL,{}},0};
constexpr Site defenseTrack{{"ss-prep-defense-manager","defense-wave-active","defense-active-track",11,0,0,0x613467e11cde6644ULL,{}},0,556,57};
constexpr Site defenseSuccess{{"ss-prep-defense-manager","defense-complete-success","main",0,0,0,0x9f2a3398c898df04ULL,{}},0,16,3};
inline std::atomic<bool> defenseStartInstalled{};
inline unsigned Instructions(const Site& site){return site.count?site.count:!site.group?7u:site.group==spawn::Boss?5u:12u;}
struct Edit {unsigned pc;Id stock,replacement;};
// The buddy transaction can run before or after the director is resolved.
// Both variants keep the same original PCs and are immutable once published.
inline constexpr Edit buddyTrack[]{
    {7,0x30015,0x182d},{73,0x15,0x8b2d},{143,0x1c0015,0x1002f2d},{311,0x310015,0x100502d}
};
inline bool NormalizeTrack(std::span<Id> words,bool& suppressed){
    if(words.size()!=defenseTrack.count+defenseTrack.literals)return false;
    suppressed=words[buddyTrack[0].pc]==buddyTrack[0].replacement;
    for(auto e:buddyTrack){
        if(words[e.pc]!=(suppressed?e.replacement:e.stock))return false;
        words[e.pc]=e.stock;
    }
    return Fingerprint(words)==defenseTrack.route.hash;
}
inline constexpr unsigned HoldoutAlive=357; // alive < limit
inline void Track(Code c,bool suppressed){
    namespace es=encounter_scaling;
    if(suppressed)for(auto e:buddyTrack)c.body[e.pc]=e.replacement;
    // Capture the encounter once. The original loop back to PC 0 must not
    // acquire a new token if the manager is suspended across a room change.
    auto first=c.Redirect(0);
    c.Op(U16,33,1);c.Event(es::HoldoutScope,34,{33});
    c.body[554]=To(c.body[554],c.Pc());
    c.Resume(0,first);
    // Check before the ordinary decision and inside every normal/special
    // acknowledgment wait. A zero-actor return need not yield an acknowledgment.
    for(auto pc:{24u,388u,409u,430u,451u,472u,493u,514u,535u,549u}){
        const auto stock=c.Redirect(pc);
        auto unpaired=c.JumpTo(IfNot,34);
        c.Sym(35,Sid("ss-wave-manager-1"));
        c.Call(Sid("wave-manager-get-npc-alive-count"),36,{35},false);
        c.Event(es::HoldoutProgress,37,{34,36});
        auto pending=c.JumpTo(IfNot,37);
        // A pending finish yields and rereads the count at this same site.
        // Only a signed leave holds the track until the menu return clears.
        c.Op(U16,38,1);c.Op(Equal,38,37,38);
        const auto complete=c.JumpTo(If,38);
        const auto returning=c.Pc();
        c.Call(Sid("wait-one-frame"),46,{});
        c.Event(es::HoldoutProgress,38,{37});
        c.JumpTo(If,38,returning);
        c.JumpTo(Branch,0,pc);
        c.Here(complete);
        // Same failed-run check as Defense's all-waves-completed event.
        // Jump to its existing go(defense-complete-success,true) sequence.
        c.Field("get-boolean","run-failed-disabled-win",38);
        c.JumpTo(IfNot,38,65);
        c.JumpTo(Branch,0,returning);
        c.Here(pending);c.Here(unpaired);c.Resume(pc,stock);
    }
    // Stock asks for the next group only while fewer than r1 enemies are alive.
    // r1 is 4, or 7 while they are sent at the buddy. Zero keeps the stock limit.
    const auto limit=c.Redirect(HoldoutAlive);
    c.Event(es::HoldoutCap,36,{1});
    const auto keep=c.JumpTo(IfNot,36);
    c.Op(Move,1,36);
    c.Here(keep);c.Resume(HoldoutAlive,limit);
}
inline void Poll(Code& c,Id command,unsigned result){
    const auto retry=c.Pc();
    c.Event(command,result,{34});
    c.Op(U16,38,1);c.Op(Equal,38,result,38);
    const auto finished=c.JumpTo(IfNot,38);
    c.Call(Sid("wait-one-frame"),46,{});
    c.JumpTo(Branch,0,retry);c.Here(finished);
}
inline bool Build(const Site& site,const Lambda& fn,std::span<const Id> words,Program& out,bool suppressed=false){
    if(Fingerprint(words)!=site.route.hash||fn.count!=Instructions(site))return false;
    auto& body=out.body;
    std::vector<Id> pool(words.begin()+fn.count,words.end());
    Code c{body,pool};
    if(&site==&defenseTrack){
        body.assign(words.begin(),words.begin()+fn.count);
        Track(c,suppressed);
    }else if(&site==&defenseSuccess){
        c.Event(encounter_scaling::HoldoutSuccess,35);
    }else if(!site.group){
        c.Event(encounter_scaling::HoldoutScope,34);
        const auto solo=c.JumpTo(IfNot,34);
        Poll(c,encounter_scaling::HoldoutWait,35);
        // Settings leases can expire on different frames during setup.
        c.Event(encounter_scaling::HoldoutGoal,36,{34});
        const auto same=c.JumpTo(IfNot,36);
        c.SetField("set-int32","defense-target-kills-for-complete",36);
        c.Here(same);c.Here(solo);
    }else{
        const bool checkpoint=site.group==spawn::Boss;
        if(site.group==Sid("player-spawn-points-defense")){
            c.Field("get-int32","defense-target-kills-for-complete",32);
            // Setup runs once after stock has selected and adjusted its target.
            c.Event(encounter_scaling::HoldoutTarget,33,{32});
            const auto stockGoal=c.JumpTo(IfNot,33);
            c.SetField("set-int32","defense-target-kills-for-complete",33);
            c.Here(stockGoal);
        }
        if(checkpoint)c.Op(U16,30);else c.Field("get-symbol","player-spawn-point",30);
        c.Sym(31,site.group);
        c.Event(spawn::Begin,34,{31,30});const auto stock=c.JumpTo(IfNot,34);
        Poll(c,spawn::Anchor,35);const auto noAnchor=c.JumpTo(IfNot,35);
        Poll(c,spawn::Landing,36);const auto noLanding=c.JumpTo(IfNot,36);
        if(!checkpoint)c.SetField("set-symbol","player-spawn-point",35);
        c.Sym(39,Sid("player"));c.Call(Sid("player-teleport-to"),0,{39,36},false);
        if(!checkpoint)c.Op(Ret);
        c.Here(stock);c.Here(noAnchor);c.Here(noLanding);
    }
    // The track already contains its original branches. All other actions
    // are straight-line stock suffixes.
    if(&site!=&defenseTrack)body.insert(body.end(),words.begin(),words.begin()+fn.count);
    out.fn=fn;out.fn.count=c.Pc();body.insert(body.end(),pool.begin(),pool.end());
    out.fn.code=reinterpret_cast<Id>(body.data());out.fn.symbols=out.fn.code+8*out.fn.count;
    out.fn.size=12+4*body.size();return true;
}
struct Installed {
    const Site* site;
    std::unique_ptr<Program> program,noBuddy;
    Id Address(bool suppressed=false)const{return reinterpret_cast<Id>(&(suppressed?noBuddy:program)->fn);}
    bool Owns(Id bound)const{return bound==Address()||(noBuddy&&bound==Address(true));}
};
inline std::mutex lock;
inline std::vector<Installed> programs;
inline Id TrackVariant(Id bound,bool suppress){
    std::lock_guard guard(lock);
    for(const auto& entry:programs)if(entry.site==&defenseTrack&&entry.Owns(bound))return entry.Address(suppress);
    return 0;
}
// Another manager check may need to identify our installed action after relocation.
inline bool OwnsReplacement(Id owner,Id bound,const Lambda& stock,Id stockHash){
    std::lock_guard guard(lock);
    for(const auto& entry:programs){
        const auto& fn=entry.program->fn;
        if(entry.Owns(bound) && entry.site->route.ownerId==owner && entry.site->route.hash==stockHash &&
           fn.extra==stock.extra && fn.name==stock.name && fn.reserved==stock.reserved)return true;
    }
    return false;
}
inline bool Ensure(Id schema,const Site& site){
    std::lock_guard guard(lock);Id owner{};
    Slot slot{};
    if(!mem::Read(schema,owner)||owner!=site.route.ownerId||!scaling_vm::LocateRule(schema,site.route,slot))return false;
    for(const auto& entry:programs)if(entry.site==&site&&entry.Owns(slot.original))return true;
    Lambda fn{};Id tag{};
    if(!mem::Read(slot.original-8,tag)||tag!=Sid("script-lambda")||!mem::Read(slot.original,fn)||
       fn.kind!=Sid("function")||fn.marker!=0xdeadbeef1337f00dULL||
       fn.count!=Instructions(site)||fn.symbols!=fn.code+8*fn.count||
       fn.size!=12+4*(fn.count+(site.literals?site.literals:site.group&&site.group!=spawn::Boss?5u:2u)))return false;
    std::vector<Id> words((fn.size-12)/4);
    if(!mem::ReadBytes(fn.code,words.data(),8*words.size()))return false;
    bool suppressed=false;
    if(&site==&defenseTrack){
        if(!NormalizeTrack(words,suppressed))return false;
    }else if(Fingerprint(words)!=site.route.hash)return false;
    for(const auto& entry:programs)if(entry.site==&site&&entry.program->fn.extra==fn.extra&&
        entry.program->fn.name==fn.name&&entry.program->fn.reserved==fn.reserved){
        slot.replacement=entry.Address(suppressed);return Exchange(slot,false);
    }
    auto p=std::make_unique<Program>();
    if(!Build(site,fn,words,*p))return false;
    Installed entry{&site,std::move(p),{}};
    if(&site==&defenseTrack){
        entry.noBuddy=std::make_unique<Program>();
        if(!Build(site,fn,words,*entry.noBuddy,true))return false;
    }
    slot.replacement=entry.Address(suppressed);
    programs.push_back(std::move(entry));return Exchange(slot,false);
}
inline void Resolve(Id schema,Id name){
    if(name==defenseStart.route.moduleId){
        bool installed=false;
        try{installed=Ensure(schema,defenseTrack)&&Ensure(schema,defenseSuccess)&&Ensure(schema,defenseStart);}catch(const std::bad_alloc&){}
        defenseStartInstalled.store(installed);
    }
    for(const auto& site:sites)if(name==site.route.moduleId){
        try{Ensure(schema,site);}catch(const std::bad_alloc&){}
        return;
    }
}
}
