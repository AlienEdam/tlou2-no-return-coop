// Included inside assault_director::script after the stock state/track lookup.
namespace spawn_action {
namespace spawn=standalone::encounter_spawn;
using scaling_vm::Code;
struct Site {scaling_vm::Route route;Id group;};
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
inline std::atomic<bool> defenseStartInstalled{};
inline unsigned Instructions(const Site& site){return !site.group?7u:site.group==spawn::Boss?5u:12u;}
inline void Poll(Code& c,Id command,unsigned result){
    const auto retry=c.Pc();
    c.Event(command,result,{34});
    c.Op(U16,38,1);c.Op(Equal,38,result,38);
    const auto finished=c.JumpTo(IfNot,38);
    c.Call(Sid("wait-one-frame"),46,{});
    c.JumpTo(Branch,0,retry);c.Here(finished);
}
inline bool Build(const Site& site,const Lambda& fn,std::span<const Id> words,Program& out){
    if(Fingerprint(words)!=site.route.hash||fn.count!=Instructions(site))return false;
    auto& body=out.body;
    std::vector<Id> pool(words.begin()+fn.count,words.end());
    Code c{body,pool};
    if(!site.group){
        c.Event(encounter_scaling::Token,34);
        const auto solo=c.JumpTo(IfNot,34);
        Poll(c,encounter_scaling::HoldoutWait,35);
        c.Here(solo);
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
    // These stock actions have no branches. Keep the boss intro and the Defense transition intact.
    body.insert(body.end(),words.begin(),words.begin()+fn.count);
    out.fn=fn;out.fn.count=c.Pc();body.insert(body.end(),pool.begin(),pool.end());
    out.fn.code=reinterpret_cast<Id>(body.data());out.fn.symbols=out.fn.code+8*out.fn.count;
    out.fn.size=12+4*body.size();return true;
}
struct Installed {const Site* site;std::unique_ptr<Program> program;};
inline std::mutex lock;
inline std::vector<Installed> programs;
// Another manager check may need to identify our installed action after relocation.
inline bool OwnsReplacement(Id owner,Id bound,const Lambda& stock,Id stockHash){
    std::lock_guard guard(lock);
    for(const auto& entry:programs){
        const auto& fn=entry.program->fn;
        if(reinterpret_cast<Id>(&fn)==bound && entry.site->route.ownerId==owner && entry.site->route.hash==stockHash &&
           fn.extra==stock.extra && fn.name==stock.name && fn.reserved==stock.reserved)return true;
    }
    return false;
}
inline bool Ensure(Id schema,const Site& site){
    std::lock_guard guard(lock);Id owner{};
    Slot slot{};
    if(!mem::Read(schema,owner)||owner!=site.route.ownerId||!scaling_vm::LocateRule(schema,site.route,slot))return false;
    for(const auto& entry:programs)if(entry.site==&site&&slot.original==reinterpret_cast<Id>(&entry.program->fn))return true;
    Lambda fn{};Id tag{};
    if(!mem::Read(slot.original-8,tag)||tag!=Sid("script-lambda")||!mem::Read(slot.original,fn)||
       fn.kind!=Sid("function")||fn.marker!=0xdeadbeef1337f00dULL||
       fn.count!=Instructions(site)||fn.symbols!=fn.code+8*fn.count||
       fn.size!=12+4*(fn.count+(site.group&&site.group!=spawn::Boss?5u:2u)))return false;
    std::vector<Id> words((fn.size-12)/4);
    if(!mem::ReadBytes(fn.code,words.data(),8*words.size())||Fingerprint(words)!=site.route.hash)return false;
    for(const auto& entry:programs)if(entry.site==&site&&entry.program->fn.extra==fn.extra&&
        entry.program->fn.name==fn.name&&entry.program->fn.reserved==fn.reserved){
        slot.replacement=reinterpret_cast<Id>(&entry.program->fn);return Exchange(slot,false);
    }
    auto p=std::make_unique<Program>();
    if(!Build(site,fn,words,*p))return false;
    slot.replacement=reinterpret_cast<Id>(&p->fn);
    programs.push_back({&site,std::move(p)});return Exchange(slot,false);
}
inline void Resolve(Id schema,Id name){
    if(name==defenseStart.route.moduleId){
        bool installed=false;
        try{installed=Ensure(schema,defenseStart);}catch(const std::bad_alloc&){}
        defenseStartInstalled.store(installed);
    }
    for(const auto& site:sites)if(name==site.route.moduleId){
        try{Ensure(schema,site);}catch(const std::bad_alloc&){}
        return;
    }
}
}
