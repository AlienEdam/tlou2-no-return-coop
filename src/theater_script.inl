// Included in scaling_vm. Both threshold tracks select a difficulty array
// and call the same exported helper. Clone that helper into these two actions
// only. Its original export, every other caller and the wave VM stay intact.
constexpr Id TheaterProducer=0x7e9b258728a55b2fULL;
constexpr Id TheaterState=0xca0bf97cce717b21ULL;
constexpr Id TheaterTracks[]{0x30b51a1451faa23eULL,0x30b5191451faa08bULL};
inline bool Producer(Id schema,std::vector<Id>& words){
    if(schema<0x10230)return false;
    const Id base=schema-0x230;
    std::array<unsigned,6> header{};Id table{};
    if(!mem::Read(base,header)||header[0]!=0x44433030||header[1]!=1||header[2]!=23628||header[5]!=13||
       !mem::Read(base+24,table)||table!=base+40)return false;
    std::array<Id,3> owner{},helper{};
    if(!mem::Read(table+5*24,owner)||owner!=std::array<Id,3>{Sid("ss-theater-infected-fight"),Sid("state-script"),schema}||
       !mem::Read(table+8*24,helper)||helper!=std::array<Id,3>{TheaterProducer,Sid("script-lambda"),base+0x2a0})return false;
    Lambda fn{};
    if(!mem::Read(helper[2],fn)||fn.code!=base+0x2f0||fn.symbols!=base+0x808||fn.count!=163||
       fn.size!=12+4*186||fn.kind!=Sid("function")||fn.marker!=0xdeadbeef1337f00dULL)return false;
    words.resize(186);
    return mem::ReadBytes(fn.code,words.data(),words.size()*8)&&Fingerprint(words)==0x9bc4957607d3ea21ULL;
}
inline bool Arrivals(Code c,unsigned phase,const std::vector<Id>& words){
    if(!phase||phase>2||words.size()!=186||c.body.size()!=10||c.pool.size()!=4||
       c.pool[0]!=TheaterProducer||c.body[8]!=Ins(27,0,0,1))return false;
    const auto start=c.Redirect(7);
    c.Op(U16,20,phase);
    const auto open=c.Pc();
    c.Event(theater::Open,21,{20});
    c.Sym(26,theater::Pending);c.Op(Equal,26,21,26);
    const auto decided=c.JumpTo(IfNot,26);
    c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,open);
    c.Here(decided);
    const auto privateLoop=c.JumpTo(If,21);
    c.Resume(7,start); // original get-symbol result still in r1
    c.Here(privateLoop);
    c.Op(U16,22);c.Op(U16,23);
    const auto first=c.Pc();
    for(unsigned i=0;i<163;++i){
        auto word=words[i];
        if(i==0)word=Ins(Move,0,1);
        else if(Jump(word)){
            if(Dest(word)>=163)return false;
            word=To(word,first+Dest(word));
        }else if(OpOf(word)==Symbol||OpOf(word)==Lookup||OpOf(word)==64){
            const auto index=unsigned((word>>16)&255);
            if(index>=23)return false;
            word=(word&~Id{0xff0000})|(Id{c.Constant(words[163+index])}<<16);
        }
        c.body.push_back(word);
    }
    // 57 follows the stock boxed source check. No VM lock survives the wait.
    auto stock=c.Redirect(first+57);
    c.Op(Move,24,5);
    const auto poll=c.Pc();
    c.Event(theater::Before,25,{21,20,1,24,22});
    const auto skip=c.JumpTo(IfNot,25);
    // This copy ended on the host first. Ask about the following one.
    c.Op(U16,26,theater::Next);c.Op(Equal,26,25,26);
    const auto same=c.JumpTo(IfNot,26);
    c.Op(AddImm,22,22,1);c.JumpTo(Branch,0,poll);
    c.Here(same);
    c.Op(U16,26,2);c.Op(Equal,26,25,26);
    const auto proceed=c.JumpTo(IfNot,26);
    c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,poll);
    c.Here(proceed);c.Resume(first+57,stock);

    // A failed optional constructor must never append a null to the stock
    // list. Preserve the original row's path and restore its next index.
    stock=c.Redirect(first+64);
    auto original=c.JumpTo(IfNot,22);auto made=c.JumpTo(If,3);
    c.Op(U16,26);
    const auto failed=c.Pc();
    c.Event(theater::Append,46,{21,20,1,24,22,26});
    c.Sym(27,theater::Pending);c.Op(Equal,27,46,27);
    const auto refused=c.JumpTo(IfNot,27);
    c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,failed);
    c.Here(refused);
    // A busy final check made no native call. Reload the source and
    // constructor at the same index and copy after yielding one frame.
    c.Op(U16,27,theater::Wait);c.Op(Equal,27,46,27);
    const auto rejected=c.JumpTo(IfNot,27);
    c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,first+10);
    c.Here(rejected);
    c.Here(skip);c.Op(AddImm,1,1,1);c.Op(U16,22);c.JumpTo(Branch,0,first+3);
    c.Here(original);c.Here(made);c.Resume(first+64,stock);

    stock=c.Redirect(first+73);
    c.Call(Sid("darray-count"),26,{4});c.Resume(first+73,stock);
    stock=c.Redirect(first+84);
    c.Call(Sid("darray-count"),27,{4});c.Op(AddImm,26,26,1);c.Op(Equal,26,26,27);
    c.Op(U16,28);const auto missing=c.JumpTo(IfNot,26);c.Op(Move,28,2);c.Here(missing);
    const auto append=c.Pc();
    c.Event(theater::Append,23,{21,20,1,24,22,28});
    c.Sym(26,theater::Pending);c.Op(Equal,26,23,26);
    const auto recorded=c.JumpTo(IfNot,26);
    c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,append);
    c.Here(recorded);c.Resume(first+84,stock);

    // Stock combat setup (89..128) and the complete living/clearance loop
    // (129..155) run once per append. The phase signal at 157 runs only once.
    c.Redirect(first+156);
    const auto done=c.JumpTo(IfNot,23);
    c.Op(AddImm,22,22,1);c.Op(60,1,1,1);c.JumpTo(Branch,0,first+10);
    c.Here(done);c.Op(U16,22);c.JumpTo(Branch,0,first+3);
    return true;
}
