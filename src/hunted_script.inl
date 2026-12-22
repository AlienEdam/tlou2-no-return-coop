// Included in scaling_vm. These constants are the fields and close function
// on the stock ss-survival-manager backpack actions, not the active wave loop.
namespace prep=standalone::hunted_prep;
namespace pause_ui=standalone::coop_pause;
constexpr Id Allowance=0xdf79b395afa8f2d6ULL,Held=0x532200d143c3b61aULL,ResumeHud=0xa25a821c23f73c83ULL;
constexpr Id BeginPrep=Sid("nr-hunted-prep-begin"),RunPrep=Sid("nr-hunted-prep-frame"),
    ReadPrep=Sid("nr-hunted-prep-value"),OpenBag=Sid("nr-hunted-open"),CloseBag=Sid("nr-hunted-close"),
    EndPrep=Sid("nr-hunted-prep-end");

inline void PauseMenu(Code c){
    // Twelve Weeks suppresses the stock pause command for this frame and
    // pushes a normal HUD page. Keep the original manager update in all cases.
    auto stock=c.Redirect(0);
    c.Event(pause_ui::Probe,30);
    const auto disabled=c.JumpTo(IfNot,30);
    c.Sym(31,pause_ui::Stack);c.Op(U16,32);
    c.Call(Sid("menu2-get-top-page-in-stack"),33,{31,32});
    c.Call(Sid("menu2-is-page-on-stack?"),34,{31,30});
    c.Sym(35,Sid("pause"));c.Call(Sid("joypad-command-active?"),36,{35});
    c.Call(Sid("game-paused?"),37,{32});
    c.Event(pause_ui::Select,38,{30,33,34,36,37});
    const auto leave=c.JumpTo(IfNot,38);
    c.Call(Sid("disable-pause-menu/f"),46,{});
    c.Op(U16,39,unsigned(pause_ui::Action::Push));c.Op(Equal,39,38,39);
    const auto notPush=c.JumpTo(IfNot,39);
    c.Event(pause_ui::Path,40,{30});
    const auto missing=c.JumpTo(IfNot,40);
    c.Call(Sid("menu2-push-page"),46,{31,40,32});
    const auto pushed=c.JumpTo(Branch,0);
    c.Here(notPush);
    c.Op(U16,39,unsigned(pause_ui::Action::Navigate));c.Op(Equal,39,38,39);
    const auto navigating=c.JumpTo(If,39);
    c.Op(U16,39,unsigned(pause_ui::Action::Pop));c.Op(Equal,39,38,39);
    const auto notPop=c.JumpTo(IfNot,39);
    c.Call(Sid("menu2-pop-page"),46,{31,30});
    const auto popped=c.JumpTo(Branch,0);
    c.Here(pushed);c.Here(navigating);
    // Twelve Weeks polls pause first. Keep only menu navigation for the
    // physical player, without stopping CPU actors, clocks or remote input.
    c.Sym(30,Sid("menu-back"));c.Sym(31,Sid("menu-select"));c.Sym(32,Sid("menu-left"));
    c.Sym(33,Sid("menu-up"));c.Sym(34,Sid("menu-right"));c.Sym(35,Sid("menu-down"));
    c.Sym(36,Sid("menu-up-hold"));c.Sym(37,Sid("menu-down-hold"));c.Sym(38,Sid("menu-select-vc"));
    c.Call(Sid("joypad-disable-all-commands-except"),46,{30,31,32,33,34,35,36,37,38});
    for(auto at:{disabled,leave,missing,popped,notPop})c.Here(at);
    c.Resume(0,stock);
}
inline void Preparation(Code c,Edit edit){
    auto stock=c.Redirect(0);
    if(edit!=Edit::Preparation){
        if(edit==Edit::PrepEnd)c.Event(EndPrep,46);
        else {
            c.Event(edit==Edit::BagOpen?OpenBag:CloseBag,46);
            const auto normal=c.JumpTo(IfNot,46);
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
    // The stock action selects a debit immediately and waits one game second.
    // Poll the same game clock between debits so the HUD switches on the edge.
    field(Sid("survival-time-countdown"),30);field(Allowance,31);
    c.Op(U16,32);c.Call(Sid("get-current-time"),33,{32});
    c.Sym(44,Held);c.Sym(45,Sid("self"));c.Call(Sid("get-boolean"),35,{44,45});
    c.Event(BeginPrep,34,{30,31,33,35});
    const auto inactive=c.JumpTo(IfNot,34);
    const auto first=c.JumpTo(Branch,0);
    const auto frame=c.Pc();
    c.Call(Sid("wait-one-frame"),46,{});
    c.Op(U16,32);c.Call(Sid("get-current-time"),33,{32});
    c.Event(RunPrep,34,{33});
    const auto abandoned=c.JumpTo(IfNot,34);
    c.Here(first);
    c.Op(U16,43,3);c.Op(Equal,43,34,43);c.JumpTo(If,43,frame);
    // Read a single latched frame. No network operation can split the two writes.
    read(0,30);read(1,31);read(2,32);read(3,35);read(4,36);
    const auto noUpdate=c.JumpTo(IfNot,35);
    write(Sid("survival-time-countdown"),30);write(Allowance,31);write(Held,32,true);
    const auto noHud=c.JumpTo(IfNot,36);
    c.Call(ResumeHud,46,{},false);
    // Same timer-path message and boxed argument types as preparation action 1.
    read(5,37);const auto noSet=c.JumpTo(IfNot,37);
    c.Call(Sid("rogue-ui--get-t2r-timer-path"),38,{},false);
    c.Op(U16,39,6);c.Call(Sid("new-boxed-value"),39,{39,37});
    c.Op(U16,40,1);c.Op(U16,41);
    c.Call(Sid("new-boxed-value"),42,{40,41});
    c.Call(Sid("new-boxed-value"),40,{40,40});
    c.Sym(37,0xee5e3bfeeee0c4c0ULL);c.Call(Sid("send-event"),46,{37,38,39,40,42});
    c.Here(noSet);
    const auto noHold=c.JumpTo(IfNot,32);
    read(6,37);c.Call(Sid("hud-message-timer-pause"),46,{37},false);
    c.Here(noHold);c.Here(noHud);
    // Preserve the original speech/tutorial timer logic, once per stock tick.
    c.Op(U16,43,2);c.Op(Equal,43,34,43);
    const auto ended=c.JumpTo(If,43);
    c.JumpTo(Branch,0,9);
    c.Here(noUpdate);c.JumpTo(Branch,0,frame);
    c.Here(ended);
    c.Float(43,1);c.Call(Sid("wait"),46,{43});c.JumpTo(Branch,0,110);
    c.Here(abandoned);
    c.Call(ResumeHud,46,{},false);c.Op(U16,32);write(Held,32,true);
    c.Here(inactive);c.Op(U16,34);c.Resume(0,stock);
    // A stock loop re-enters PC 0 on every iteration. Only the initial
    // invocation may negotiate control; subsequent stock ticks stay stock.
    c.body[109]=To(Ins(Branch),c.Pc()-2);
    auto debit=c.Redirect(58);
    c.JumpTo(If,34,frame);c.Resume(58,debit);
}
