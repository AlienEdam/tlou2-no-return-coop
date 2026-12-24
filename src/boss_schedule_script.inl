// Included inside scaling_vm. The caller has verified each action fingerprint.
// Use r20..r31 outside the stock locals. Always yield before an original effect.
inline void AskBoss(Code c,Id sub,boss_schedule::Operation op,unsigned index,unsigned value,unsigned reply,bool wait=false){
    c.Sym(27,sub);c.Op(U16,28,op);
    const auto poll=c.Pc();
    c.Event(boss_schedule::Command,reply,{27,28,index,value});
    if(wait){
        c.Op(U16,29,boss_schedule::Wait);c.Op(Equal,29,reply,29);
        const auto ready=c.JumpTo(IfNot,29);
        c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,poll);c.Here(ready);
    }
}
inline void ResultAt(Code c,Id sub,unsigned after,unsigned slot,unsigned source,unsigned result){
    const auto stock=c.Redirect(after);
    c.Sym(27,sub);c.Op(U16,28,boss_schedule::Result);
    if(slot<boss_schedule::Slots)c.Op(U16,21,slot);
    c.Event(boss_schedule::Command,46,{27,28,21,source,result});
    if(OpOf(stock)==Ret)c.body.push_back(stock);
    else c.Resume(after,stock);
}
inline void ScriptBoss(Code c,Edit edit){
    namespace bs=boss_schedule;
    namespace br=boss_rooms;
    auto choose=[&](Id sub,unsigned at,unsigned value){
        const auto stock=c.Redirect(at);
        c.Op(U16,21);AskBoss(c,sub,bs::Choose,21,value,22,true);
        c.Op(Move,value,22);c.Resume(at,stock);
    };
    switch(edit){
    case Edit::CourtOpening:
        choose(br::Court,36,2);
        ResultAt(c,br::Court,67,0,1,0);
        ResultAt(c,br::Court,94,0,1,0);
        ResultAt(c,br::Court,102,1,1,0);
        break;
    case Edit::CourtWait:{
        // Leave the host's wait-boolean, request coalescing and flag clear
        // intact. A guest consumes exactly one published group per iteration.
        const auto stock=c.Redirect(0);
        const auto poll=c.Pc();
        c.Field("get-int32","wave-count",21);c.Op(U16,22,2);
        AskBoss(c,br::Court,bs::Wave,21,22,23);
        c.Op(Equal,24,23,22);const auto original=c.JumpTo(If,24);
        const auto go=c.JumpTo(If,23);
        c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,poll);
        c.Here(go);c.Op(U16,0);c.Op(Ret);c.Here(original);c.Resume(0,stock);break;
    }
    case Edit::CourtMembers:{
        // Save the actual index used by darray-at. The array, foreach, spawn,
        // npc-spawned callbacks and wave-count increment run unchanged.
        auto stock=c.Redirect(8);c.Op(Move,20,2);c.Resume(8,stock);
        stock=c.Redirect(170);
        c.Sym(27,br::Court);c.Op(U16,28,bs::Result);
        c.Event(bs::Command,46,{27,28,20,4,5,2});c.Resume(170,stock);break;
    }
    case Edit::CourtPhase:
        for(unsigned n:{0u,1u}){
            const unsigned pc=18+48*n;
            c.body.push_back(c.Redirect(pc));
            c.Op(U16,21,n+1);AskBoss(c,br::Court,bs::Phase,21,0,22);
            c.Op(Move,0,22);c.JumpTo(Branch,0,pc+1);
        }
        break;
    case Edit::Rifle:
        choose(br::Duo,9,0);ResultAt(c,br::Duo,18,0,1,0);break;
    case Edit::CombatPoll:{
        const auto ret=c.Redirect(2);
        c.Op(U16,21,1);c.Op(U16,22);AskBoss(c,br::Duo,bs::Combat,21,22,23);
        const auto wait=c.JumpTo(IfNot,23);
        c.Sym(24,Sid("combat-start"));c.Call(Sid("go"),46,{24,21});
        c.Here(wait);c.body.push_back(ret);break;
    }
    case Edit::SearchDeath:case Edit::SearchTension:{
        const unsigned pc=edit==Edit::SearchDeath?0:5;
        const auto stock=c.Redirect(pc);
        c.Op(U16,21,1);AskBoss(c,br::Duo,bs::Combat,21,21,23);
        const auto wait=c.JumpTo(IfNot,23);
        c.Resume(pc,stock);c.Here(wait);c.Op(U16,0);c.Op(Ret);break;
    }
    case Edit::MolotovWait:case Edit::RevolverWait:{
        const auto stock=c.Redirect(12);
        c.Op(U16,21,edit==Edit::MolotovWait?1:2);
        AskBoss(c,br::Duo,bs::Reserve,21,0,22);
        c.Op(Move,0,22);c.Resume(12,stock);break;
    }
    case Edit::Molotov:case Edit::Revolver:
        ResultAt(c,br::Duo,6,edit==Edit::Molotov?1:2,1,0);break;
    case Edit::Handover:{
        // This action is after both native camera and script completion waits.
        // Never call, redirect or synthesize the opening split check.
        const auto stock=c.Redirect(0);
        c.Op(U16,21,1);AskBoss(c,br::Rat,bs::SplitComplete,21,21,22,true);
        c.Resume(0,stock);break;
    }
    case Edit::Attacked:{
        const auto stock=c.Redirect(18);
        c.Op(U16,21);AskBoss(c,br::Rat,bs::Share,21,0,22);
        c.Op(U16,23,2);c.Op(Equal,23,22,23);
        const auto skip=c.JumpTo(If,23);
        c.Op(Move,0,22);c.Resume(18,stock);
        c.Here(skip);c.Op(U16,0);c.Op(Ret);break;
    }
    default:break;
    }
}
