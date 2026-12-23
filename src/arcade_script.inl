// Included inside scaling_vm. All four slots of the reinforcement owner
// are verified before any replacement becomes active.
inline void ArcadeBranch(Code c,unsigned pc,unsigned reg,bool first=false){
    const auto branch=c.Redirect(pc);
    c.Mode(30);
    if(first){
        // Only the first member list can yield. Preserve the save reading
        // and poll before the array lookup, Begin or any original effect.
        c.Op(U16,33,0);
        const auto poll=c.Pc();
        c.Event(arcade::Select,31,{30,reg,33});
        c.Op(U16,32,arcade::PendingList);c.Op(Equal,32,31,32);
        const auto chosen=c.JumpTo(IfNot,32);
        c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,poll);
        c.Here(chosen);
    }else c.Event(arcade::Select,31,{30,reg});
    const auto stock=c.JumpTo(IfNot,31);
    c.Op(U16,32,arcade::Unlocked);c.Op(Equal,reg,31,32);
    // Both replies choose the same array. Keep the original reply in r31 for Begin.
    const auto unlocked=c.JumpTo(If,reg);
    c.Op(U16,32,arcade::LocalOnly|arcade::Unlocked);c.Op(Equal,reg,31,32);
    c.Here(unlocked);
    c.Here(stock);c.Resume(pc,branch);
}
inline bool ArcadeScript(Code c,Edit edit){
    if(edit==Edit::ArcadeThreshold){
        ArcadeBranch(c,14,3);ArcadeBranch(c,43,4);
    }else if(edit==Edit::ArcadeTimer){
        ArcadeBranch(c,4,2);
    }else if(edit==Edit::ArcadeTrigger){
        // Retain the exact <= check and the timer test on the host.
        const auto stock=c.Redirect(19);
        c.Field("get-int32","wave-count",21);
        c.Event(arcade::Gate,0,{21,0});c.Resume(19,stock);
    }else if(edit==Edit::ArcadeMembers){
        if(c.body.size()!=173||c.pool.size()!=24||c.pool[12]!=Sid("spawn-entity")||
           c.pool[17]!=Sid("darray-append")||c.pool[21]!=Sid("wait"))return false;
        // r31 stays local to this invocation. Only the first two waves
        // select a save-dependent list. The third has one shared array.
        const auto entry=c.Redirect(0);
        c.Op(U16,31,arcade::Unknown);c.Resume(0,entry);
        ArcadeBranch(c,15,4,true);ArcadeBranch(c,33,4);
        // The field can be reset by npc-died during wait. The local loop
        // index is monotonic and can never read past this original array.
        auto stock=c.Redirect(54);
        const auto more=c.JumpTo(If,1);
        c.Field("get-int32","wave-count",21);
        c.Mode(30);c.Event(arcade::Begin,20,{21,30,31});
        c.Here(more);c.Resume(54,stock);
        stock=c.Redirect(65);
        // Also cap an unpaired schedule at its last original. Keep a
        // stock early exit when the guest has no pairing token.
        const auto tracked=c.JumpTo(If,20);
        const auto done=c.JumpTo(IfNot,4);
        c.Here(tracked);c.Op(32,4,1,5);
        c.Here(done);c.Resume(65,stock);

        // Wait outside the original call. Nothing after it can jump back
        // to spawn-entity, even if the return, append or peer proof fails.
        stock=c.Redirect(115);
        c.Op(U16,22);
        const auto local=c.JumpTo(IfNot,20);
        const auto poll=c.Pc();
        c.Event(arcade::Before,22,{20,21,1,2});
        c.Op(U16,23,arcade::Wait);c.Op(Equal,23,22,23);
        const auto ready=c.JumpTo(IfNot,23);
        c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,poll);
        c.Here(ready);
        c.Op(U16,23,arcade::Skip);c.Op(Equal,23,22,23);
        const auto original=c.JumpTo(IfNot,23);
        c.Op(AddImm,1,1,1);c.JumpTo(Branch,0,54);
        c.Here(original);c.Here(local);c.Resume(115,stock);

        stock=c.Redirect(137);
        const auto noCount=c.JumpTo(IfNot,22);
        c.Op(Symbol,24,18);c.Call(Sid("darray-count"),25,{24});
        c.Here(noCount);c.Resume(137,stock);
        stock=c.Redirect(150);
        const auto untracked=c.JumpTo(IfNot,22);
        c.Call(Sid("darray-count"),26,{24});
        c.Op(AddImm,25,25,1);c.Op(Equal,26,25,26);
        c.Event(arcade::Append,46,{20,21,1,2,3,26});
        c.Here(untracked);c.Resume(150,stock);
    }else return false;
    return true;
}
