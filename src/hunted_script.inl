// Included in scaling_vm. These constants are the fields and close function
// on the stock ss-survival-manager backpack actions, not the active wave loop.
namespace prep=standalone::hunted_prep;
namespace pause_ui=standalone::coop_pause;
constexpr Id Allowance=0xdf79b395afa8f2d6ULL,Held=0x532200d143c3b61aULL,ResumeHud=0xa25a821c23f73c83ULL;
constexpr Id BeginPrep=Sid("nr-hunted-prep-begin"),RunPrep=Sid("nr-hunted-prep-frame"),
    ReadPrep=Sid("nr-hunted-prep-value"),OpenBag=Sid("nr-hunted-open"),CloseBag=Sid("nr-hunted-close"),
    EndPrep=Sid("nr-hunted-prep-end"),CommitPrep=Sid("nr-hunted-prep-commit");

inline void PauseMenu(Code c){
    // Twelve Weeks suppresses the stock pause command for this frame and
    // pushes a normal HUD page. Keep the original manager update in all cases.
    auto stock=c.Redirect(0);
    c.Sym(35,Sid("pause"));c.Call(Sid("joypad-command-active?"),36,{35});
    c.Event(pause_ui::Probe,30,{36});
    const auto disabled=c.JumpTo(IfNot,30);
    c.Sym(31,pause_ui::Stack);c.Op(U16,32);
    const auto inspect=[&]{
        c.Call(Sid("menu2-get-top-page-in-stack"),33,{31,32});
        c.Call(Sid("menu2-is-page-on-stack?"),34,{31,30});
    };
    const auto matches=[&](pause_ui::Action a){
        c.Op(U16,39,unsigned(a));c.Op(Equal,39,38,39);
    };
    inspect();
    c.Call(Sid("game-paused?"),37,{32});
    c.Event(pause_ui::Select,38,{30,33,34,36,37});
    matches(pause_ui::Action::Push);
    const auto notPush=c.JumpTo(IfNot,39);
    c.Event(pause_ui::Path,40,{30});
    const auto missing=c.JumpTo(IfNot,40);
    c.Call(Sid("menu2-push-page"),46,{31,40,32});
    const auto pushed=c.JumpTo(Branch,0);
    c.Here(notPush);
    matches(pause_ui::Action::Pop);
    const auto unchanged=c.JumpTo(IfNot,39);
    c.Call(Sid("menu2-pop-page"),46,{31,30});
    c.Here(pushed);
    // Never suppress stock input on the strength of a request. Check the
    // actual stack before committing either input change for this frame.
    inspect();
    c.Event(pause_ui::Result,38,{30,33,34});
    c.Here(unchanged);
    const auto leave=c.JumpTo(IfNot,38);
    c.Call(Sid("disable-pause-menu/f"),46,{});
    matches(pause_ui::Action::Navigate);
    const auto closed=c.JumpTo(IfNot,39);
    // Twelve Weeks polls pause first. Keep only menu navigation for the
    // physical player, without stopping CPU actors, clocks or remote input.
    c.Sym(30,Sid("menu-back"));c.Sym(31,Sid("menu-select"));c.Sym(32,Sid("menu-left"));
    c.Sym(33,Sid("menu-up"));c.Sym(34,Sid("menu-right"));c.Sym(35,Sid("menu-down"));
    c.Sym(36,Sid("menu-up-hold"));c.Sym(37,Sid("menu-down-hold"));c.Sym(38,Sid("menu-select-vc"));
    c.Call(Sid("joypad-disable-all-commands-except"),46,{30,31,32,33,34,35,36,37,38});
    for(auto at:{disabled,leave,missing,closed})c.Here(at);
    c.Resume(0,stock);
}
inline void Preparation(Code c,Edit edit){
    auto stock=c.Redirect(0);
    if(edit!=Edit::Preparation){
        if(edit==Edit::PrepEnd)c.Event(EndPrep,46);
        else {
            c.Event(edit==Edit::BagOpen?OpenBag:CloseBag,46);
            c.Op(U16,43,prep::Stock);c.Op(Equal,43,43,46);
            const auto normal=c.JumpTo(If,43);
            c.Op(U16,0);c.Op(Ret);
            c.Here(normal);
        }
        c.Resume(0,stock);return;
    }
    const auto field=[&](Id key,unsigned reg){
        c.Sym(44,key);c.Sym(45,Sid("self"));c.Call(Sid("get-int32"),reg,{44,45});
    };
    const auto write=[&](Id key,unsigned reg,bool flag=false){
        c.Sym(44,key);c.Sym(45,Sid("self"));c.Call(flag?Sid("set-boolean"):Sid("set-int32"),46,{44,reg,45});
    };
    const auto read=[&](unsigned key,unsigned reg){c.Op(U16,43,key);c.Event(ReadPrep,reg,{43});};
    // r29 records which poll to retry. A missing script response must
    // never fall through to the original local debit, even on first entry.
    c.Op(U16,29,1);c.Op(U16,28);
    const auto first=c.JumpTo(Branch,0);
    const auto frame=c.Pc();
    c.Call(Sid("wait-one-frame"),46,{});
    c.Here(first);
    c.Op(U16,32);c.Call(Sid("get-current-time"),33,{32});
    field(Sid("survival-time-countdown"),30);field(Allowance,31);
    c.Sym(44,Held);c.Sym(45,Sid("self"));c.Call(Sid("get-boolean"),35,{44,45});
    const auto running=c.JumpTo(IfNot,29);
    c.Event(BeginPrep,34,{30,31,33,35,28});
    const auto checked=c.JumpTo(Branch,0);
    c.Here(running);c.Event(RunPrep,34,{30,31,33,35,28});
    c.Here(checked);
    const auto status=[&](unsigned code){c.Op(U16,43,code);c.Op(Equal,43,34,43);};
    status(prep::Stock);const auto stockPath=c.JumpTo(If,43);
    status(prep::StockTick);const auto checkAgain=c.JumpTo(If,43);
    c.Op(U16,28,1);
    c.JumpTo(IfNot,34,frame);
    c.Op(U16,29);c.Op(U16,28);
    status(prep::Wait);c.JumpTo(If,43,frame);
    // Prepare every argument before the first manager or display write.
    // The commit checks the echoed values and the still-current revision.
    read(0,30);read(1,31);read(2,32);read(3,37);read(4,36);read(5,26);
    c.Op(U16,27);
    c.Call(Sid("rogue-ui--get-t2r-timer-path"),38,{},false);
    const auto path=c.JumpTo(IfNot,38);
    c.Op(U16,39,6);c.Call(Sid("new-boxed-value"),39,{39,37});
    const auto time=c.JumpTo(IfNot,39);
    c.Op(U16,40,1);c.Op(U16,41);
    c.Call(Sid("new-boxed-value"),42,{40,41});
    const auto off=c.JumpTo(IfNot,42);
    c.Call(Sid("new-boxed-value"),40,{40,40});
    const auto on=c.JumpTo(IfNot,40);
    c.Op(U16,27,1);
    for(auto failed:{path,time,off,on})c.Here(failed);
    c.Event(CommitPrep,34,{30,31,32,37,36,26,27});
    status(prep::Update);const auto ready=c.JumpTo(If,43);
    status(prep::Resume);const auto local=c.JumpTo(If,43);
    status(prep::Complete);c.JumpTo(IfNot,43,frame);
    c.Here(ready);c.Here(local);
    write(Sid("survival-time-countdown"),30);write(Allowance,31);write(Held,32,true);
    const auto shown=c.JumpTo(IfNot,26);
    c.Call(ResumeHud,46,{},false);
    c.Sym(37,0xee5e3bfeeee0c4c0ULL);c.Call(Sid("send-event"),46,{37,38,39,40,42});
    const auto noHold=c.JumpTo(IfNot,32);
    c.Call(Sid("hud-message-timer-pause"),46,{36},false);
    c.Here(noHold);c.Here(shown);
    status(prep::Resume);const auto resume=c.JumpTo(If,43);
    status(prep::Complete);
    const auto ended=c.JumpTo(If,43);
    c.JumpTo(Branch,0,9);
    c.Here(ended);
    c.Float(43,1);c.Call(Sid("wait"),46,{43});c.JumpTo(Branch,0,110);
    // Retry a late capability on the original pair only. A confirmed
    // departure keeps this loop local until the next preparation.
    c.body[109]=To(c.body[109],c.Pc());
    c.JumpTo(If,29,0);
    c.Here(stockPath);c.Here(resume);c.Op(U16,29);
    c.Here(checkAgain);
    c.Op(U16,34);c.Resume(0,stock);
    auto debit=c.Redirect(58);
    c.JumpTo(If,34,frame);c.Resume(58,debit);
}
