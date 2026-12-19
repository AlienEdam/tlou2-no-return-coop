// Included in grapple_rescue. Only the script thread advances playback.
// A constructor can withdraw its exact receipt between script samples.
struct LocalPause {
    using Receipt=std::shared_ptr<const NativeSync>;
    Attempt id{};
    Id lastIntro{};
    bool retired{},playing{};
    std::atomic<bool> paired{};
    std::atomic<Receipt> published;
    std::atomic<Id> through{};
    void Interrupt(Receipt current){published.compare_exchange_strong(current,{});}
    void Stop(){published.store({});retired=true;}
    void Reset(){Stop();id={};lastIntro=0;paired=playing=retired=false;}
    void Sample(const Receipt& receipt,Id now,Id end,bool intro,bool successor,bool interrupted){
        if(!receipt){if(id.press&&!retired)Stop();return;}
        if(id!=receipt->id){Reset();id=receipt->id;}
        if(retired)return;
        if(interrupted||now>end||(playing&&(!published.load()||now>through.load())))return Stop();
        if(successor)paired=true;
        else if(paired)return Stop();
        else if(intro)lastIntro=now;
        else if(!lastIntro)return; // START or allocation alone never starts a grace period.
        else if(now-lastIntro>120)return Stop();
        through.store((std::min)(end,paired?now+350:lastIntro+120));
        if(!playing){published.store(receipt);playing=true;}
        else if(published.load()!=receipt)Stop();
    }
};
inline LocalPause ownerPause,observerPause;

// A shared native action has no intro grace. Selection can run after either
// controller has dropped its role but before the next script sample.
inline bool SharedRoles(const LocalPause::Receipt& receipt){
    const auto accepted=successors::sharedReturn.load();
    if(!accepted||accepted->parent!=receipt)return false;
    const auto& c=receipt->cast;
    const auto& move=receipt->id.grab.Stock(receipt->family);
    const auto h=pd::StageController(c.actor[0],c.body[0]);
    const auto e=pd::StageController(c.actor[2],c.body[2]);
    Id clip{};
    return h&&e&&h->generation==accepted->generation&&e->generation==accepted->generation&&
        h->name==move.sync&&RoleAction(c,0,*h,move,clip)&&RoleAction(c,2,*e,move,clip);
}

inline void CheckLocalPlayback(const Script& api,const nr_enemy::Link& link,Id now){
    const auto ownerReceipt=nativeSync.load();
    if(ownerReceipt&&ownerReceipt->entryGeneration){
        const auto& r=*ownerReceipt;
        const auto& c=r.cast;
        const auto& move=r.id.grab.Stock(r.family);
        const auto& decision=r.reverse?hostHelperOwner:owner;
        const bool current=decision.last==r.id&&decision.result==Step::Started&&started.cast==c&&
            r.scope==runtimeScope&&c.Bound(!r.reverse)&&CompatibleObserver(c,move);
        bool intro=false,pair=false;
        if(current){
            const auto h=pd::StageController(c.actor[0],c.body[0]);
            Id clip{};
            intro=h&&h->instance&&h->generation==r.entryGeneration&&h->name==move.entry&&
                !IntroCastGate(r,h->instance,runtimeScope)&&RoleAction(c,0,*h,move,clip);
            pair=!intro&&SharedRoles(ownerReceipt);
        }
        ownerPause.Sample(ownerReceipt,now,r.through,intro,pair,!current);
    }else ownerPause.Sample({},now,0,false,false,true);

    const auto observed=observerSync.load();
    if(!observed){observerPause.Sample({},now,0,false,false,true);return;}
    const auto& r=*observed;
    const auto& c=r.cast;
    const auto& move=r.id.grab.Stock(r.family);
    const auto msg=channel.Reply(runtimeScope,r.id);
    const bool active=r.reverse?heldObserver.active==r.id:showing.id==r.id;
    const bool current=active&&r.scope==runtimeScope&&msg.id==r.id&&msg.family==r.family&&
        msg.step!=Step::Released&&c.Bound(r.reverse)&&CompatibleObserver(c,move)&&
        ResolveCast(api.context,link,r.id.grab.target,r.reverse)==c;
    const auto& clips=r.reverse?heldObserver.clips:showing.clips;
    const auto& reference=bn::referencePlayback.draw;
    const auto playing=[&](unsigned role,Id clip){
        const bool referenced=role==2&&!r.reverse&&playback_options::reference.load()&&reference.rescue&&
            reference.stage.action==LeaseAction(r.id)&&reference.stage.clips[1]==clip&&now<=reference.through;
        if(!current||msg.step!=Step::Phase||msg.draws[role].clip!=clip||(!referenced&&clips[role]!=clip))return false;
        const auto phase=api.CurrentPhase(c.actor[role].id,clip);
        return phase&&*phase<1.f;
    };
    const bool intro=playing(0,move.intro);
    const bool pair=playing(0,move.clips[0])&&playing(2,move.clips[2]);
    const Id end=(std::min)(r.through,msg.received+350-(std::min)(msg.age,350u));
    observerPause.Sample(observed,now,end,intro,pair,!current||msg.RoleMask()==2);
}
