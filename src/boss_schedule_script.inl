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
// Consume a complete pair at the original effect or on the independent
// fight update. Both bar actions only read the displayed fraction.
inline void ApplyBossHealth(Code c,Id actor,boss_schedule::HealthEvent event){
    namespace bs=boss_schedule;
    c.Sym(27,boss_rooms::Rat);c.Sym(20,actor);c.Op(U16,21);
    c.Op(U16,22,event);
    if(event!=bs::FightUpdate&&actor==boss_rooms::Detached)c.Op(Move,23,29);else c.Op(U16,23);
    c.Op(U16,28,bs::OfferHealth);
    c.Event(bs::Command,24,{27,28,20,21,22,23});
    const auto missing=c.JumpTo(IfNot,24);
    c.Sym(25,bs::AlreadyApplied);c.Op(Equal,25,25,24);
    const auto handled=c.JumpTo(If,25);
    c.Call(Sid("get-object-max-health"),30,{20});c.Call(Sid("get-object-health"),31,{20});
    c.Op(U16,28,bs::TakeHealth);
    c.Event(bs::Command,25,{27,28,20,21,30,31});
    const auto changed=c.JumpTo(IfNot,25);
    c.Sym(26,bs::AlreadyApplied);c.Op(Equal,26,26,25);
    const auto same=c.JumpTo(If,26);
    c.Float(26,0);c.Call(Sid("set-health-parameters"),46,{20,26,26,24,25});
    c.Here(same);c.Here(handled);
    if(event==bs::LocalEffect){c.Op(U16,0);c.Op(Ret);}
    c.Here(changed);c.Here(missing);
}
inline void PublishBossHealth(Code c,Id actor,unsigned after,unsigned maximum,unsigned hp){
    const auto original=c.Redirect(after);
    c.Sym(20,actor);c.Op(U16,21);
    c.Call(Sid("get-object-max-health"),30,{20});c.Call(Sid("get-object-health"),31,{20});
    // Only publish a confirmed result. All calls fit the seven-word event.
    c.Op(26,24,maximum);c.Op(34,24,24,30);const auto wrongMax=c.JumpTo(IfNot,24);
    c.Op(26,24,hp);c.Op(34,24,24,31);const auto wrongHp=c.JumpTo(IfNot,24);
    c.Sym(27,boss_rooms::Rat);c.Op(U16,28,boss_schedule::PublishHealth);
    c.Event(boss_schedule::Command,46,{27,28,20,21,maximum,hp});
    c.Here(wrongMax);c.Here(wrongHp);c.Resume(after,original);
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
    case Edit::CourtRequest:
        for(unsigned i=0;i<5;++i){
            const unsigned pc=20+33*i;
            const auto broadcast=c.Redirect(pc);
            c.Op(U16,21,i);c.Op(U16,22,1);AskBoss(c,br::Court,bs::Request,21,22,23);
            // Always mark the original threshold done, even if the group
            // has already run. Preserve the shared boolean for live requests.
            c.JumpTo(IfNot,23,pc+4);c.Resume(pc,broadcast);
        }
        break;
    case Edit::CourtWait:{
        // Leave the host's wait-boolean, request coalescing and flag clear
        // intact. A guest consumes exactly one published group per iteration.
        const auto stock=c.Redirect(0);
        const auto poll=c.Pc();
        c.Field("get-int32","wave-count",21);c.Op(U16,22,2);
        c.Op(U16,24,5);c.Op(32,24,21,24);
        const auto done=c.JumpTo(IfNot,24);
        AskBoss(c,br::Court,bs::Wave,21,22,23);
        c.Op(Equal,24,23,22);const auto original=c.JumpTo(If,24);
        const auto go=c.JumpTo(If,23);c.Here(done);
        c.Call(Sid("wait-one-frame"),46,{});c.JumpTo(Branch,0,poll);
        c.Here(go);c.Op(U16,0);c.Op(Ret);c.Here(original);c.Resume(0,stock);break;
    }
    case Edit::CourtMembers:{
        // Save the actual index used by darray-at. The array, foreach, spawn,
        // npc-spawned callbacks and wave-count increment run unchanged.
        auto stock=c.Redirect(8);
        c.Op(U16,24,5);c.Op(32,24,2,24);
        const auto valid=c.JumpTo(If,24);c.Op(U16,0);c.Op(Ret);
        c.Here(valid);c.Op(Move,20,2);c.Op(U16,22,1);
        AskBoss(c,br::Court,bs::Consume,20,22,23);
        const auto fresh=c.JumpTo(If,23);c.Op(U16,0);c.Op(Ret);
        c.Here(fresh);c.Resume(8,stock);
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
        const auto start=c.Redirect(0);
        c.Sym(20,br::Main);c.Call(Sid("get-object-health"),29,{20});
        ApplyBossHealth(c,br::Detached,bs::PriorHit);
        c.Resume(0,start);
        const auto stock=c.Redirect(18);
        c.Sym(27,br::Rat);c.Op(U16,28,bs::Share);c.Op(U16,21);
        c.Sym(20,br::Detached);c.Event(bs::Command,22,{27,28,20,0,21,29});
        // At a predicted cutoff stop charging. Do not reset a paired main
        // until the host has left sharing. An unpaired main still runs stock.
        c.Op(U16,23,bs::Wait);c.Op(Equal,24,22,23);
        const auto ready=c.JumpTo(IfNot,24);
        c.Sym(20,br::Main);c.Event(bs::Command,22,{27,28,20,21,21,29});
        c.Op(Equal,24,22,23);c.JumpTo(IfNot,24,91);
        c.Op(U16,0);c.Op(Ret);
        c.Here(ready);c.Op(Move,0,22);c.Resume(18,stock);
        // Keep the attacked-body check and local fake-health bookkeeping.
        const auto effect=c.Redirect(45);
        ApplyBossHealth(c,br::Detached,bs::LocalEffect);c.Resume(45,effect);
        PublishBossHealth(c,br::Detached,82,10,11);break;
    }
    case Edit::Inactive:{
        const auto effect=c.Redirect(0);
        ApplyBossHealth(c,br::Main,bs::LocalEffect);c.Resume(0,effect);
        PublishBossHealth(c,br::Main,30,6,7);break;
    }
    case Edit::RatResults:{
        const auto ret=c.Redirect(2);
        ApplyBossHealth(c,br::Detached,bs::FightUpdate);
        ApplyBossHealth(c,br::Main,bs::FightUpdate);
        c.body.push_back(ret);break;
    }
    default:break;
    }
}
