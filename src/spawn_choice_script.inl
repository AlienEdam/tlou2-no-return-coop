// These optional observers are independent of the roster and scaling rules.
// Each tap runs after a stock decision, before the next argument setup. Only
// scratch registers 40 to 47 and the outgoing argument block are written.
namespace selection_trace {
namespace trace=standalone::spawn_choices;
using scaling_vm::Code;
struct Action {scaling_vm::Route route;unsigned count,pool;};
constexpr Action actions[]{
    {{"ss-wave-manager","select-spawn-regions","main",1,0,0,0xd1a56af6c15e6f22ULL,{}},862,66},
    {{"ss-wave-manager","select-spawn-positions","main",3,0,0,0xcd212ead483fa43fULL,{}},222,22},
    {{"ss-wave-manager","select-spawn-positions","main",4,0,0,0xc261d00a755bdd5dULL,{}},445,31},
    {{"ss-wave-manager","raycast-check-spawn-positions","main",3,0,0,0x85ec353267bc6e39ULL,{}},580,37}
};
inline bool Extend(unsigned index,Lambda fn,std::vector<Id> words,Program& p){
    const auto& a=actions[index];
    if(fn.count!=a.count||words.size()!=a.count+a.pool)return false;
    std::vector<Id> pool(words.begin()+a.count,words.end());
    // Only string literal addresses relocate. Preserve the live values in the copy.
    for(unsigned i=0;i<a.count;++i)if(OpOf(words[i])==65){
        const auto literal=unsigned((words[i]>>16)&255);
        if(literal>=a.pool)return false;
        words[a.count+literal]=0;
    }
    if(Fingerprint(words)!=a.route.hash)return false;
    words.resize(a.count);p.body=std::move(words);Code c{p.body,pool};
    auto tap=[&](unsigned pc,Id event,std::initializer_list<unsigned> args){
        const auto stock=c.Redirect(pc);c.Event(event,46,args);c.Resume(pc,stock);
    };
    if(index==0){
        // player-in-region?(region, 2) is opaque. Compare its actual return
        // with each root using the same point-in-region predicate the marker
        // loop uses. These observations never feed the stock branch in r10.
        const auto branch=c.Redirect(409);
        c.Sym(42,Sid("player"));
        for(unsigned seat=0;seat<2;++seat){
            c.Op(U16,40,seat);c.Op(U16,43+seat,2);
            c.Event(trace::RootFrame,46,{40});
            auto absent=c.JumpTo(IfNot,46);
            c.Call(Sid("locator-in-region?"),43+seat,{46,6,42});
            c.Here(absent);
        }
        c.Event(trace::RegionTest,46,{6,10,43,44});
        c.Resume(409,branch);
        auto region=[&](unsigned pc,unsigned reason){
            const auto stock=c.Redirect(pc);c.Op(U16,40,reason);c.Event(trace::Region,46,{6,40});c.Resume(pc,stock);
        };
        region(428,1);region(449,2);region(483,3);region(509,4);region(518,4);region(527,5);
    }else if(index==1)tap(158,trace::Occupied,{6,3,10,7});
    else if(index==2){
        tap(112,trace::Together,{3,6,7,4});
        // At 372 r4 still holds the prior match. When set, 363 jumped over
        // the predicate at 371 and r9 is the guard's zero, not a test result.
        tap(372,trace::Available,{3,8,12,9,4});
    }else{
        tap(216,trace::Sight,{2,3});tap(526,trace::Retry,{});tap(535,trace::Empty,{});
    }
    fn.count=c.Pc();p.body.insert(p.body.end(),pool.begin(),pool.end());
    fn.code=reinterpret_cast<Id>(p.body.data());fn.symbols=fn.code+8ULL*fn.count;
    fn.size=12+4ULL*p.body.size();p.fn=fn;p.fingerprint=Fingerprint(p.body);return true;
}
inline bool Ensure(Id schema,unsigned index){
    static std::mutex lock;
    static std::array<std::vector<std::unique_ptr<Program>>,std::size(actions)> installed;
    std::lock_guard guard(lock);
    Slot slot{};const auto& a=actions[index];Id owner{};
    if(!mem::Read(schema,owner)||owner!=a.route.ownerId||!scaling_vm::LocateRule(schema,a.route,slot))return false;
    auto& forms=installed[index];
    for(const auto& p:forms)if(slot.original==reinterpret_cast<Id>(&p->fn))
        return p->fn.code==reinterpret_cast<Id>(p->body.data())&&p->fingerprint==Fingerprint(p->body);
    Lambda fn{};Id tag{};
    if(!mem::Read(slot.original-8,tag)||tag!=Sid("script-lambda")||!mem::Read(slot.original,fn)||
       fn.kind!=Sid("function")||fn.marker!=0xdeadbeef1337f00dULL||fn.count!=a.count||
       fn.symbols!=fn.code+8ULL*a.count||fn.size!=12+4ULL*(a.count+a.pool))return false;
    std::vector<Id> words(a.count+a.pool);
    if(!mem::ReadBytes(fn.code,words.data(),words.size()*8))return false;
    auto p=std::make_unique<Program>();
    if(!Extend(index,fn,std::move(words),*p))return false;
    for(const auto& other:forms)if(other->body==p->body&&other->fn.extra==fn.extra&&
        other->fn.name==fn.name&&other->fn.reserved==fn.reserved){
        slot.replacement=reinterpret_cast<Id>(&other->fn);return Exchange(slot,false);
    }
    if(forms.size()>=64)return false;
    slot.replacement=reinterpret_cast<Id>(&p->fn);forms.push_back(std::move(p));
    if(Exchange(slot,false))return true;
    forms.pop_back();return false;
}
inline void Resolve(Id schema){
    unsigned mask{};
    for(unsigned i=0;i<std::size(actions);++i){
        try{if(Ensure(schema,i))mask|=1u<<i;}catch(...){}
    }
    trace::observedActions.store(mask);
}
}
