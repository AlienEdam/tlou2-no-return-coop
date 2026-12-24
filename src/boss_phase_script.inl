// Included inside scaling_vm. All branch destinations below belong to the
// fingerprinted action. No waits, forced state changes or replacement signals.
inline void PhaseScript(Code c,const Route& route,unsigned count){
    using Step=boss_phase::Step;
    const bool garage=route.moduleId==Sid("ss-bloater-king");
    const auto& def=garage?boss_phase::Garage:boss_phase::Split;
    auto event=[&](Step step,unsigned dst,std::initializer_list<unsigned> args={}){
        const auto again=c.Pc();c.Sym(37,def.room);c.Op(U16,38,static_cast<unsigned>(step));
        c.Sym(49,boss_phase::Command);c.Op(Move,50,37);c.Op(Move,51,38);
        unsigned next=52;for(auto reg:args)c.Op(Move,next++,reg);
        c.Op(Lookup,47,c.Constant(Sid("send-event")));c.Op(FastCall,dst,47,next-49);
        AwaitBoss(c,again,dst);
    };
    auto state=[&]{
        c.Sym(39,Sid("self"));c.Call(Sid("get-script-state"),36,{39});
    };
    auto listener=[&]{
        c.Sym(39,Sid("ss-med-ratking-igc-split-1"));c.Call(Sid("entity-exists?"),35,{39});
        auto absent=c.JumpTo(IfNot,35);c.Call(Sid("get-script-state"),35,{39});c.Here(absent);
    };
    auto readback=[&](Step step,unsigned who,unsigned maximum,unsigned hp){
        c.Call(Sid("get-object-max-health"),40,{who});c.Call(Sid("get-object-health"),41,{who});
        event(step,46,{maximum,hp,40,41});
    };
    auto compare=[&](unsigned denied){
        // Reuse the two stock operands. Only a pending setter on these same
        // lives needs another maximum read. Never replay a health write.
        event(Step::Poll,31,{0,1,36,35});
        c.Op(U16,32,boss_phase::ReadHealth);c.Op(Equal,32,31,32);
        auto done=c.JumpTo(IfNot,32);
        c.Sym(39,def.main);c.Call(Sid("get-object-max-health"),40,{39});
        if(garage)event(Step::LiveHealth,32,{40,0});
        else{
            c.Sym(39,def.carried);c.Call(Sid("get-object-max-health"),41,{39});
            event(Step::LiveHealth,32,{40,0,41,1});
        }
        c.JumpTo(IfNot,32,denied);
        event(Step::Compare,31,{0,1,36,35});
        c.Here(done);c.JumpTo(IfNot,31,denied);
    };
    auto observe=[&](Step step,unsigned phase=0){
        state();c.Sym(39,def.main);c.Call(Sid("get-object-health"),33,{39});
        if(garage){
            c.Field("get-float",phase==1?"phase-two-transition-health":"phase-three-transition-health",34);
            c.Op(U16,35,phase);
        }else{
            c.Sym(39,def.carried);c.Call(Sid("entity-exists?"),32,{39});
            c.Float(34,-1);auto missing=c.JumpTo(IfNot,32);
            c.Call(Sid("get-object-health"),34,{39});c.Here(missing);listener();
        }
        event(step,46,{33,34,36,35});
    };
    switch(route.edit){
    case Edit::Garage:{
        auto stock=c.Redirect(11);c.Mode(30);event(Step::Total,31,{30,2,2});
        c.Op(3,2,2,31);c.Resume(11,stock);break;
    }
    case Edit::PhaseMain:{
        auto stock=c.Redirect(count-7);c.Mode(30);event(Step::Main,31,{30,4,5});
        auto repeated=c.JumpTo(IfNot,31);
        if(!garage){c.Op(3,4,4,31);c.Op(3,5,5,31);}
        c.Resume(count-7,stock);
        c.Here(repeated);c.Op(U16,0);c.Op(Ret);
        auto ret=c.Redirect(count-1);readback(Step::MainRead,1,4,5);c.body.push_back(ret);break;
    }
    case Edit::Attached:{
        // The first ordinary action after the spawn wait and hide fact has
        // already set the carried actor's stock protection. Keep its return.
        auto ret=c.Redirect(count-1);c.Mode(30);c.Sym(33,def.carried);
        c.Call(Sid("npc-alive?"),32,{33});auto absent=c.JumpTo(IfNot,32);
        c.Call(Sid("get-object-max-health"),34,{33});c.Call(Sid("get-object-health"),35,{33});
        event(Step::Carried,31,{30,34,35});auto skip=c.JumpTo(IfNot,31);
        c.Op(26,31,31);c.Op(7,34,34,31);c.Op(7,35,35,31);
        c.Op(25,34,34);c.Op(25,35,35);c.Op(U16,32,1);c.Op(32,36,35,32);
        auto positive=c.JumpTo(IfNot,36);c.Op(U16,35,1);c.Here(positive);
        c.Float(32,0);c.Call(Sid("set-health-parameters"),46,{33,32,32,34,35});
        readback(Step::CarriedRead,33,34,35);
        c.Here(absent);c.Here(skip);c.body.push_back(ret);break;
    }
    case Edit::Listener:{
        // Both arms of the stock force-state-change finish with the selected
        // state in r2. Check the actual listener state again on every poll.
        auto ret=c.Redirect(count-1);event(Step::Listener,46,{2});c.body.push_back(ret);break;
    }
    case Edit::Thresholds:{
        auto ret=c.Redirect(count-1);c.Field("get-float","phase-two-transition-health",33);
        c.Field("get-float","phase-three-transition-health",34);event(Step::Thresholds,46,{33,34});
        c.body.push_back(ret);break;
    }
    case Edit::Released:{
        auto ret=c.Redirect(count-1);state();event(Step::Released,46,{36});c.body.push_back(ret);break;
    }
    case Edit::Split:{
        // r0 and r1 still hold the two fresh readings. Denial goes to the
        // original false return before FAdd, FLessThan or any side effect.
        auto sum=c.Redirect(13);state();listener();compare(36);c.Resume(13,sum);
        auto test=c.Redirect(15);c.Op(26,31,31);c.Op(7,1,1,31);c.Resume(15,test);
        auto send=c.Redirect(17);event(Step::Claim,32);c.JumpTo(IfNot,32,36);c.Resume(17,send);
        auto protect=c.Redirect(21);event(Step::Sent,46);c.Resume(21,protect);
        auto go=c.Redirect(29);observe(Step::Protected);c.Resume(29,go);break;
    }
    case Edit::CourtPhase:{
        for(unsigned i=0;i<2;++i){
            const unsigned pc=i?66:18;
            auto test=c.Redirect(pc);state();c.Op(U16,35,i+1);
            compare(96);c.body.push_back(test); // original HP <= threshold
            c.Op(Move,34,0);c.Sym(27,def.room);c.Op(U16,28,boss_schedule::Phase);
            c.Event(boss_schedule::Command,0,{27,28,35,34});
            c.JumpTo(IfNot,0,96);c.JumpTo(Branch,0,pc+1);
            auto clamp=c.Redirect(pc+2);event(Step::Claim,32,{35,34});
            c.JumpTo(IfNot,32,96);c.Resume(pc+2,clamp);
            auto done=c.Redirect(pc+29);observe(Step::Clamped,i+1);c.body.push_back(done);
        }
        break;
    }
    case Edit::Received:{
        auto first=c.Redirect(0);event(Step::Received,46);c.Resume(0,first);break;
    }
    case Edit::Entered:{
        auto first=c.Redirect(0);observe(Step::Entered,garage&&Sid(route.state)==Sid("phase-three")?2u:1u);c.Resume(0,first);break;
    }
    case Edit::Restored:{
        auto ret=c.Redirect(count-1);observe(Step::Restored);c.body.push_back(ret);break;
    }
    default:break;
    }
}
