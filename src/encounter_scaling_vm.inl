// Included inside assault_director::script. A redirect replaces one instruction
// in the private lambda clone. Every original branch still names its original PC.
namespace scaling_vm {
namespace es=standalone::encounter_scaling;
struct Code {
    // Name included. HudEvent takes private commands up to this size. A longer one
    // would reach the stock event reader, which uses the values as addresses.
    static constexpr unsigned EventArgs=8;
    std::vector<Id>& body;
    std::vector<Id>& pool;
    unsigned Pc() const{return static_cast<unsigned>(body.size());}
    unsigned Constant(Id v){
        auto it=std::find(pool.begin(),pool.end(),v);
        if(it!=pool.end())return static_cast<unsigned>(it-pool.begin());
        if(pool.size()>=256)throw std::runtime_error("encounter symbol pool full");
        pool.push_back(v);return static_cast<unsigned>(pool.size()-1);
    }
    void Op(unsigned op,unsigned d=0,unsigned a=0,unsigned b=0){body.push_back(Ins(op,d,a,b));}
    void Sym(unsigned reg,Id symbol){Op(Symbol,reg,Constant(symbol));}
    void Float(unsigned reg,float v){Op(64,reg,Constant(std::bit_cast<std::uint32_t>(v)));}
    unsigned JumpTo(unsigned op,unsigned reg,unsigned dest=0){unsigned pc=Pc();body.push_back(To(Ins(op,0,reg),dest));return pc;}
    void Here(unsigned jump){body[jump]=To(body[jump],Pc());}
    Id Redirect(unsigned at){Id stock=body.at(at);body[at]=To(Ins(Branch),Pc());return stock;}
    void Resume(unsigned at,Id stock){body.push_back(stock);JumpTo(Branch,0,at+1);}
    void Call(Id name,unsigned dest,std::initializer_list<unsigned> args,bool native=true){
        unsigned dst=49;for(auto reg:args)Op(Move,dst++,reg);
        Op(Lookup,47,Constant(name));Op(native?FastCall:27,dest,47,dst-49);
    }
    void Event(Id name,unsigned dest,std::initializer_list<unsigned> args={}){
        if(args.size()+1>EventArgs)throw std::runtime_error("private script command has too many values");
        Sym(49,name);unsigned dst=50;for(auto reg:args)Op(Move,dst++,reg);
        Op(Lookup,47,Constant(Sid("send-event")));Op(FastCall,dest,47,dst-49);
    }
    void Field(const char* accessor,const char* name,unsigned dest){
        Sym(44,Sid(name));Sym(45,Sid("self"));Call(Sid(accessor),dest,{44,45});
    }
    void SetField(const char* accessor,const char* name,unsigned value){
        Sym(44,Sid(name));Sym(45,Sid("self"));Call(Sid(accessor),46,{44,value,45});
    }
    // Match the retail ddict's typed mode. A missing or wrongly typed value
    // returns an out-of-range mode instead of reading the payload.
    void Mode(unsigned dest){
        Op(U16,dest,255);
        Call(Sid("encounter--get-current-encounter-ddict"),40,{},false);
        auto absent=JumpTo(IfNot,40);
        Call(Sid("ddict-is-valid?"),41,{40});auto invalid=JumpTo(IfNot,41);
        Sym(42,Sid("mode"));Call(Sid("ddict-get"),41,{40,42});auto missing=JumpTo(IfNot,41);
        Op(AddImm,42,41,12);Op(78,42,42);Op(U16,43,2);Op(Equal,42,42,43);
        auto wrong=JumpTo(IfNot,42);Op(79,dest,41);
        for(auto jump:{absent,invalid,missing,wrong})Here(jump);
    }
    // Copy engine locator components before a second accessor can reuse its result.
    void Point(unsigned marker,unsigned first,std::vector<unsigned>& missing){
        missing.push_back(JumpTo(IfNot,marker));
        Op(U16,43,1);Call(Sid("get-spawner-locator"),40,{marker,43});missing.push_back(JumpTo(IfNot,40));
        Call(Sid("get-locator-position"),40,{40});missing.push_back(JumpTo(IfNot,40));
        for(unsigned i=0;i<3;++i){Op(AddImm,41,40,4*i);Op(14,first+i,41);}
    }
};
inline void Roster(Code c){
    // Only the ordinary retail suffix reaches these PCs. The exact test roster
    // has its own copy of the suffix. r23..r39 are unused by the stock action.
    auto stock=c.Redirect(160);
    c.Call(Sid("darray-count"),23,{3});
    c.Op(Move,24,23);c.Op(U16,26);c.Op(U16,27);c.Op(U16,35);
    c.Mode(28);c.Event(es::Width,25,{28});
    auto ordinary=c.JumpTo(IfNot,25);
    c.Event(es::Token,27);c.Event(es::BeginGroup,35,{28});c.Event(es::Limit,24,{23,25});
    c.Here(ordinary);
    c.Op(U16,29,2);c.Op(Equal,29,28,29);
    auto otherMode=c.JumpTo(IfNot,29);
    c.Event(es::HoldoutGroup,29,{23,25,24});
    c.Here(otherMode);c.Resume(160,stock);
    // Both arrays are indexed by the same original row on every pass. Retail
    // still runs its complete constructor, both appends and combat setup per actor.
    c.body[189]=Ins(32,8,8,24);
    c.body[193]=Ins(39,10,7,23);c.body[240]=Ins(39,11,7,23);

    // Keep the actual array length and selected marker across the doorway
    // search. The unmodified suffix uses neither scratch register.
    stock=c.Redirect(289);c.Op(Move,22,10);c.Resume(289,stock);
    stock=c.Redirect(298);
    c.Op(Move,39,10);
    // Every row starts from a marker clear of both players when stock found
    // one. An anchored group keeps following its doorway below.
    {
        const auto anchoredRow=c.JumpTo(If,26);
        c.Event(spawn_choices::ClearBegin,29);const auto unavailable=c.JumpTo(IfNot,29);
        c.Op(U16,31);
        const auto row=c.Pc();c.Op(32,29,31,22);const auto listed=c.JumpTo(IfNot,29);
        c.Call(Sid("darray-at"),40,{4,31});c.Op(AddImm,31,31,1);
        c.JumpTo(IfNot,40,row);
        c.Op(AddImm,41,40,12);c.Op(78,41,41);
        std::array<unsigned,3> marker{};unsigned kind{};
        for(auto tag:{7u,5u,4u}){c.Op(U16,42,tag);c.Op(Equal,42,42,41);marker[kind++]=c.JumpTo(If,42);}
        c.JumpTo(Branch,0,row);for(auto j:marker)c.Here(j);
        c.Op(81,30,40);
        std::vector<unsigned> unresolved;
        c.Point(30,36,unresolved);
        c.Event(spawn_choices::ClearPoint,46,{30,36,37,38});
        for(auto j:unresolved)c.Here(j);
        c.JumpTo(Branch,0,row);
        c.Here(listed);
        c.Event(spawn_choices::ClearPick,29,{10});const auto keep=c.JumpTo(IfNot,29);
        c.Op(Move,10,29);
        c.Here(keep);c.Here(unavailable);c.Here(anchoredRow);
    }
    auto vanilla=c.JumpTo(IfNot,27);
    c.Event(es::Continue,29,{27,28,9});
    auto stillPaired=c.JumpTo(If,29);
    c.Op(32,29,7,23);c.JumpTo(IfNot,29,557);auto finishOriginal=c.JumpTo(Branch,0);
    c.Here(stillPaired);c.Op(U16,29,1);c.Op(Equal,29,25,29);
    auto unmultiplied=c.JumpTo(If,29);
    auto anchored=c.JumpTo(If,26);
    c.Op(32,29,7,23);c.JumpTo(IfNot,29,557);auto first=c.JumpTo(Branch,0);
    c.Here(anchored);
    c.Op(32,29,7,23);auto original=c.JumpTo(If,29);
    // Try the stock choice first, then rotate the actual map markers. Keep
    // the confirmed anchor as the final candidate for a single-doorway map.
    c.Call(Sid("darray-count"),30,{4});c.Op(U16,31);
    auto test=c.Pc();std::vector<unsigned> invalid;
    c.Point(10,36,invalid);
    c.Event(es::Near,29,{32,33,34,36,37,38});
    c.Event(spawn_choices::Door,46,{10,26,29,36,37,38});auto found=c.JumpTo(If,29);
    auto outside=c.JumpTo(Branch,0);
    for(auto j:invalid)c.Here(j);
    c.Event(spawn_choices::Missing,46,{10,26});c.Here(outside);
    auto next=c.Pc();c.Op(32,29,31,30);auto exhausted=c.JumpTo(IfNot,29);
    c.Op(1,29,7,31);c.Op(39,29,29,30);c.Op(AddImm,31,31,1);
    c.Call(Sid("darray-at"),40,{4,29});c.JumpTo(IfNot,40,next);
    c.Op(AddImm,41,40,12);c.Op(78,41,41);
    std::array<unsigned,3> boxed{};unsigned idx{};
    for(auto tag:{7u,5u,4u}){c.Op(U16,42,tag);c.Op(Equal,42,42,41);boxed[idx++]=c.JumpTo(If,42);}
    c.JumpTo(Branch,0,next);for(auto j:boxed)c.Here(j);
    c.Op(81,10,40);c.JumpTo(Branch,0,test);c.Here(exhausted);
    c.Op(Move,10,26);std::vector<unsigned> retired;
    c.Point(10,36,retired);c.Event(es::Near,29,{32,33,34,36,37,38});
    c.Event(spawn_choices::Anchor,46,{10,26,29,36,37,38});c.JumpTo(IfNot,29,557);
    auto useAnchor=c.JumpTo(Branch,0);
    for(auto j:retired)c.Here(j);
    c.Event(spawn_choices::Missing,46,{10,26});c.JumpTo(Branch,0,557);c.Here(useAnchor);
    c.Here(found);c.Here(first);c.Here(original);c.Here(unmultiplied);c.Event(es::Marker,29,{27,10});c.Here(finishOriginal);c.Here(vanilla);
    c.Event(spawn_choices::Pick,46,{7,23,9,39,10,22});c.Resume(298,stock);

    stock=c.Redirect(306);
    std::vector<unsigned> skip{c.JumpTo(IfNot,27),c.JumpTo(If,26),c.JumpTo(IfNot,11)};
    c.Point(10,32,skip);
    c.Event(es::Near,29,{32,33,34,32,33,34});skip.push_back(c.JumpTo(IfNot,29));
    c.Op(Move,26,10);for(auto j:skip)c.Here(j);c.Resume(306,stock);
    stock=c.Redirect(571);auto noGroup=c.JumpTo(IfNot,35);
    c.Event(es::EndGroup,29,{27,35});c.Here(noGroup);c.Resume(571,stock);
}
}
