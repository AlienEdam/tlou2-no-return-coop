// Runtime overlays for the retail Hunted and boss state actions. Only the
// enumerated action is changed. Other actions sharing its lambda keep the original.
namespace scaling_vm {
enum class Edit { Clock,Spawn,Full,Health,Garage,Attached,Detached,Split,Attacked,Inactive,Reset };
struct Route {
    const char* manager;const char* state;const char* track;unsigned index,kind;Id event,hash;
    Edit edit;std::array<unsigned,2> strings{};
    Id moduleId{Sid(manager)},ownerId{edit==Edit::Garage?Sid("ss-bloater-king-proto"):moduleId};
};
constexpr Route routes[]{
    {"ss-survival-manager","survival-wave-active","survival-loop",12,0,0,0x5443a92befdaf625,Edit::Clock,{48,49}},
    {"ss-survival-manager","survival-wave-active","spawn-enemies",1,0,0,0xefa340ae1b5e9bf9,Edit::Spawn,{18}},
    {"ss-survival-manager","survival-wave-active","main",4,3,0,0x149f84595e2d5e08,Edit::Full},
    {"ss-encounter-manager","respite","main",0,0,0,0xb7841902e8c6c5eb,Edit::Reset},
    {"ss-encounter-manager","encounter-reset","main",0,0,0,0x61c51a29987d988b,Edit::Reset,{3}},
    {"ss-archer-brute-fight","setup","boss-setup",4,0,0,0x7d8ab6462a8c9516,Edit::Health},
    {"ss-archer-brute-fight","setup","boss-setup",9,0,0,0xf6a0fc3a66f60d77,Edit::Health},
    {"ss-super-slaver-fight","setup","main",3,0,0,0xf393e61fa3b1dcb9,Edit::Health},
    {"ss-theater-infected-fight","initial","main",5,0,0,0xb1c6c76e1442b482,Edit::Health},
    {"ss-t2r-flo-arcade-bloater-fight","spawn-infected","main",5,0,0,0x948fd3f3db4ccfba,Edit::Health},
    {"ss-t2r-med-ratking-fight-lower-phase","pre-split","main",2,0,0,0x63a3455703805bed,Edit::Health},
    {"ss-bloater-king","setup","main",3,0,0,0x3532cc8c6aa26708,Edit::Garage},
    {"ss-t2r-med-ratking-split","setup-split","main",7,0,0,0x1036995e6c33c234,Edit::Attached},
    {"ss-t2r-med-ratking-split","wait-for-split","main",10,0,0,0x223830a92fbcecfa,Edit::Detached},
    {"ss-t2r-med-ratking-split","setup-split","main",0,3,0,0x8c9781df825284ec,Edit::Split},
    {"ss-t2r-med-ratking-split","damage-split-active","check-cleanup",0,0,0,0x25cc419abe4c87e8,Edit::Health},
    {"ss-t2r-med-ratking-split","damage-split-active","main",0,2,Sid("npc-attacked"),0x75e39fbeb1bc3a7a,Edit::Attacked},
    {"ss-t2r-med-ratking-split","damage-split-inactive","main",0,0,0,0x1ffabf37cb38857c,Edit::Inactive}
};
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
    c.Event(es::Cap,1,{1});c.body.push_back(stock); // below cap in r0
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
}
inline void Boss(Code c,Edit edit,unsigned count){
    auto factor=[&]{c.Mode(30);c.Event(es::Boss,31,{30});};
    auto health=[&](unsigned pc,std::initializer_list<unsigned> regs,bool fp){
        auto stock=c.Redirect(pc);factor();if(fp)c.Op(26,31,31);
        for(auto reg:regs)c.Op(fp?7:3,reg,reg,31);
        c.Resume(pc,stock);
    };
    switch(edit){
    case Edit::Reset:{
        auto stock=c.Redirect(count-1);c.Event(es::ResetBoss,46);c.body.push_back(stock);break;
    }
    case Edit::Health:health(count-7,{4,5},false);break;
    case Edit::Garage:health(11,{2},false);break;
    case Edit::Split:health(15,{1},true);break;
    case Edit::Attacked:health(5,{1},true);health(17,{1},true);break;
    case Edit::Inactive:health(5,{1},true);health(12,{1},true);health(23,{7},true);break;
    case Edit::Attached:case Edit::Detached:{
        auto stock=c.Redirect(count-1);factor();c.Op(U16,32,1);c.Op(30,32,31,32);
        std::vector<unsigned> skip{c.JumpTo(IfNot,32)};
        c.Sym(33,edit==Edit::Attached?Sid("npc-superstalker-3"):Sid("npc-superstalker-2"));
        c.Call(Sid("npc-alive?"),32,{33});skip.push_back(c.JumpTo(IfNot,32));
        c.Call(Sid("get-object-max-health"),34,{33});c.Call(Sid("get-object-health"),35,{33});
        c.Op(U16,36,edit==Edit::Detached);c.Event(es::Secondary,32,{36,34,35});skip.push_back(c.JumpTo(IfNot,32));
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
inline bool ExtendRules(const Route& route,Lambda fn,std::vector<Id> words,Program& out){
    if(fn.count>=words.size())return false;
    std::vector<Id> symbols(words.begin()+fn.count,words.end());
    for(auto idx:route.strings)if(idx){
        if(idx>=symbols.size())return false;
        words[fn.count+idx]=0;
    }
    if(Fingerprint(words)!=route.hash)return false;
    words.resize(fn.count);out.body=std::move(words);
    Code c{out.body,symbols};
    if(route.edit<=Edit::Full)Hunted(c,route.edit);else Boss(c,route.edit,fn.count);
    fn.count=c.Pc();out.body.insert(out.body.end(),symbols.begin(),symbols.end());
    fn.code=reinterpret_cast<Id>(out.body.data());fn.symbols=fn.code+8ULL*fn.count;
    fn.size=12+4ULL*out.body.size();out.fn=fn;return true;
}
inline bool LocateRule(Id schema,const Route& r,Slot& slot){
    Id states{};std::uint16_t n{};
    if(!mem::Read(schema+40,states)||!states||!mem::Read(schema+48,n)||n>256)return false;
    for(unsigned i=0;i<n;++i){
        std::array<Id,3> state{};if(!mem::Read(states+24*i,state)||state[1]>256)return false;
        if(state[0]!=Sid(r.state))continue;
        for(unsigned j=0;j<state[1];++j){
            Id block=state[2]+80*j,event{},tracks{};unsigned kind{};std::uint16_t size{};
            if(!mem::Read(block,kind)||!mem::Read(block+8,event)||!mem::Read(block+34,size)||size>128||!mem::Read(block+40,tracks))return false;
            if(kind!=r.kind||event!=r.event)continue;
            for(unsigned k=0;k<size;++k){
                Id row=tracks+24*k,name{},actions{};std::uint16_t len{};
                if(!mem::Read(row,name)||!mem::Read(row+10,len)||!mem::Read(row+16,actions))return false;
                if(name!=Sid(r.track)||len<=r.index)continue;
                if(slot.address||!actions)return false;
                slot.address=actions+16*r.index;
                if(!mem::Read(slot.address,slot.original)||!slot.original)return false;
            }
        }
    }
    return slot.address!=0;
}
inline bool EnsureRules(Id schema,Id name){
    const auto first=std::find_if(std::begin(routes),std::end(routes),[&](const auto& r){return r.moduleId==name||r.ownerId==name;});
    if(first==std::end(routes))return true;
    static std::mutex lock;static std::vector<std::unique_ptr<Program>> storage;
    struct Installed {Id schema{};Slot first{};};
    static std::array<Installed,std::size(routes)> installed{};
    std::lock_guard g(lock);
    Id owner{};if(!mem::Read(schema,owner)||owner!=first->ownerId)return false;
    auto& previous=installed[first-std::begin(routes)];
    Id active{};
    if(previous.schema==schema&&mem::Read(previous.first.address,active)&&active==previous.first.replacement)return true;
    std::vector<Slot> slots;
    for(const auto& r:routes){
        if(r.ownerId!=owner)continue;
        Slot slot{};Lambda fn{};
        if(!LocateRule(schema,r,slot)||!mem::Read(slot.original,fn)||fn.kind!=Sid("function")||
           fn.marker!=0xdeadbeef1337f00dULL||!fn.count||fn.count>2048||fn.symbols!=fn.code+8ULL*fn.count||
           fn.size<12+4ULL*fn.count||fn.size>12+4ULL*(fn.count+245)||fn.size%4)return false;
        std::vector<Id> words((fn.size-12)/4);
        if(!mem::ReadBytes(fn.code,words.data(),words.size()*8))return false;
        auto p=std::make_unique<Program>();if(!ExtendRules(r,fn,std::move(words),*p))return false;
        auto same=std::find_if(storage.begin(),storage.end(),[&](const auto& v){
            return v->body==p->body&&v->fn.extra==p->fn.extra&&v->fn.name==p->fn.name&&v->fn.count==p->fn.count;
        });
        if(same==storage.end()){slot.replacement=reinterpret_cast<Id>(&p->fn);storage.push_back(std::move(p));}
        else slot.replacement=reinterpret_cast<Id>(&(*same)->fn);
        slots.push_back(slot);
    }
    unsigned placed{};for(;placed<slots.size();++placed)if(!Exchange(slots[placed],false))break;
    if(placed!=slots.size()){while(placed)Exchange(slots[--placed],true);return false;}
    previous={schema,slots.front()};return true;
}
}
