// ss-wave-manager/spawn-wave/main[3]. Both forms first call the stock
// wave-manager-npc-safe-to-spawn? with the actual member. At this point r9
// is its schema and r11 is the result of the game's schema-to-spawner lookup.
inline bool ExtendRoster(Lambda fn,std::span<const Id> original,std::span<const Id> pool,Program& out){
    const bool scaled=original.size()==1574&&pool.size()==95;
    if(!scaled&&(original.size()!=611||pool.size()!=45))return false;
    auto& body=out.body;body.assign(original.begin(),original.end());
    body.insert(body.end(),pool.begin(),pool.end());
    // These nine constants refer to local strings. Fingerprint their slots as
    // relocations and keep the live pointers only in their own schema's clone.
    for(unsigned idx:{16u,17u,35u,36u,37u,38u,39u,41u,43u})body[original.size()+idx]=0;
    if(Fingerprint(body)!=(scaled?0xff3bbc2b39c2a710ULL:0x8574bb0244c6fc0eULL))return false;
    body.resize(original.size());
    const unsigned append=scaled?228:110,done=scaled?309:161;
    const unsigned enter=append-77,lookup=append-64;
    std::vector<Id> symbols(pool.begin(),pool.end());
    auto sym=[&](Id value){
        const auto it=std::find(symbols.begin(),symbols.end(),value);
        if(it!=symbols.end())return static_cast<unsigned>(it-symbols.begin());
        symbols.push_back(value);return static_cast<unsigned>(symbols.size()-1);
    };
    auto op=[&](unsigned n,unsigned d=0,unsigned a=0,unsigned b=0){body.push_back(Ins(n,d,a,b));};
    auto branch=[&](unsigned n,unsigned test,unsigned target){body.push_back(To(Ins(n,0,test),target));};
    auto pc=[&](){return static_cast<unsigned>(body.size());};
    // These registers are dead on entry to the stock loop and its suffix on
    // both pinned programs. v0.15 keeps its placement state in register 34.
    enum : unsigned { work=19, ticket=20, groupsReg=21 };
    auto event=[&](Id command,unsigned result,std::initializer_list<unsigned> args,unsigned scratch=work){
        op(Lookup,scratch,sym(Sid("send-event")));op(Symbol,49,sym(command));
        unsigned reg=50;for(auto arg:args)op(Move,reg++,arg);
        op(FastCall,result,scratch,reg-49);
    };
    // Stock visits still teach the archetype registry. This point is reached
    // only by the original loop. In particular v0.15 keeps its bonus appends.
    body[append]=To(Ins(Branch),pc());
    event(wave_test::Member,work,{9,11});body.push_back(original[append]);branch(Branch,0,append+1);
    body[enter]=To(Ins(Branch),pc());
    event(wave_test::Open,ticket,{2});
    const auto stock=pc();op(IfNot,0,ticket);
    op(Lookup,work,sym(Sid("get-symbol")));op(Symbol,49,sym(Sid("spawn-groups-ptr")));
    op(Symbol,50,sym(Sid("self")));op(FastCall,groupsReg,work,2);
    event(wave_test::Collect,work,{ticket,1,groupsReg});
    const auto next=pc();event(wave_test::Next,8,{ticket});
    const auto finish=pc();op(IfNot,0,8);
    // The original map lookup, boxed spawner extraction and stock tag check
    // consume the actual schema and a private copy of its original tag array.
    const auto relocated=pc();
    for(unsigned i=lookup;i<append;++i){
        Id word=original[i];
        if(Jump(word)){
            unsigned target=Dest(word);
            if(i==append-1&&OpOf(word)==IfNot)word=To(word,next);
            else if(target>=lookup&&target<append)word=To(word,relocated+target-lookup);
            else return false;
        }
        body.push_back(word);
    }
    event(wave_test::Admit,work,{ticket,9,11});
    const auto repeat=pc();branch(IfNot,work,next);
    body.insert(body.end(),original.begin()+append,original.begin()+append+26);
    op(60,work,work,1);branch(Branch,0,repeat);
    body[finish]=To(body[finish],pc());event(wave_test::Finished,work,{ticket});
    const auto spawnRoute=pc();op(Branch);
    body[stock]=To(body[stock],pc());body.push_back(original[enter]);branch(Branch,0,enter+1);
    // The stock suffix yields between bodies. Keep its selected route separate
    // so a retired wave cannot turn back into an ordinary call after a yield.
    // No scratch register needs to survive a game call or the v0.15 suffix.
    const unsigned spawn=scaled?1156:298;
    const auto selected=pc();body[spawnRoute]=To(body[spawnRoute],selected);
    for(unsigned i=done;i<original.size();++i){
        Id word=original[i];
        if(Jump(word)){
            const unsigned target=Dest(word);if(target<done||target>=original.size())return false;
            word=To(word,selected+target-done);
        }
        body.push_back(word);
    }
    const auto guardSite=selected+spawn-done;
    body[guardSite]=To(Ins(Branch),pc());
    event(wave_test::BeforeSpawn,11,{2,9},11);
    const auto reject=pc();op(IfNot,0,11);
    body.push_back(original[spawn]);branch(Branch,0,guardSite+1);
    body[reject]=To(body[reject],pc());op(U16,11);branch(Branch,0,guardSite+8);
    if(!scaled)scaling_vm::Roster({body,symbols});
    const unsigned count=static_cast<unsigned>(body.size());body.insert(body.end(),symbols.begin(),symbols.end());
    fn.code=reinterpret_cast<Id>(body.data());fn.symbols=fn.code+8ULL*count;fn.count=count;fn.size=12+4*body.size();
    out.fn=fn;return true;
}
inline bool RosterSlot(Id schema,Slot& out){
    Id name{},states{};std::uint16_t n{};
    if(!mem::Read(schema,name)||name!=Sid("ss-wave-manager")||!mem::Read(schema+40,states)||
       !states||!mem::Read(schema+48,n)||n>128)return false;
    for(unsigned i=0;i<n;++i){
        std::array<Id,3> state{};if(!mem::Read(states+24*i,state)||state[1]>128)return false;
        if(state[0]!=Sid("spawn-wave"))continue;
        for(unsigned j=0;j<state[1];++j){
            const Id block=state[2]+80*j;unsigned kind{};Id event{},tracks{};std::uint16_t count{};
            if(!mem::Read(block,kind)||!mem::Read(block+8,event)||!mem::Read(block+34,count)||count>64||!mem::Read(block+40,tracks))return false;
            if(kind||event)continue;
            for(unsigned k=0;k<count;++k){
                Id track{},actions{};std::uint16_t length{};const Id row=tracks+24*k;
                if(!mem::Read(row,track)||!mem::Read(row+10,length)||!mem::Read(row+16,actions))return false;
                if(track!=Sid("main"))continue;
                if(out.address||!actions||length<=3)return false;
                out.address=actions+3*16;if(!mem::Read(out.address,out.original))return false;
            }
        }
    }
    return out.address&&out.original;
}
inline bool EnsureRoster(Id schema){
    static std::mutex lock;static std::vector<std::unique_ptr<Program>> forms;
    std::lock_guard guard(lock);Slot slot{};if(!RosterSlot(schema,slot))return false;
    for(const auto& p:forms)if(slot.original==reinterpret_cast<Id>(&p->fn))return true;
    Lambda fn{};
    if(!mem::Read(slot.original,fn)||fn.kind!=Sid("function")||fn.marker!=0xdeadbeef1337f00dULL||
       (fn.count!=611&&fn.count!=1574)||fn.symbols!=fn.code+8ULL*fn.count||
       fn.size!=12+4ULL*(fn.count+(fn.count==611?45:95)))return false;
    std::vector<Id> words((fn.size-12)/4);
    if(!mem::ReadBytes(fn.code,words.data(),words.size()*8))return false;
    auto p=std::make_unique<Program>();if(!ExtendRoster(fn,std::span(words).first(fn.count),std::span(words).subspan(fn.count),*p))return false;
    slot.replacement=reinterpret_cast<Id>(&p->fn);
    forms.push_back(std::move(p));if(Exchange(slot,false))return true;
    forms.pop_back();return false;
}
