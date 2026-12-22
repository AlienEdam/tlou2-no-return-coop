// Included in bystander::native on the encounter script thread.
namespace knee {
namespace cr=clicker_reaction;
namespace stun=cr::native_stun;
namespace kr=knee_reaction;
using Actor=guest_combat::Actor;

// The same registered, one-actor query observed in practice::Dispatch.
// Use the script context and the caller's bound actor, never a finder result.
inline int ReadKnee(const clips::Script& game,Id id){
    Id result[2]{UINT64_MAX,0};
    return id&&game.context&&game.base==mem::game&&r15_context::OwnsIdleFrame()&&
        nr_enemy::GuardedNative(reinterpret_cast<nr_enemy::Native>(game.base+retail::KneeQuery),
                                result,1,&id,game.context)&&result[0]<=1?int(result[0]):-1;
}
inline bool OwnerStillKneeling(const clips::Script& game,const cr::Row& r,const Actor& actor,unsigned flags,wd::Probe& probe){
    const auto& s=r.sample;
    int knee=-1;
    const auto finish=[&](unsigned check){
        obs::Note(obs::Control,"owner check","serial host actor generation bodyTag controllerTag descriptorTag flags knee firstFailed",
            {r.key.serial,r.host,actor.id,r.local.generation,obs::Tag(r.body),obs::Tag(s.controller),obs::Tag(s.descriptor),flags,knee,check});
        static constexpr const char* why[]{"verified","initial shooter binding","initial active wound","knee query",
            "competing action","holder","final shooter binding","final active wound"};
        if(knee>=0||check==3)probe.Add(wd::OwnerKnee,"knee controller descriptor flags",{knee,obs::Tag(s.controller),obs::Tag(s.descriptor),flags});
        if(check)probe.Add(wd::OwnerFailure,why[check],{check,knee,flags});
        return check==0;
    };
    if(!ShooterBound(r,actor))return finish(1);
    if(!stun::ActiveWound(r.body,s.controller,s.descriptor,flags))return finish(2);
    knee=ReadKnee(game,actor.id);
    if(knee!=1)return finish(3);
    const auto control=WoundControl(actor,r.body,false);
    if(control.kind!=cr::Control::Free){
        probe.Add(wd::Occupied,cr::ControlName(control.kind),{control.kind,control.move});return finish(4);
    }
    const auto held=shield_trace::Holder(mem::Player(0));
    const bool infected=guest_combat::InfectedHealthTarget(mem::game,r.body);
    if(!kr::HoldAllows(held.state!=shield_trace::Unknown||shield_trace::Gone(held.outer),held.state==shield_trace::Yes,infected))return finish(5);
    if(!ShooterBound(r,actor))return finish(6);
    return finish(stun::ActiveWound(r.body,s.controller,s.descriptor,flags)?0:7);
}
inline bool Pending(Id scope,Id tick,unsigned slot,const hits::Target& t,bool host,bool& busy,wd::Probe& probe){
    const auto block=[&](const char* reason){probe.Add(wd::Pending,reason,{slot,busy});return true;};
    if(slot>=vr::Slots)return block("invalid victim slot");
    if(melee::Owns(scope,host?t.hostId:t.guestId,tick))return block("melee owns target");
    const auto same=[&](const melee::Move& m){return melee::Messages::TargetsLife(m,t);};
    if(melee::pendingRoom==scope)for(const auto& p:melee::pendingReports)
        if(!p.closed&&p.move.episode&&same(p.move))return block("pending report");
    if(pd::receiverScope==scope)for(const auto& p:pd::waiting)if(same(p.move))return block("waiting paired move");
    if(pd::mirror.scope==scope&&!pd::mirror.closed&&same(pd::mirror.last))return block("paired mirror");
    if(pd::pendingDeathVictim.scope==scope&&pd::pendingDeathVictim.key.target==t)return block("pending death");
    const auto& human=vr::waitingHumanOpening[slot];
    const auto& solo=vr::waitingSolo[slot];
    const auto& stalker=vr::waitingStalkerPhases[slot];
    const auto& strike=vr::pendingHostStrikes[slot];
    const auto& mirror=vr::mirrors[slot];
    const auto& priority=vr::priorityStages[slot];
    if(human.room==scope&&same(human.move))return block("human opening");
    if(solo.room==scope&&same(solo.move))return block("solo move");
    if(stalker.room==scope&&same(stalker.move))return block("stalker phase");
    if(priority.scope==scope&&same(priority.move))return block("priority stage");
    if(strike.scope==scope&&!strike.expired&&same(strike.strike))return block("pending strike");
    if(mirror.scope==scope&&!mirror.closed&&same(mirror.signedStage))return block("victim mirror");
    if(vr::contactQueue.scope==scope)for(const auto& q:vr::contactQueue.lanes[slot].items)if(same(q.move))return block("queued contact");
    if(active.scope==scope&&active.playing&&active.stage.target==Target{t.spawner,t.hostId,t.guestId,t.occurrence})return block("active signed stage");
    std::array<Id,2> wires{};
    if(melee::playerDodges.WoundConflict(scope,tick,t,&busy,&wires))return block("player dodge");
    const auto& grab=pd::grabPlayback.pending;
    if(grab.scope!=scope||grab.closed||grab.move.ended||grab.move.serial!=wires[0])wires[0]=0;
    if(FromOwner(!host).WoundConflict(scope,t,wires[0],&busy,&current))return block("incoming owner stage");
    if(FromOwner(host).WoundConflict(scope,t,wires[1],&busy))return block("local owner stage");
    if(paired_melee::channel.WoundConflict(scope,tick,t,&busy))return block("paired melee");
    if(melee::messages.WoundConflict(scope,tick,t,&busy))return block("melee message");
    if(melee::victimRoots.WoundConflict(scope,tick,t,&busy))return block("victim roots");
    return false;
}
inline bool StunRootAllowed(cr::ControlRead control,enemy_motion::RootAction root){
    using Root=enemy_motion::RootAuthority;
    return root.reason==Root::AI||(root.reason==Root::Solo&&control.kind==cr::Control::Solo&&
        control.move&&root.move==control.move);
}
struct Adapter {
    const clips::Script& game;
    const nr_enemy::Link& link;
    const cr::Row& r;
    Actor actor;
    Id body,scope,serviceTick;
    wd::Probe& probe;
    Id Now()const{return GetTickCount64();}
    Id Frame()const{return ordinary_transition::Frame();}
    Id Controller()const{return stun::Controller(body);}
    bool Bound()const{
        const auto& t=r.key.target;
        const auto v=enemies::book.TrialView(t.spawner,t.occurrence);
        Id component{};float hp{};
        const auto reject=[&](const char* why,Id detail=0){return probe.Fail(wd::Binding,why,detail);};
        if(!scope||scope!=enemies::scopeVersion.load())return reject("scope version");
        if(r.host!=link.host)return reject("seat");
        if(guest_combat::Scope(link)!=r.key.scope)return reject("connection or encounter");
        if(!melee::SameRoute(link,scope,Now()))return reject("route");
        if(!r.appliedTo)return reject("missing applied life");
        if(v.key.book!=r.appliedTo.book)return reject("roster book",v.key.book);
        if(v.key.run!=link.run)return reject("run",v.key.run);
        if(v.key.encounter!=link.encounter)return reject("encounter",v.key.encounter);
        if(v.key.id!=actor.id)return reject("local id",v.key.id);
        if(!v.AdmitsBody(actor.id,actor.handle.slot,actor.handle.generation))return reject("enemy replaced");
        if(v.peerId!=(link.host?t.guestId:t.hostId))return reject("peer id",v.peerId);
        if(!v.paired)return reject("unpaired");
        if(!v.alive)return reject("local not alive");
        if(!v.peerAlive)return reject("peer not alive");
        if(v.killed)return reject("killed");
        if(v.guestDeathReported)return reject("guest death reported");
        if(v.peerKilled)return reject("peer killed");
        if(v.friendly)return reject("friendly");
        if(v.observedHostGeneration&&v.observedHostGeneration!=(link.host?r.local.generation:r.peer.generation))
            return reject("host generation",v.observedHostGeneration);
        // The handle can resolve a new address before the first request.
        // Re-prove the settled life here. Timer reads and cleanup also
        // require the exact controller that received the request.
        if(!body)return reject("missing current body");
        const auto live=CurrentWoundBody(actor);
        if(body!=live)return reject("current wound body",obs::Tag(live));
        if(r.appliedTo.entry!=actor.handle.slot)return reject("applied slot",obs::Tag(r.appliedTo.entry));
        if(r.appliedTo.generation!=actor.handle.generation)return reject("applied generation",r.appliedTo.generation);
        if(!guest_combat::ReadHealth(mem::game,actor,body,r.appliedTo.component,component,hp))return reject("bound health read");
        if(!(hp>0))return reject("nonpositive health");
        if(body!=r.body){
            const auto& p=r.playback;
            const auto prior=p.follow.active?p.follow.controller:p.nativeRequested?p.nativeController:0;
            if(prior&&Controller()!=prior)return reject("controller changed after request");
        }
        return true;
    }
    mutable bool unreadable{},busy{};
    mutable const char* blocked{};
    bool Free(bool inspectSolo=false)const{
        unreadable=busy=false;
        const auto& t=r.key.target;
        const auto reject=[&](const char* why,Id value=0){blocked=why;return probe.Fail(wd::Guard,why,value);};
        if(!shield_trace::verified)return reject("shield checks unavailable");
        if(!Bound())return reject("initial binding");
        const auto control=WoundControl(actor,body,inspectSolo);
        if(control.kind!=cr::Control::Free&&!(inspectSolo&&control.kind==cr::Control::Solo)){
            unreadable=control.kind==cr::Control::Unreadable;
            probe.Add(wd::Occupied,cr::ControlName(control.kind),{control.kind,control.move});
            return reject("wound control",Id(control.kind));
        }
        kr::OwnershipScan scan({scope,t.spawner,t.occurrence,t.hostId,t.guestId});
        if(!scan){busy=unreadable=true;return reject("ownership scan busy");}
        const auto hostageFree=[&]{return hostage::channel.WoundFree(scope,Now(),{t.spawner,t.occurrence,t.hostId,t.guestId},&unreadable);};
        if(!hostageFree()){busy=unreadable;return reject("hostage channel",unreadable);}
        const auto slot=enemies::book.TrialView(t.spawner,t.occurrence).slot;
        const auto owner=enemies::readRootController.load();
        using Root=enemy_motion::RootAuthority;
        const auto root=owner?owner(body,actor.id,actor.handle.generation):enemy_motion::RootAction{};
        unreadable=root.reason==Root::Unreadable||root.reason==Root::Unobserved;
        if(!StunRootAllowed(control,root))return reject("root authority",Id(root.reason));
        const auto life=enemy_death::retail::ReadBound(mem::game,body,actor.id,actor.handle.generation);
        if(life!=enemy_death::Life::Alive)return reject("death state",Id(life));
        const bool infected=guest_combat::InfectedHealthTarget(mem::game,body);
        for(unsigned seat=0;seat<2;++seat){
            const auto h=shield_trace::Holder(mem::Player(seat));
            if(!kr::HoldAllows(h.state!=shield_trace::Unknown||shield_trace::Gone(h.outer),h.state==shield_trace::Yes&&h.id==actor.id,infected))
                return reject(seat?"partner holder":"local holder",Id(h.state));
        }
        if(shield_trace::Human(body)){
            const auto shield=shield_trace::Npc<true>(body,mem::Player(0)).state;
            if(shield!=shield_trace::No)return reject("human shield",Id(shield));
            if(slot>=enemy_motion::emissions.size())return reject("fire slot",slot);
            const auto fire=enemy_motion::emissions[slot].load();
            if(fire.scope==scope&&fire.id==actor.id&&fire.generation==actor.handle.generation&&fire.frame==enemies::WaveFrame())return reject("firing this frame",fire.frame);
        }else if(!infected)return reject("unrecognized family");
        const auto clear=[&]{
            if(Pending(scope,serviceTick,slot,t,link.host,unreadable,probe)){
                busy=unreadable;return reject("pending action",unreadable);
            }
            return Bound()||reject("final binding");
        };
        if(!clear())return false;
        if(scan.Stable())return true;
        // A change for this life may be a release. Recheck all queues once.
        scan.Arm();
        if(!hostageFree()){busy=unreadable;return reject("hostage recheck",unreadable);}
        if(!clear())return false;
        busy=unreadable=!scan.Stable();
        return !unreadable||reject("ownership changed twice");
    }
    const char* Blocked()const{
        busy=false;
        const auto& t=r.key.target;
        if(rescuePresenting&&rescuePresenting(scope,{t.spawner,t.hostId,t.guestId,t.occurrence}))
            return "rescue";
        if(!Free(r.InspectSolo()))return blocked;
        return nullptr;
    }
    bool Adopt()const{
        return r.local.symbol&&r.local.firstTick&&!r.local.endTick&&r.local.nativeStun==2&&
            Bound()&&stun::ActiveWound(body,r.sample.controller,r.sample.descriptor,r.peer.window.flags);
    }
    std::optional<cr::TimerSample> Timer(Id ctl)const{
        Id clock{};
        cr::TimerSample s{};
        if(!ctl||Controller()!=ctl||!mem::Read(ctl+0x70,s.action)||!mem::Read(ctl+0x890,s.flags)||
           !mem::Read(ctl+0x738,s.deadline)||!mem::Read(body+0xd0,clock)||!clock||
           !mem::Read(clock+0x10,s.clock)||Controller()!=ctl)return {};
        probe.Sample(ctl,s.action,s.flags);
        return s;
    }
    bool Shorten(const cr::Playback& p,std::int64_t deadline)const{
        return Bound()&&stun::Shorten(body,p.nativeController,p.nativeDeadline,p.nativeFlags,deadline);
    }
    template<class Refresh> std::int64_t Reenter(Id ctl,const char*& result,Refresh refresh)const{
        probe.route=wd::Probe::Route::Follow;
        return stun::StartChecked(body,ctl,r.peer.window,result,refresh,&probe);
    }
    bool Current(kr::Step step,cr::NativeWindow* request=nullptr,Id tick=0)const{
        const bool ok=cr::ledger.KneeCurrent(r,step,&unreadable,request,tick);
        if(!ok)probe.Add(wd::Binding,unreadable?"ledger busy":"ledger no longer current",{step});
        return ok;
    }
    kr::Proof Read()const{
        if(!Bound())return {};
        enemies::Game query{game.context};
        const auto general=enemy_stun::ReadHost(query,actor.id);
        if(!Bound())return {};
        const int knee=ReadKnee(game,actor.id);
        const auto ctl=Controller();
        const auto activeNow=stun::Active(ctl,&probe);
        probe.Query(ctl,int(general),knee,activeNow?int(*activeNow):-1,r.playback.nativeRequested);
        obs::Note(obs::Control,"receiver queries","serial host actor generation bodyTag controllerTag general knee active",
            {r.key.serial,r.host,actor.id,actor.handle.generation,obs::Tag(body),obs::Tag(ctl),general,knee,activeNow?int(*activeNow):-1});
        if(!Bound()||!activeNow||general==enemy_stun::Stun::Unknown||
           *activeNow!=(general==enemy_stun::Stun::Active))return {};
        return {int(*activeNow),knee};
    }
    auto Phase()const{return game.CurrentPhase(actor.id,r.peer.symbol);}
    float Seconds()const{return game.Seconds(actor.id,r.peer.symbol);}
    template<class Guard> bool Play(float at,Guard guard)const{
        return game.PlayLayer(actor.id,r.peer.symbol,nullptr,at,.10f,guard);
    }
    template<class Refresh> std::int64_t Start(Id ctl,const char*& result,Refresh refresh)const{
        probe.route=wd::Probe::Route::Knee;
        return stun::StartChecked(body,ctl,r.peer.window,result,[&]{
            const auto phase=Phase();
            return phase&&*phase>0&&*phase<1&&stun::Clear(ctl)?refresh():cr::NativeWindow{};
        },&probe);
    }
    void End(const cr::Playback& p)const{
        if(Bound()&&p.nativeDeadline>0&&p.nativeDeadline!=0x7000000000000000LL)
            stun::End(body,p.nativeController,p.nativeDeadline,p.nativeFlags,stun::EndSource::Knee,r.DeadlineTicket());
    }
    void Fade()const{
        const auto phase=Phase();
        if(phase&&*phase>0&&*phase<1&&*phase>=r.playback.phase&&Free())game.Fade(actor.id,r.peer.symbol,.1f);
    }
};
}
