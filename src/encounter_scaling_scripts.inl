// Runtime overlays for the retail Hunted and boss state actions. Only the
// enumerated action is changed. Other actions sharing its lambda keep the original.
namespace scaling_vm {
#include "theater_script.inl"
enum class Edit { Clock,Spawn,Full,Health,Garage,PhaseMain,Attached,Listener,Thresholds,Released,Split,
                  Received,Entered,Restored,Detached,Attacked,Inactive,Reset,FirstArrivals,SecondArrivals,ArcadeThreshold,ArcadeTrigger,ArcadeMembers,ArcadeTimer,Preparation,BagOpen,BagClose,PrepEnd,LiveMenu,
    CourtOpening,CourtWait,CourtMembers,CourtPhase,CourtSet,Rifle,CombatPoll,SearchDeath,SearchTension,MolotovWait,Molotov,RevolverWait,Revolver,Handover,CourtRequest,MainBar,DetachedBar,RatResults,AwaitRun,EnterHub,Progress};
struct Route {
    const char* manager;const char* state;const char* track;unsigned index,kind;Id event,hash;
    Edit edit;std::array<unsigned,2> strings{};
    Id moduleId{Sid(manager)},ownerId{moduleId==Sid("ss-bloater-king")?Sid("ss-bloater-king-proto"):moduleId};
};
constexpr Route routes[]{
    {"ss-survival-manager","survival-wave-active","survival-loop",12,0,0,0x5443a92befdaf625,Edit::Clock,{48,49}},
    {"ss-survival-manager","survival-wave-active","spawn-enemies",1,0,0,0xefa340ae1b5e9bf9,Edit::Spawn,{18}},
    {"ss-survival-manager","survival-wave-active","main",4,3,0,0x149f84595e2d5e08,Edit::Full,{}},
    {"ss-encounter-manager","respite","main",0,0,0,0xb7841902e8c6c5eb,Edit::Reset,{}},
    {"ss-encounter-manager","encounter-reset","main",0,0,0,0x61c51a29987d988b,Edit::Reset,{3}},
    {"ss-archer-brute-fight","setup","boss-setup",4,0,0,0x7d8ab6462a8c9516,Edit::Health},
    {"ss-archer-brute-fight","setup","boss-setup",9,0,0,0xf6a0fc3a66f60d77,Edit::Health},
    {"ss-super-slaver-fight","setup","main",3,0,0,0xf393e61fa3b1dcb9,Edit::Health},
    {"ss-theater-infected-fight","initial","main",5,0,0,0xb1c6c76e1442b482,Edit::Health},
    {"ss-t2r-flo-arcade-bloater-fight","spawn-infected","main",5,0,0,0x948fd3f3db4ccfba,Edit::Health},
    {"ss-t2r-med-ratking-fight-lower-phase","pre-split","main",2,0,0,0x63a3455703805bed,Edit::PhaseMain},
    {"ss-bloater-king","setup","main",3,0,0,0x3532cc8c6aa26708,Edit::Garage},
    {"ss-t2r-med-ratking-split","setup-split","main",9,0,0,0xcf2121cba0c10d07,Edit::Attached},
    {"ss-t2r-med-ratking-split","wait-for-split","main",10,0,0,0x223830a92fbcecfa,Edit::Detached},
    {"ss-t2r-med-ratking-split","setup-split","main",0,3,0,0x8c9781df825284ec,Edit::Split},
    {"ss-t2r-med-ratking-split","damage-split-active","check-cleanup",0,0,0,0x25cc419abe4c87e8,Edit::Health},
    {"ss-t2r-med-ratking-split","damage-split-active","main",0,2,Sid("npc-attacked"),0x75e39fbeb1bc3a7a,Edit::Attacked},
    {"ss-t2r-med-ratking-split","damage-split-inactive","main",0,0,0,0x1ffabf37cb38857c,Edit::Inactive},
    {"ss-survival-manager","survival-preparation","main",5,0,0,0xbc2bb9e0917a3f85,Edit::Preparation},
    {"ss-survival-manager","--all--","main",0,2,Sid("backpack-opened"),0xbb70dc5f9a54e531,Edit::BagOpen},
    {"ss-survival-manager","--all--","main",0,2,Sid("backpack-closed"),0xa1356fb5dc995588,Edit::BagClose},
    {"ss-survival-manager","--all--","main",1,2,Sid("backpack-closed"),0x1e0d25d726330b7c,Edit::BagClose},
    {"ss-survival-manager","survival-preparation","main",6,0,0,0xa4e6c5523f88198f,Edit::PrepEnd},
    {"ss-encounter-manager","--script--","main",0,3,0,0x1f9a9fb03a06174d,Edit::LiveMenu,{8}},
    {"ss-theater-infected-fight","threshold","first",3,0,0,0xf624b1524c26b000,Edit::FirstArrivals},
    {"ss-theater-infected-fight","threshold","second",2,0,0,0xb2967fb8db75757e,Edit::SecondArrivals},
    {"ss-t2r-flo-arcade-bloater-fight-reinforcements","wait-reinforce","main",0,0,0,0xcc895b0024836ab3,Edit::ArcadeThreshold},
    {"ss-t2r-flo-arcade-bloater-fight-reinforcements","wait-reinforce","main",0,3,0,0xeabfc8917c5567fd,Edit::ArcadeTrigger},
    {"ss-t2r-flo-arcade-bloater-fight-reinforcements","spawn-reinforcements","main",1,0,0,0x7500c461747edee5,Edit::ArcadeMembers},
    {"ss-t2r-flo-arcade-bloater-fight-reinforcements","spawn-reinforcements","main",3,0,0,0xa4a05841e6c493fc,Edit::ArcadeTimer},
    {"ss-bloater-king-infected-waves","wait-for-boss-spawn","main",0,0,0,0xe64ab1305fd23398,Edit::CourtOpening},
    {"ss-bloater-king-infected-waves","wait-for-spawn","wave-requested",0,0,0,0x95d63809d8b506d2,Edit::CourtWait},
    {"ss-bloater-king-infected-waves","spawn-wave","main",0,0,0,0x578e8dd3c318551c,Edit::CourtMembers},
    {"ss-bloater-king","--script--","main",2,3,0,0x20c87fac062af8ab,Edit::CourtPhase},
    {"ss-bloater-king","setup","main",4,0,0,0x4c4d9eb51741010f,Edit::CourtSet},
    {"ss-archer-brute-fight","wait-for-combat","npc-scar-rifle-1",0,0,0,0xe5a60d3015ed99aa,Edit::Rifle},
    {"ss-archer-brute-fight","wait-for-combat","main",0,3,0,0x142c8779286b4e40,Edit::CombatPoll},
    {"ss-archer-brute-fight","wait-for-combat","main",0,2,Sid("npc-died"),0xd05945a9153a00fd,Edit::SearchDeath},
    {"ss-archer-brute-fight","wait-for-combat","main",0,2,Sid("tension-changed"),0x799411baaa8b8fe8,Edit::SearchTension},
    {"ss-archer-brute-fight","combat","npc-scar-pistol-molotov-1",0,0,0,0xc4cab9521bd94c85,Edit::MolotovWait},
    {"ss-archer-brute-fight","combat","npc-scar-pistol-molotov-1",1,0,0,0xd901cc0f78bf53f4,Edit::Molotov},
    {"ss-archer-brute-fight","combat","npc-scar-revolver-1",0,0,0,0xf397a0fea14df7ab,Edit::RevolverWait},
    {"ss-archer-brute-fight","combat","npc-scar-revolver-1",1,0,0,0xb1e93859ba846f6f,Edit::Revolver},
    {"ss-t2r-med-ratking-split","wait-for-split","main",6,0,0,0x52c8e3cece533110,Edit::Handover},
    {"ss-bloater-king","--script--","main",1,3,0,0x8a3e820115ce367d,Edit::CourtRequest},
    {"ss-t2r-med-ratking-fight-lower-phase","post-split","main",0,3,0,0xf1b242c575389735,Edit::MainBar},
    {"ss-t2r-med-ratking-fight-lower-phase","post-split","main",1,3,0,0x74deff407898ecc6,Edit::DetachedBar},
    {"ss-t2r-med-ratking-fight-lower-phase","--all--","main",0,3,0,0x696abe95f4cc5e0c,Edit::RatResults},
    {"ss-t2r-med-ratking-split","setup-split","main",22,0,0,0x1ce746a477d15363,Edit::Listener},
    {"ss-t2r-med-ratking-split","setup-split","main",30,0,0,0xcdf500db507878f8,Edit::Released},
    {"ss-t2r-med-ratking-fight-lower-phase","pre-split","main",0,2,Sid("enable-split"),0xe6c342acf2ef785b,Edit::Received},
    {"ss-t2r-med-ratking-split","wait-for-split","main",0,0,0,0x646837b34b735ade,Edit::Entered},
    {"ss-t2r-med-ratking-split","wait-for-split","main",3,0,0,0x14f376bbefc74dd3,Edit::Restored},
    {"ss-bloater-king","setup","main",6,0,0,0x44419bc035e81ae4,Edit::Thresholds},
    {"ss-bloater-king","phase-one","main",0,0,0,0x4d4c71cc0df6f476,Edit::Released},
    {"ss-bloater-king","phase-two","main",0,0,0,0x86efbda662ddbb69,Edit::Entered},
    {"ss-bloater-king","phase-three","main",0,0,0,0x9a584d23eedcebc9,Edit::Entered},
    {"ss-encounter-manager","load-run","main",5,0,0,0x33ccb82c27bca70c,Edit::Progress},
    {"ss-encounter-manager","respite","main",1,0,0,0x5953435828dcd835,Edit::Progress},
    {"ss-encounter-manager","encounter-success","main",8,0,0,0x1cb99a60d15fbeab,Edit::Progress},
    {"ss-encounter-manager","generate-run","main",6,0,0,0xb1441279e602248b,Edit::AwaitRun},
    {"ss-encounter-manager","generate-run","main",0,3,0,0xf1f2fbbddd82b878,Edit::EnterHub,{5}}
};
// A busy publication is neither a multiplier nor a setter refusal.
// Re-enter at the observation, before any write or stock side effect.
inline void AwaitBoss(Code c,unsigned at,unsigned result){
    c.Sym(43,theater::Pending);c.Op(Equal,43,result,43);
    auto decided=c.JumpTo(IfNot,43);
    c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,at);
    c.Here(decided);
}
#include "boss_phase_script.inl"
#include "arcade_script.inl"
#include "boss_schedule_script.inl"
#include "hunted_script.inl"
inline void Hunted(Code c,Edit edit){
    if(edit==Edit::Clock){
        auto stock=c.Redirect(203);
        c.Event(es::Rate,32);c.Float(33,1);c.Op(34,33,32,33);
        // With fractional pacing the spawn track owns only reinforcement ticks.
        // The survival loop always advances the stock one-second encounter clock.
        c.JumpTo(IfNot,33,290);c.Resume(203,stock);
        stock=c.Redirect(410);c.Event(es::Cap,0,{0});c.Resume(410,stock);
        c.body[414]=Ins(33,0,0,1); // cap <= alive, including after a disconnect
        return;
    }
    if(edit==Edit::Full){
        c.Redirect(10);c.Event(es::Cap,1,{1});c.Op(31,0,0,1);c.JumpTo(Branch,0,11);
        return;
    }
    auto stock=c.Redirect(17);
    // Keep the inputs from the comparison that actually admitted this track.
    c.Op(Move,40,0);c.Op(Move,41,1);c.Event(es::CapFactor,30);
    c.Event(es::Cap,1,{1,30,40});c.Op(Move,42,1);c.body.push_back(stock); // below cap in r0
    c.Event(es::RecheckCap,33,{0});auto keepPause=c.JumpTo(IfNot,33);
    c.Field("get-boolean","survival-hit-max-enemies?",33);auto clearAlready=c.JumpTo(IfNot,33);
    c.Op(U16,33);c.SetField("set-boolean","survival-hit-max-enemies?",33);
    c.Here(clearAlready);c.Here(keepPause);
    c.Event(es::Rate,32);c.Float(33,1);c.Op(34,33,32,33);c.JumpTo(If,33,18);
    c.Field("get-int32","survival-time-countdown",35);
    c.Op(U16,43);c.Call(Sid("get-current-time"),34,{43});
    c.Field("get-boolean","survival-wave-active?",36);c.Op(54,36,36,0);
    c.Event(es::Tick,33,{34,35,36});c.JumpTo(IfNot,33,18);
    c.Field("get-int32","survival-time-to-next-spawn-start",37);c.Op(U16,38);
    c.Op(30,38,37,38);c.JumpTo(IfNot,38,18);
    c.Field("get-int32","survival-time-to-next-spawn",36);c.Op(60,36,36,1);
    c.SetField("set-int32","survival-time-to-next-spawn",36);
    c.Op(26,39,36);c.Op(8,39,39,32);c.Call(Sid("hud-survival-update-spawn-countdown"),46,{39},false);
    c.Op(U16,38);c.Op(30,38,36,38);c.JumpTo(If,38,18);
    c.Op(U16,36,1);c.SetField("set-boolean","survival-spawn-next-enemy?",36);
    c.SetField("set-int32","survival-time-to-next-spawn",37);
    c.Op(26,39,37);c.Op(8,39,39,32);c.Call(Sid("hud-survival-set-spawn-countdown"),46,{39,39},false);
    c.JumpTo(Branch,0,18);
    stock=c.Redirect(104); // wave-manager-spawn-next-wave!, after the stock wait loop
    c.Event(es::Admit,46,{41,40,42,30});
    const auto skip=c.JumpTo(IfNot,46);
    // Same read-only wave-manager query and argument as this pinned track.
    c.Op(Symbol,44,4);c.Call(Sid("wave-manager-get-npc-alive-count"),45,{44},false);
    c.Event(es::Admit,46,{41,45,46});
    c.Here(skip);c.Resume(104,stock);
}
inline Id BossRoute(Id manager){
    return boss_rooms::SetupRoute(manager);
}
// Both pinned setters end in five moves, the original setter and a return.
// Observe the actual target and difficulty-adjusted pair before the first move.
inline bool SetupBoss(Code c,unsigned count,Id route,unsigned index=0){
    const bool duo=route==boss_rooms::Duo,garage=route==boss_rooms::Court;
    const Id target=duo?boss_rooms::duo[index==9].source:boss_setup::Target(route);
    if(count<8||c.pool.size()<2||c.pool[0]!=Sid("set-health-parameters")||
       c.body[0]!=Ins(Lookup)||c.body[count-2]!=Ins(FastCall,0,0,5))return false;
    if(duo){
        if((index!=4&&index!=9)||c.pool.size()<3||c.pool[1]!=Sid("get-symbol")||
           c.pool[2]!=Sid(index==9?"brute":"archer"))return false;
    }else if(c.pool[1]!=(garage?Sid("self"):target)||c.body[1]!=Ins(Symbol,1,1))return false;
    for(unsigned i=0;i<5;++i)if(c.body[count-7+i]!=Ins(Move,49+i,1+i))return false;
    auto stock=c.Redirect(count-7);
    if(duo){
        c.Sym(36,target);c.Op(Equal,36,36,1);
        const auto match=c.JumpTo(If,36);
        c.body.push_back(stock);
        for(unsigned pc=count-6;pc<count;++pc)c.body.push_back(c.body[pc]);
        c.Here(match);
    }
    const auto again=c.Pc();
    c.Mode(30);c.Sym(32,route);
    if(garage)c.Sym(36,target);
    const unsigned actor=garage?36:1;
    c.Call(Sid("npc-alive?"),33,{actor});
    if(garage){
        // Only A15 selects the factor. A16 validates both computed operands
        // and the named life before admitting the original setter on self.
        c.Op(U16,37,static_cast<unsigned>(boss_phase::Step::Main));
        c.Event(boss_phase::Command,31,{32,37,30,4,5,33});
    }else c.Event(boss_setup::Setup,31,{32,30,actor,4,5,33});
    AwaitBoss(c,again,31);
    auto duplicate=c.JumpTo(IfNot,31);
    // Garage already scaled total-health before deriving both phase thresholds.
    if(!garage){c.Op(3,4,4,31);c.Op(3,5,5,31);}
    c.Resume(count-7,stock);
    c.Here(duplicate);c.Op(U16,0);c.Op(Ret);
    const auto ret=c.Redirect(count-1);
    c.Call(Sid("get-object-max-health"),34,{1});c.Call(Sid("get-object-health"),35,{1});
    if(garage){
        const auto confirm=c.Pc();
        c.Op(U16,37,static_cast<unsigned>(boss_phase::Step::MainRead));
        c.Event(boss_phase::Command,46,{32,37,4,5,34,35});
        AwaitBoss(c,confirm,46);
    }
    // A busy publisher retries only this report, never the setter,
    // native health reads, phase confirmation or the multiplier.
    const auto publish=c.Pc();
    c.Event(boss_setup::Readback,46,{32,actor,4,5,34,35});
    AwaitBoss(c,publish,46);
    c.body.push_back(ret);
    return true;
}
inline void Boss(Code c,const Route& route,unsigned count){
    const auto edit=route.edit;
    using Step=es::RatStep;
    const bool rat=route.moduleId==Sid("ss-t2r-med-ratking-split");
    const auto step=edit==Edit::Detached?Step::Detached:edit==Edit::Attacked?Step::Damage:Step::MainDamage;
    auto factor=[&]{
        const auto again=c.Pc();c.Mode(30);
        if(rat){c.Op(U16,37,static_cast<unsigned>(step));c.Event(es::Boss,31,{30,37});}
        else c.Event(es::Boss,31,{30});
        AwaitBoss(c,again,31);
    };
    auto health=[&](unsigned pc,std::initializer_list<unsigned> regs,bool fp){
        auto stock=c.Redirect(pc);factor();if(fp)c.Op(26,31,31);
        for(auto reg:regs)c.Op(fp?7:3,reg,reg,31);
        c.Resume(pc,stock);
    };
    switch(edit){
    case Edit::Reset:{
        auto stock=c.Redirect(count-1);const auto again=c.Pc();
        c.Event(es::ResetBoss,46);AwaitBoss(c,again,46);c.body.push_back(stock);break;
    }
    case Edit::Health:health(count-7,{4,5},false);break;
    case Edit::Attacked:health(5,{1},true);health(17,{1},true);break;
    case Edit::Inactive:health(5,{1},true);health(12,{1},true);health(23,{7},true);break;
    case Edit::Detached:{
        auto stock=c.Redirect(count-1);const auto again=c.Pc();factor();c.Op(U16,32,1);c.Op(30,32,31,32);
        std::vector<unsigned> skip{c.JumpTo(IfNot,32)};
        c.Sym(33,Sid("npc-superstalker-2"));
        c.Call(Sid("npc-alive?"),32,{33});skip.push_back(c.JumpTo(IfNot,32));
        c.Call(Sid("get-object-max-health"),34,{33});c.Call(Sid("get-object-health"),35,{33});
        c.Op(U16,36,1);c.Event(es::Secondary,32,{36,34,35,31});AwaitBoss(c,again,32);skip.push_back(c.JumpTo(IfNot,32));
        // Scale the original floating health before converting to the native
        // integral HP arguments. A wounded secondary retains its health fraction.
        c.Op(26,31,31);c.Op(7,34,34,31);c.Op(7,35,35,31);
        c.Op(25,34,34);c.Op(25,35,35);c.Op(U16,32,1);c.Op(32,36,35,32);
        auto positive=c.JumpTo(IfNot,36);c.Op(U16,35,1);c.Here(positive);
        c.Float(32,0);c.Call(Sid("set-health-parameters"),46,{33,32,32,34,35});
        for(auto j:skip)c.Here(j);c.body.push_back(stock);break;
    }
    default:break;
    }
}
inline Id RuleHash(const Route& r,const Lambda& fn,std::vector<Id>& words){
    for(auto i:r.strings)if(i){
        if(fn.count+i>=words.size())return 0;
        words[fn.count+i]=0;
    }
    return Fingerprint(words);
}
inline bool ExtendRules(const Route& route,Lambda fn,std::vector<Id> words,Program& out,Id& observed,Id schema=0){
    if(fn.count>=words.size())return false;
    std::vector<Id> symbols(words.begin()+fn.count,words.end());
    observed=RuleHash(route,fn,words);
    if(observed!=route.hash)return false;
    words.resize(fn.count);out.body=std::move(words);
    Code c{out.body,symbols};
    if(route.edit<=Edit::Full)Hunted(c,route.edit);
    else if(route.edit==Edit::CourtSet){
        if(!SetupBoss(c,fn.count,boss_rooms::Court))return false;
    }else if(route.edit==Edit::CourtPhase||(route.edit>=Edit::Garage&&route.edit<=Edit::Restored))
        PhaseScript(c,route,fn.count);
    else if(route.edit==Edit::LiveMenu)PauseMenu(c);
    else if(route.edit==Edit::AwaitRun){
        // Stock already waits here for the vendor script, with a run of its own that
        // the other hideout scripts can read. Wait on for the host's run, then make
        // the run again with the stock calls, before anyone is told about it.
        const auto stock=c.Redirect(9);const auto again=c.Pc();
        c.Op(U16,45,0);c.Event(es::AwaitRun,46,{45});AwaitBoss(c,again,46);
        const auto keep=c.JumpTo(IfNot,46);
        c.Call(Sid("run-gen--reset-run-svars"),46,{},false);
        c.Call(Sid("run-gen--has-custom-run?"),40,{},false);
        const auto rolled=c.JumpTo(IfNot,40);
        c.Field("get-symbol","darray-run-structure",41);
        c.Call(Sid("run-gen--generate-curated-run"),46,{41},false);
        const auto made=c.JumpTo(Branch,0);
        c.Here(rolled);
        c.Call(Sid("run-gen--roll-template"),40,{},false);c.SetField("set-symbol","template",40);
        c.Sym(40,Sid("collectible-rogue-test-note"));c.Call(Sid("remove-treasure"),46,{40});
        c.Field("get-symbol","darray-run-structure",41);c.Field("get-symbol","template",42);
        c.Call(Sid("run-gen--generate-run"),46,{41,42},false);
        c.Field("get-symbol","template",42);c.Call(Sid("template--get-run-length"),40,{42},false);
        c.SetField("set-int32","run-length",40);
        c.Here(made);
        c.Field("get-symbol","template",42);c.Field("get-symbol","darray-run-structure",41);
        c.Call(Sid("rogue-set-run-info"),46,{42,41});
        c.Here(keep);c.body.push_back(stock);
    }
    else if(route.edit==Edit::EnterHub){
        // Checked every frame. The player may already stand in the hideout.
        const auto stock=c.Redirect(7);
        c.Op(U16,45,1);c.Event(es::AwaitRun,46,{45});
        const auto ready=c.JumpTo(IfNot,46);c.JumpTo(Branch,0,33);
        c.Here(ready);c.Resume(7,stock);
    }
    else if(route.edit==Edit::Progress){
        // Read only, before the first stock instruction. No register is live yet.
        const auto stock=c.Redirect(0);
        c.Op(U16,40,route.index==5?0:route.index==1?1:2);
        unsigned to=41;
        for(const auto name:{"encounter-depth","completed-encounters","encounter-index"}){
            c.Sym(46,Sid(name));c.Call(Sid("get-svar"),to++,{46},false);
        }
        c.Call(Sid("rogue-get-is-resumed-run"),44,{});
        c.Event(es::Progress,46,{40,41,42,43,44});c.Resume(0,stock);
    }
    else if(route.edit>=Edit::CourtOpening)ScriptBoss(c,route.edit);
    else if(route.edit>=Edit::Preparation)Preparation(c,route.edit);
    else if(route.moduleId==boss_rooms::Reinforcements){
        if(!ArcadeScript(c,route.edit))return false;
    }else if(route.edit==Edit::FirstArrivals||route.edit==Edit::SecondArrivals){
        std::vector<Id> producer;
        if(!Producer(schema,producer)||!Arrivals(c,route.edit==Edit::FirstArrivals?1u:2u,producer))return false;
    }else if(const auto sub=BossRoute(route.moduleId);sub&&route.edit==Edit::Health&&sub!=boss_rooms::Rat){
        if(!SetupBoss(c,fn.count,sub,route.index))return false;
    }else{
        Boss(c,route,fn.count);
        if(route.edit==Edit::Attacked||route.edit==Edit::Inactive)ScriptBoss(c,route.edit);
    }
    fn.count=c.Pc();out.body.insert(out.body.end(),symbols.begin(),symbols.end());
    fn.code=reinterpret_cast<Id>(out.body.data());fn.symbols=fn.code+8ULL*fn.count;
    fn.size=12+4ULL*out.body.size();out.fn=fn;return true;
}
inline bool LocateRule(Id schema,const Route& r,Slot& slot,unsigned* trackCount=nullptr){
    const bool arrivals=r.edit==Edit::FirstArrivals||r.edit==Edit::SecondArrivals;
    const Id stateId=arrivals?TheaterState:Sid(r.state);
    const Id trackId=arrivals?TheaterTracks[r.edit==Edit::FirstArrivals?0:1]:Sid(r.track);
    if(trackCount)*trackCount=0;
    Id states{};std::uint16_t n{};
    if(!mem::Read(schema+40,states)||!states||!mem::Read(schema+48,n)||n>256)return false;
    for(unsigned i=0;i<n;++i){
        std::array<Id,3> state{};if(!mem::Read(states+24*i,state)||state[1]>256)return false;
        if(state[0]!=stateId)continue;
        for(unsigned j=0;j<state[1];++j){
            Id block=state[2]+80*j,event{},tracks{};unsigned kind{};std::uint16_t size{};
            if(!mem::Read(block,kind)||!mem::Read(block+8,event)||!mem::Read(block+34,size)||size>128||!mem::Read(block+40,tracks))return false;
            if(kind!=r.kind||event!=r.event)continue;
            if(trackCount)*trackCount+=size;
            for(unsigned k=0;k<size;++k){
                Id row=tracks+24*k,name{},actions{};std::uint16_t len{};
                if(!mem::Read(row,name)||!mem::Read(row+10,len)||!mem::Read(row+16,actions))return false;
                if(name!=trackId||len<=r.index)continue;
                if(slot.address||!actions)return false;
                slot.address=actions+16*r.index;
                if(!mem::Read(slot.address,slot.original)||!slot.original)return false;
            }
        }
    }
    return slot.address!=0;
}
struct RuleSlot {const Route* route{};Slot slot{};};
struct RuleRegistry {
    Id schema{},checked{};bool ready{};
    std::vector<RuleSlot> slots;
    es::RuleFailure failure{};
};
inline std::mutex rulesLock;
inline std::array<RuleRegistry,std::size(routes)> registries{};
struct RuleProgram : Program {
    const Route* rule{};
    Id ImageHash()const{
        // Only the VM layout and the emitted instructions/symbols form the installed action.
        const std::array<Id,7> image{fn.code,fn.symbols,fn.kind,fn.size,fn.marker,fn.count,Fingerprint(body)};
        return Fingerprint(image);
    }
};
inline std::vector<std::unique_ptr<RuleProgram>> rulePrograms;
inline bool EnsureRules(Id schema,Id name){
    const auto first=std::find_if(std::begin(routes),std::end(routes),[&](const auto& r){return r.moduleId==name||r.ownerId==name;});
    if(first==std::end(routes))return true;
    const unsigned index=static_cast<unsigned>(first-std::begin(routes));
    const unsigned bit=first->edit<=Edit::Full?es::HuntedRule:first->edit==Edit::Reset?es::ResetRule:
        first->moduleId==boss_rooms::CourtWaves?1u<<30:(1u<<(index+3));
    std::lock_guard g(rulesLock);
    auto& previous=registries[index];
    const Id now=GetTickCount64();
    if(previous.schema==schema&&now>=previous.checked&&now-previous.checked<250){
        bool same=true;
        for(const auto& tracked:previous.slots){
            Id target{};const auto& s=tracked.slot;
            if(!mem::Read(s.address,target)||target!=(previous.ready?s.replacement:s.original)){same=false;break;}
        }
        if(same)return previous.ready;
    }
    const auto sub=BossRoute(name);
    if(sub)++boss_setup::Route(sub).resolved;
    RuleRegistry next{};next.schema=schema;next.checked=now;
    auto fail=[&](const Route& r,const char* reason,Id observed=0,Id expected=0){
        es::RuleFailure issue{r.manager,r.state,r.track,r.index,reason,expected?expected:r.hash,observed};
        if(previous.schema!=schema||previous.failure!=issue){
            std::lock_guard note(es::failuresLock);
            if(!es::firstFailure.manager)es::firstFailure=issue;
            es::lastFailure=issue;++es::overlayRefusals;
        }
        if(boss_rooms::Uses(sub,boss_rooms::Arrivals::Repeat))theater::installed=false;
        if(name==boss_rooms::Reinforcements)arcade::installed=false;
        if(sub)++boss_setup::Route(sub).refused;
        next.failure=issue;previous=std::move(next);es::blockedManagers.fetch_or(bit);
        return false;
    };
    Id owner{};
    if(!mem::Read(schema,owner)||owner!=first->ownerId)return fail(*first,"manager owner",owner);
    const Route* inspecting=first;
    auto prepare=[&](const Route& r){
        inspecting=&r;
        Slot slot{};
        unsigned trackCount{};
        if(!LocateRule(schema,r,slot,&trackCount))return fail(r,"action lookup");
        auto& tracked=next.slots.emplace_back(RuleSlot{&r,slot});
        auto& s=tracked.slot;
        // A partially reloaded manager may still own several of our original replacements.
        auto own=std::find_if(rulePrograms.begin(),rulePrograms.end(),[&](const auto& p){
            return p->rule==&r&&reinterpret_cast<Id>(&p->fn)==s.original;
        });
        if(own!=rulePrograms.end()){
            const auto& program=**own;
            const Id observed=program.ImageHash();
            if(observed!=program.fingerprint)return fail(r,"installed action fingerprint",observed,program.fingerprint);
            s.replacement=s.original;
        }else{
            Lambda fn{};
            if(!mem::Read(s.original,fn)||fn.kind!=Sid("function")||fn.marker!=0xdeadbeef1337f00dULL||
               !fn.count||fn.count>2048||fn.symbols!=fn.code+8ULL*fn.count||fn.size<12+4ULL*fn.count||
               fn.size>12+4ULL*(fn.count+245)||fn.size%4)return fail(r,"lambda layout");
            std::vector<Id> words((fn.size-12)/4);
            if(!mem::ReadBytes(fn.code,words.data(),words.size()*8))return fail(r,"action unreadable");
            auto p=std::make_unique<RuleProgram>();Id observed{};
            if(!ExtendRules(r,fn,std::move(words),*p,observed,schema))return fail(r,"action fingerprint",observed);
            p->rule=&r;p->fingerprint=p->ImageHash();
            auto same=std::find_if(rulePrograms.begin(),rulePrograms.end(),[&](const auto& other){
                return other->rule==&r&&other->body==p->body&&
                    other->fn.extra==p->fn.extra&&other->fn.name==p->fn.name&&other->fn.count==p->fn.count&&
                    other->ImageHash()==other->fingerprint;
            });
            if(same==rulePrograms.end()){s.replacement=reinterpret_cast<Id>(&p->fn);rulePrograms.push_back(std::move(p));}
            else s.replacement=reinterpret_cast<Id>(&(*same)->fn);
        }
        // The retail wave enters four tracks. An extra track could drive its own reinforcement clock.
        constexpr unsigned retailEntryTracks=4;
        if(r.edit==Edit::Clock&&trackCount!=retailEntryTracks)
            return fail(r,"entry track count",trackCount,retailEntryTracks);
        return true;
    };
    try{
        for(const auto& r:routes)if(r.ownerId==owner&&!prepare(r))return false;
        for(unsigned i=0;i<next.slots.size();++i){
            auto& s=next.slots[i].slot;
            if(s.original==s.replacement||Exchange(s,false))continue;
            for(unsigned j=i;j>0;--j){
                auto& placed=next.slots[j-1].slot;
                if(placed.original!=placed.replacement)Exchange(placed,true);
            }
            return fail(*next.slots[i].route,"action slot changed");
        }
    }catch(...){return fail(*inspecting,"action verification exception");}
    if(boss_rooms::Uses(sub,boss_rooms::Arrivals::Repeat))theater::installed=true;
    if(name==boss_rooms::Reinforcements)arcade::installed=true;
    if(sub)++boss_setup::Route(sub).installed;
    next.ready=true;previous=std::move(next);es::blockedManagers.fetch_and(~bit);return true;
}
}
